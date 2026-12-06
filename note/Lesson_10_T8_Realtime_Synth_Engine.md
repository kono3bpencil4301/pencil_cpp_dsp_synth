# Lesson 10 T8：实时合成引擎

## 开发目标

T8 将 Lesson 10 的 WASAPI、MIDI 输入、MIDI 文件 Sequencer 与实时合成器整理成可复用的 C++17 引擎。核心 DSP 与播放状态不依赖 Windows；WASAPI 和 WinMM 只由 Windows Host 持有。已有离线 WAV 渲染器和旧版离线 JSON 配置语义保持不变。

本阶段不实现 GUI，也不引入 JUCE、RtMidi 等音频框架。

## 最终架构与模块职责

- `pencil_audio_core`：`AudioEngine`、`RealtimeSynth`、`MidiSequencer`、事件分发、`SynthPreset` 与 `Transport`。
- `pencil_audio_windows`：WASAPI 输出、WinMM MIDI 输入；不属于平台无关 DSP 核心。
- `AudioEngine`：协调两条实时队列、Sequencer、合成器、状态机和统计。
- `RealtimeSynth`：在 Prepare 阶段构造 Voice Pool 和 `WavetableBank`；Render 阶段只处理已准备好的 Voice。
- `MidiSequencer`：Prepare 阶段解析 Tick 到音频帧并排序，Render 阶段按帧调度。
- `MidiInputWinMM`：设备回调只解码并将固定大小事件写入 MIDI SPSC 队列。
- `EngineCommandQueue`：控制线程到音频线程的独立 SPSC 队列；它不与演奏 MIDI 事件混用。

```mermaid
flowchart LR
    CLI["CLI / Host"] -->|SynthPreset、序列、设备格式| Engine["AudioEngine"]
    CLI -->|EngineCommand SPSC| Engine
    WinMM["WinMM MIDI callback"] -->|MidiEvent SPSC| Engine
    Sequence["预加载 MIDI 序列"] --> Sequencer["MidiSequencer"]
    Engine --> Sequencer
    Engine --> Synth["RealtimeSynth"]
    Synth --> Voices["Voice Pool + WavetableBank"]
    Engine --> WASAPI["WASAPI Render Callback"]
    Synth --> WASAPI
    Core["pencil_audio_core"] -. platform-independent .-> Engine
    Windows["pencil_audio_windows"] -. Windows adapters .-> WinMM
    Windows -. Windows adapters .-> WASAPI
```

### 线程数据流与所有权

```mermaid
flowchart LR
    Control["Control / CLI thread<br/>唯一 EngineCommandQueue producer"] --> CQ["EngineCommandQueue"]
    MIDI["WinMM callback thread<br/>唯一 MidiEventQueue producer"] --> MQ["MidiEventQueue"]
    CQ --> Audio["WASAPI audio thread<br/>唯一队列消费者、唯一 DSP writer"]
    MQ --> Audio
    Audio --> DSP["AudioEngine → Sequencer / RealtimeSynth"]
    DSP --> Device["WASAPI output buffer"]
    Audio --> Stats["Atomic stats snapshot"]
    Stats --> Control
```

队列的单生产者约束是接口的一部分。调用控制命令的 CLI 线程和 WinMM 的 MIDI 回调各自独占一条队列的写端；Render Callback 不等待锁、不访问文件、不解析 JSON，也不向控制台输出。每个 Callback 最多处理 64 条引擎命令和 256 条 Live MIDI 事件；Sequencer 单块预算为 1024 条事件。

## 生命周期

Preset 和 MIDI 文件必须在启动音频流前加载。WASAPI 查询实际设备格式后执行 `AudioEngine::prepare()`，然后才启动 Render Callback。准备阶段完成波表生成、Voice Pool 分配、滤波器初始化和 MIDI 事件帧位置计算。

```mermaid
sequenceDiagram
    participant Host as Windows Host
    participant Device as WASAPI
    participant Engine as AudioEngine
    participant Preset as Preset / MIDI files
    participant Audio as Render thread

    Host->>Preset: Load and validate before playback
    Host->>Engine: configure(config), setSequence(...)
    Host->>Device: start(prepare, render)
    Device->>Engine: prepare(sampleRate, channels, bufferFrames)
    Engine->>Engine: Create WavetableBank and Voice Pool
    Engine->>Engine: Prepare Sequencer and reset stats
    Engine-->>Device: Ready
    Device->>Audio: Start callback loop
    Host->>Engine: postCommand(Play)
    loop Each device callback
        Audio->>Engine: renderBlock(output, frames)
        Engine->>Engine: Consume bounded commands and MIDI
        Engine->>Audio: Render or fill silence
    end
    Host->>Device: Stop and join audio thread
```

`configure()`、`setSequence()` 和 `prepare()` 只能在音频流未运行时调用。停止命令将状态切到 `Stopped` 并清除活动音符；Host 必须随后停止并 join 设备线程，才可安全地重新配置或 Prepare。`WASAPIDevice::isRunning()` 与 `lastError()` 让文件播放等待循环能发现设备线程提前退出。

## SynthPreset

`SynthPreset` 保存名称、振荡器、振幅 ADSR 与曲线、Voice Filter 类型/启用状态/Cutoff/Q、Filter Envelope 与调制量、Master Gain、Polyphony 和平滑时间。字符串在非实时 JSON 加载时转换为枚举，加载结果进行有限值、范围和采样率检查。无效 Preset 不会在音频回调中被静默替换成默认值。

默认音色与 T7 Demo 保持一致：Sawtooth、ADSR `0.05 / 0.3 / 0.6 / 0.8` 秒/比例、Master Gain `0.15`、8 Voices。设备采样率到达后，Cutoff 再验证低于 Nyquist 的安全界限。示例位于 `main/config/presets/`：`init`、`saw_lead`、`soft_pad`、`square_pluck` 和 `bass`。

## Parameter Smoothing

平滑器无动态内存。对采样率 `f_s` 和平滑时间 `t`，准备阶段计算

```text
N = ceil(f_s * t)
step = (target - current) / N
```

每个音频 Frame 推进一次；最后一个样本直接设为目标，避免浮点累加误差。若 Ramp 中途设置新目标，则从当前值重新计算完整时长的 Ramp。`t = 0` 表示立即更新。Master Gain 在输出削波保护前逐 Frame 平滑；Filter Cutoff 也逐 Frame 平滑，但 Biquad 系数仍每 32 个样本更新一次。

滤波器参数在 Prepare 时严格验证；运行期 Cutoff 命令只接受 `[20 Hz, 0.49 × sampleRate)`，Q、滤波器枚举和包络参数沿用已验证 Preset。Voice 内的系数更新将 Cutoff 限制在有效范围，避免合法运行期参数触发 `IIRDesigner::Biquad` 的异常检查路径。

## EngineCommand 与 MidiEvent

`MidiEvent` 表示 Note On/Off、All Notes Off/All Sound Off 和本阶段的 CC74；`EngineCommand` 表示 Set Master Gain、Set Filter Cutoff、播放控制和 Panic。事件都是固定大小、可平凡复制的数据，不含 `string`、`vector` 或拥有动态内存的成员。

主线程只能通过 `postCommand()` 修改运行时参数。普通命令队列满时返回失败并累计溢出；全局 Panic 与 Stop 通过独立原子紧急标志传递，因此不会被普通队列满阻塞。Stop 还使旧代次的排队命令失效。MIDI 队列继续沿用 T7 generation 溢出恢复：溢出后 Panic 清音并丢弃旧代次事件。

Live MIDI 暂停期间暂存在有界 MIDI 队列中，Resume 后按 FIFO 处理。持续输入可能填满队列；一旦溢出，既有 Panic 路径会清除音符并丢弃旧事件。暂停期间 Sequencer 帧时钟和 DSP 状态冻结，设备输出静音。

CC74 在指定 MIDI 输入声道上映射到全局 Filter Cutoff，范围线性映射到 20 Hz 至约 `0.489 × sampleRate`。这是项目自定义的控制映射，不是完整 General MIDI Controller 实现。Pitch Bend、Aftertouch、Sustain Pedal 和 Modulation Matrix 尚未实现。

## Voice Allocation 与 Voice Stealing

Voice Pool 在 Prepare 阶段固定分配，最多 64 个 Voice。分配总是先选空闲 Voice：

| Policy | 无空闲 Voice 时 |
|---|---|
| `RejectNew` | 拒绝新音符（默认） |
| `StealOldest` | 硬抢占触发序号最早的活动 Voice |
| `PreferReleased` | 先抢占最早进入 Release 的 Voice，否则抢占最老活动 Voice |

每个 `(MIDI channel, note)` 使用固定大小 FIFO 记录 NoteOn 身份。Voice 被抢占后，旧身份仍保留在 FIFO；随后到达的旧 NoteOff 只消费旧身份，不会释放复用该 Voice 的新音符。队列容量不足时记录待消费的拒绝音符 Tombstone，避免旧 NoteOff 错配。All Notes Off 进入 Release，All Sound Off 立即静音。统计记录 Voice Stealing 次数。

Stealing 当前是硬切换，没有淡出或交叉渐变，因此不能保证无 Click；`RejectNew` 仍是默认策略。

## Transport 状态机

```mermaid
stateDiagram-v2
    [*] --> Unprepared
    Unprepared --> Ready: prepare
    Ready --> Playing: Play
    Playing --> Paused: Pause
    Paused --> Playing: Resume
    Playing --> Stopped: Stop
    Paused --> Stopped: Stop
    Ready --> Stopped: Stop
    Playing --> Finished: Sequence + release tail complete
    Finished --> Playing: Play / replay from start
    Stopped --> Playing: Play / restart from start
    Stopped --> Ready: prepare again
    Finished --> Ready: prepare again
    Unprepared --> Error: invalid callback format / processing failure
    Ready --> Error: processing failure
    Playing --> Error: Sequencer / callback bounds failure
    Error --> Ready: prepare again
```

Pause 冻结 Sequencer 和 DSP，并向设备写静音；Resume 从暂停的 MIDI 帧和 Voice 状态继续。Stop 静音所有 Voice、清理 MIDI 代次并将序列复位。文件完成状态只在 Sequencer 事件耗尽且 Release 尾音结束后产生。Seek、Loop 和播放速率修改不在本阶段范围内。

## 统计与实时安全

`EngineStats` 包含 Rendered Frames、Callback Count、Active/Peak Voices、Rejected Notes、Voice Stealing、两条队列溢出、Peak Render Time、Callback Budget Overruns 和设备采样率/声道/缓冲帧。音频线程每个 Block 更新一次统计，并通过原子字段和版本号发布一致快照；主线程不读取音频线程的普通可变状态。

Render 时间测量默认关闭；`--stats` 开启 `steady_clock` 计时。回调预算为 `frames / sampleRate`。预算超限只表示这次微基准时间超过理论块时长，不能据此宣称发生 WASAPI Underrun。真实 Glitch、端到端延迟和硬件缓冲行为仍需实体设备测量。

Render Callback 不分配内存、不扩容 Vector、不读取文件、不解析 JSON、不构造波表、不记录日志、不睡眠，也不执行无界事件循环。Prepare 失败会显式返回错误；运行期参数在进入 DSP 前验证。实时测量仍需结合具体 WASAPI 设备与平台调度验证。

## Release Benchmark

运行方式：

```powershell
cmake -S main -B main/build-wasapi -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build main/build-wasapi --config Release
.\main\build-wasapi\wavetable_benchmark.exe
```

Benchmark 在本次 Windows + MinGW-w64 Release 环境运行。每个配置先预热 30 个 Block，再计时 301 个 Block；矩阵覆盖 8/16/32/64 Voices、44.1/48/96 kHz、128/256/512 帧和 Filter 开/关。下表摘录真实输出，单位为微秒：

| Sample Rate | Voices | Filter | Block | Average | P95 | P99 | Max | Average Budget | Realtime × |
|---:|---:|:---:|---:|---:|---:|---:|---:|---:|---:|
| 44.1 kHz | 64 | On | 512 | 898.760 | 1443.2 | 1568.7 | 2202.6 | 7.74% | 12.92 |
| 48 kHz | 16 | On | 256 | 87.249 | 139.1 | 195.7 | 229.6 | 1.64% | 61.13 |
| 48 kHz | 64 | On | 256 | 830.974 | 721.7 | 6421.7 | 34558.1 | 15.58% | 6.42 |
| 96 kHz | 64 | On | 512 | 855.221 | 1325.0 | 1717.6 | 3231.6 | 16.04% | 6.24 |

该次运行出现明显 OS 调度离群值（48 kHz / 64 Voices / Filter On / 256 帧的最大值约 34.6 ms，P99 约 6.42 ms）。这些数据不是硬件延迟或真实 WASAPI 播放结果，也不能保证不同电脑的实时性能。正式比较应在固定电源/负载条件下重复多轮，并单独测量真实音频设备 Glitch。

## CLI

```text
realtime_synth --help
realtime_synth --demo [options]
realtime_synth --list-midi
realtime_synth --file <path.mid> [options]
realtime_synth --midi-config <path.json> [options]
realtime_synth --live <device-index> [options]
```

支持 `--preset <path.json>`、`--polyphony <1..64>`、`--gain <0..4>`、
`--stats`、`--voice-policy <reject|oldest|released>` 和
`--cc74-channel <0..15>`。`--midi-config` 使用 JSON 的 `midiFile` 字段；
`--strict-midi` 禁止对调字段的兼容恢复。Live 模式可选 `--interactive`，在控制线程使用
`gain <value>`、`cutoff <Hz>`、`pause`、`resume`、`panic`、`quit`。没有创建会阻塞程序退出的 stdin 辅助线程；非交互 Live 模式由 Ctrl+C 结束。

示例：

```text
realtime_synth --file song.mid --preset main/config/presets/soft_pad.json --polyphony 32 --stats
realtime_synth --midi-config main/config/synth_config.json --stats
realtime_synth --live 0 --preset main/config/presets/saw_lead.json --polyphony 16 --interactive
```

## 验证结果与边界

- MinGW-w64 Release 全目标构建成功；CTest 16/16 通过。
- MinGW-w64 Debug 全目标构建成功；CTest 16/16 通过，Debug 验证了 Release 下可能被 `NDEBUG` 关闭的断言。
- 覆盖 Preset、Smoother、分配策略、命令队列、Transport、AudioEngine、既有 MIDI/TempoMap/Sequencer 与 WAV 路径测试。
- 新增 MIDI 头字段严格模式/兼容恢复测试、恢复时拒绝尾随数据、CC74 截止频率响应、64 Voices 多块渲染和 MIDI Panic 测试。
- `realtime_synth --help` 已在 CTest 中运行。
- 已使用 WASAPI 实际播放 `main/assets/midi/demo.mid`；设备为 48 kHz、2 声道，约 2.86 秒后正常结束。五个 Preset 均完成加载和播放冒烟测试。
- `--list-midi` 返回 `No MIDI input devices found.`；实体 MIDI 键盘、CC74 硬件操作和设备拔除测试因此仍待目标设备验证。
- `main/config/synth_config.json` 指向 `main/assets/midi/demo.mid`；默认素材不依赖 `cmake-build`。Touhou MIDI 留在用户本地的忽略构建目录，不纳入仓库示例。
- 离线渲染以源码 `main/config/` 和 `main/assets/` 为输入，生成的 notes JSON 与 WAV 输出写入 CMake binary directory。
- 尚未运行 ThreadSanitizer；Windows MinGW 目标的 Sanitizer 支持与当前运行环境不匹配。
- Stop/Panic 的控制线程约定为单生产者；不要从多个控制线程并发调用 `postCommand()`。
- 硬抢占可能产生 Click；队列容量和回调事件上限是有界设计，不等于对任意 MIDI 事件密度的无损承诺。

后续可以在不改动 DSP 核心的前提下添加 GUI Host、插件适配器或游戏音频调度器；真实插件/游戏集成还需补充对应 Host 生命周期、设备时钟和实时性验证。

## T9：最终验收清单

### T9.1：自动化构建与测试

- [x] Release 全量 CTest：16/16 通过。
- [x] Debug 全量构建和 CTest：16/16 通过，断言保持启用。

### T9.2：播放与输入验证

- [x] WASAPI 播放仓库 demo MIDI；48 kHz 输出约 2.86 秒，符合 2 秒音符时长加 Release 和设备排空。
- [x] 五个 Preset 均加载并完成 MIDI 播放冒烟测试；主观音色比较待人工确认。
- [x] 自动化验证 CC74 cutoff 映射、Pause/Resume 与 All Sound Off。
- [ ] 实体 MIDI 键盘/CC74：当前系统没有检测到 WinMM 输入设备，待连接设备复测。

### T9.3：压力与设备故障

- [x] 自动化 64 Voices 压力渲染、多块连续性和 Panic 清音测试。
- [ ] 长时间连续播放、目标设备高压测试及实际 WASAPI 设备断开/异常退出测试。

### T9.4：素材与生成物

- [x] 默认测试素材改为 `main/assets/midi/demo.mid`，配置不再依赖构建目录。
- [x] 构建目录里的个人 MIDI、生成 notes JSON 和 WAV 已从版本跟踪移除但保留本机文件；生成输出由 `.gitignore` 忽略。
- [x] 仓库 demo MIDI 为项目生成的短音型，不含第三方歌曲素材；其他 MIDI 素材公开分发前仍须确认许可。

### T9.5：文档

- [x] 更新实时音频文档。
- [x] 更新实时 MIDI 文档并补入 T8 配置、严格 MIDI 解析和恢复策略。

### T9.6：发布准备

- [x] README 更新配置路径、CLI 示例、测试结果与硬件验证限制。
- [x] 本地 `main` 已包含 Lesson 10 实现。
- [ ] 创建稳定版本 Tag：待硬件验收完成并确定版本号；当前未创建 Tag。
