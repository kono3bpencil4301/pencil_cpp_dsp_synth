> # MiniAudioDSP Lab
>
> 博客链接：https://kono3bpencil4301.github.io/kono3bpencil4301AudioLab.github.io

一个基于 C++ 的数字音频处理与合成器开发实验项目。

本项目不依赖任何高级音频框架，从底层理解计算机如何存储、处理并生成声音。通过逐步实现数字合成器的核心模块，探索：

- C++ 工程开发
- 数字信号处理（DSP）
- 音频工程
- 电子音乐制作
- 声音设计

---

# Project Introduction

声音是物理世界中的连续信号，而计算机只能处理离散的数据。

那么：

> 空气中的振动，究竟如何转换为计算机中的数字？
> 一个合成器，又是如何通过数学模型创造声音？

MiniAudioDSP Lab 通过 C++ 从零构建一个数字合成器系统，逐步探索声音从物理振动、模拟信号、数字采样、DSP 算法到声音输出的完整过程。

本项目已实现：

- PCM 数据处理与 WAV 文件生成
- 基于傅里叶级数的加法合成器
- 波形表（Wavetable）驱动的多种波形振荡器
- ADSR 包络（状态机 + 线性 / 非线性插值）
- Voice 架构（单音合成器单元）
- PolySynth 复音合成器（和弦与琶音）

---

# Project Motivation

作为一个电子音乐爱好者，我长期关注：

- 合成器（Synthesizer）
- 音色设计（Sound Design）
- 数字音频技术（Digital Audio）

在学习编程过程中，我逐渐发现：很多软件开发停留在应用层，而音频工程连接了数学、信号处理、编程语言、硬件接口与艺术创作。

因此，我希望通过 C++ 从底层重新理解声音，建立一个**从数学模型到声音创造之间的完整技术链路**。

---

# Core Concept

一个数字合成器本质上是：

```
数学模型 → 数字信号 → DSP 算法 → 声音输出
```

例如，正弦函数 $x(t) = A\sin(2\pi ft)$ 可以成为一个数字振荡器。

傅里叶分析可以解释：**为什么复杂声音可以由多个简单波形组成。**

ADSR 包络可以控制：**声音随时间的音量变化，让声音拥有"生命"。**

复音合成器可以管理：**多个独立 Voice 同时演奏和弦与琶音。**

因此，电子音乐中的音色，本质上也是数字信号处理的结果。

---

# Development Roadmap

## Phase 1：Digital Audio Foundation

状态：✅ Completed

目标：理解计算机如何存储声音。

内容：
- PCM（Pulse Code Modulation）
- Sample Rate / Bit Depth / Channel Layout
- WAV / RIFF Format
- Little Endian

成果：
- 手写 WAV 文件生成器
- C++ PCM 数据写入

教程：
- 《让 C++ 发出第一声：从 PCM 样本到手写 WAV 文件》

---

## Phase 2：Additive Synthesis & Digital Oscillator

状态：✅ Completed

目标：通过傅里叶级数实现加法合成器，用波形表驱动多种波形振荡器。

内容：
- Fourier Series（傅里叶级数）
- Harmonics（谐波）与 Partial（泛音分量）
- Phase Accumulator（相位累加器）
- Anti-Aliasing（抗混叠）
- Sine / Square / Sawtooth / Triangle 波形表
- AdditiveWavetableFactory 波形表工厂

成果：
- 加法合成器 `AdditiveSynth`
- 波形表工厂 `AdditiveWavetableFactory`
- 带相位累加器的 wavetable 振荡器 `Oscillator`

教程：
- 《让 C++ 学会合成声音：从傅里叶级数到第一台软件合成器》

---

## Phase 3：ADSR Envelope

状态：✅ Completed

目标：实现 ADSR 包络，让声音拥有音量随时间变化的"生命感"。

内容：
- ADSR 状态机（Attack → Decay → Sustain → Release）
- 线性插值
- 非线性插值（幂函数曲线：EaseIn / EaseOut）
- 曲线强度（Curve Strength）控制

成果：
- 完整的 ADSR 包络 `EnvelopeADSR`
- 支持线性与非线性插值，可独立配置各阶段曲线类型与强度

教程：
- 《让声音活起来：从状态机到线性插值，C++ 手搓 ADSR 包络（上）》
- 《让声音活起来：线性插值到非线性插值，C++ 手搓 ADSR 包络（中）》

---

## Phase 4：Voice Architecture & PolySynth

状态：✅ Completed

目标：构建 Voice 架构，实现多音符复音演奏（和弦与琶音）。

内容：
- Voice 单音合成器单元（Note + Oscillator + EnvelopeADSR）
- PolySynth 复音合成器（Voice 池管理）
- 和弦（Chord）：多 Voice 同时发声
- 琶音（Arpeggio）：多 Voice 错开时间依次进入
- `startTimes` 延迟触发机制

成果：
- `Voice` 类：组合振荡器 + 包络 + 音符参数
- `PolySynth` 类：管理 Voice 池，支持和弦与琶音
- 输出 `poly_chord.wav`（C 大调三和弦）与 `poly_arpeggio.wav`（C 大调琶音）

教程：
- 《让多个音符共同演奏，C++ 手搓 ADSR 收尾以及 PolySynth》

---

## Phase 5：Digital Filter

状态：✅ Completed

目标：实现数字滤波器，塑造声音的频率结构。

内容：
- FIR 滤波器
- 一阶 IIR 滤波器
- Biquad 共振滤波器
- Low Pass、High Pass、Band Pass 和 Notch
- Resonance / Q 参数
- Filter ADSR 包络
- 动态 Cutoff 调制

当前低通输出包括原始音频、FIR、一阶 IIR 和 Biquad，分别以
`_dry.wav`、`_fir.wav`、`_iir.wav` 和 `_biquad.wav` 结尾。
在音轨的 JSON 配置中设置 `cutoff`（Hz）和 `resonance`（Biquad 的 Q 值）：

```json
"cutoff": 1000.0,
"resonance": 3.0
```

`resonance` 必须是正数；省略时默认为约 0.707（Butterworth 响应），
增大 Q 会增强截止频率附近的共振。旧配置无需修改。各 WAV 输出在峰值
超过 1 时会单独降低增益以避免削波，因此比较响度时需考虑自动增益。

每个 `Voice` 可以使用独立的 Biquad 滤波器和 Filter ADSR。
Filter ADSR 通过八度比例调制截止频率，使滤波器参数随音符生命周期变化。
此处描述的是离线渲染路径。实时参数平滑与实时合成器性能基准已在 Phase 7
（T8）实现；离线渲染仍不会在运行中接收实时参数命令。

教程：
- [`note/lesson_06/让 C++ 学会过滤声音（1）：从相位抵消到手搓 FIR 数字滤波器.md`](note/lesson_06/让 C++ 学会过滤声音（1）：从相位抵消到手搓 FIR 数字滤波器.md)
- [`note/lesson_07/让 C++ 塑造音色：从 FIR、IIR 到 Biquad 共振滤波器.md`](note/lesson_07/让 C++ 塑造音色：从 FIR、IIR 到 Biquad 共振滤波器.md)

---

## Phase 6：MIDI System

状态：✅ Completed

目标：让合成器能够读取 MIDI 文件，并将音符事件转换为可编辑的合成器输入。

内容：
- Standard MIDI File Header 和 Track Chunk 解析
- Delta Time、绝对 Tick 和 MIDI VLQ
- Note On / Note Off / Running Status
- Meta Event、Tempo Event 和 End of Track
- MIDI 音符事件转换为 JSON 音符序列
- `synth_config.json` 与 `<midi 文件名>_notes.json` 分离配置
- `synth_config.json` 的 `midiFile` 可指定相对该 JSON 文件的 MIDI 路径
- 仓库自带的短音阶测试素材位于 `main/assets/midi/demo.mid`；不依赖构建目录
- 根据 MIDI 音符序列驱动 `Voice`、`PolySynth` 和 WAV 输出

```
MIDI File → MidiFileReader → MIDI Notes JSON → Synth Engine → WAV Output
```

MIDI 文件由 `MidiFileReader::load()` 读取，解析结果会按音轨转换为
`noteNumber`、`noteVelocity`、`holdTimes` 和 `startTime` 等字段。
合成器参数保存在 `synth_config.json` 中，运行时与 MIDI 音符 JSON 合并，
从而可以独立修改音色和音符序列。

当前 Phase 6 主要完成离线 MIDI 文件工作流。实时输入属于后续实时引擎；
当前只实现了文档说明的自定义 CC74 滤波器 Cutoff 映射，不代表完整 MIDI
Controller 支持。

教程：
- [`note/lesson_09/从手写MIDI文件解析器到可配置的MIDI驱动软件合成器.md`](note/lesson_09/从手写MIDI文件解析器到可配置的MIDI驱动软件合成器.md)

---

## Phase 7：Realtime Audio Engine

状态：✅ Completed

### 目标

基于 Windows 原生 WASAPI 实现实时音频播放，不依赖第三方音频框架。

### 技术方案

- C++17
- Windows Core Audio / WASAPI
- Shared Mode
- Event-driven Audio Rendering
- Float32 PCM
- Windows SDK
- SPSC lock-free event queue

### T7.1：WASAPI Playback Prototype

实现内容：

- 获取 Windows 默认音频输出设备
- 查询设备混音格式
- 初始化共享模式音频客户端
- 使用 `IAudioRenderClient` 获取和提交音频缓冲区
- 使用事件驱动机制持续生成 PCM
- 通过 `PrepareCallback` 在音频流启动前获取采样率、声道数和缓冲帧数
- 在 Prepare 阶段创建并配置实时合成器，避免在 Render Callback 中生成波表
- 正常停止音频流并释放设备资源

### T7.2：Realtime Synth 与 SPSC Event Queue

- `RealtimeSynth::prepare()` 根据设备格式初始化 `VoiceManager` 和 `WavetableBank`。
- Render Callback 只处理已准备好的 Voice，并将单声道合成结果写入设备声道。
- `SpscRingBuffer<T, Capacity>` 使用原子索引在单生产者与单消费者之间传递事件。
  `Capacity` 必须是 2 的幂；环形缓冲区会预留一个槽位用于区分满和空。
- `spsc_ring_buffer_test` 覆盖 FIFO 顺序、满/空状态以及 100 万条并发传输，
  CTest 超时设为 30 秒。

### T7.3：MIDI 文件实时 Sequencer

- `MidiTempoMap` 将 PPQ tick 按默认及后续 tempo changes 换算为绝对音频帧，
  支持 SMF format 0/1，并对无效 PPQ、tempo、采样率和帧溢出进行检查。
- 同一 tick 的事件按 track index、轨内原始顺序稳定排序；tempo 同 tick 时，
  按 track index 递增后应用，最后一个 tempo 用于后续 tick。
- `MidiSequencer` 在 Prepare 阶段生成帧位置事件，Render Callback 按事件边界
  切分音频块。每个设备缓冲区最多处理 1024 个 MIDI 事件；超出密度的文件会在
  播放前被拒绝，超出 Prepare 缓冲区大小的回调会报告错误并静音。
- 播放结束时为仍按下的音符发送 All Notes Off，并等 ADSR release tail 完成后
  才报告 Sequencer 完成。

### T7.4：WinMM MIDI Input 与命令行

- `MidiInputWinMM` 枚举并打开 Windows MIDI 输入设备；短消息解码器支持
  Note On、Note Off、零力度 Note On、All Notes Off、All Sound Off，以及指定
  MIDI 声道的自定义 CC74 全局滤波器 Cutoff 映射。
- WinMM 回调是实时队列唯一生产者，WASAPI Render Callback 是唯一消费者；
  主线程不写入该队列。队列容量为 1024（可用 1023），每次回调最多取出 256 条。
- 队列溢出会增加 generation 并请求 Panic；音频线程执行 All Sound Off 并丢弃
  旧 generation 事件，防止积压的 Note On 在清理后重新触发。
- 实时 MIDI 文件、Demo 和 Live Input 通过同一事件分发函数进入 `RealtimeSynth`。
  Live Input 当前在音频回调边界分发；MIDI 文件事件由 Sequencer 做帧级调度。
- 命令行入口支持 `--help`、`--demo`、`--list-midi`、`--file <path.mid>` 和
  `--midi-config <path.json>`、`--live <device-index>`。
- `--midi-config` 从 JSON 的 `midiFile` 字段加载 MIDI；也可继续用 `--file`
  直接指定 MIDI 文件。默认兼容模式会严格验证后恢复特定的 Track Count/PPQ
  对调头；`--strict-midi` 禁止此兼容恢复。实时音色仍由 `--preset` 单独配置。
- 示例：`realtime_synth --midi-config main/config/synth_config.json --stats`；
  直接加载仓库演示素材可用 `realtime_synth --file main/assets/midi/demo.mid`。
- 默认 demo MIDI 是项目内生成的简短测试音型，不含第三方歌曲素材；请勿将个人
  MIDI 文件放入构建目录后误作为可公开分发的示例。

更多实现约定和时序图见
[`note/Lesson_10_T6_T7_Realtime_MIDI.md`](note/Lesson_10_T6_T7_Realtime_MIDI.md)。

### T8：可配置实时合成引擎

- `SynthPreset` 与 JSON 预设在设备 Prepare 阶段应用，保留原始默认锯齿波、
  ADSR、Gain 和 8 Voice 行为；示例音色位于 `main/config/presets/`。
- `ParameterSmoother` 以样本为单位平滑 Master Gain 和 Filter Cutoff。
- `AudioEngine` 将 DSP、MIDI Sequencer、两条独立 SPSC 队列、Transport 和
  实时统计组合在平台无关核心库中；Windows 设备与 WinMM 仍位于 Host 层。
- Transport 支持 Ready、Playing、Paused、Stopped、Finished 和 Error；Pause
  冻结合成与文件播放时钟、向设备输出静音。暂停期间到达的 Live MIDI 暂存，
  Resume 后按 FIFO 处理；溢出时按既有 Panic 机制清音。
- Voice Pool 支持 RejectNew、StealOldest 和 PreferReleased。重复音符使用
  固定大小的音符身份队列，避免被抢占后的旧 NoteOff 释放新 Voice。Stealing
  为硬抢占，仍可能产生 Click。
- Stop 与全局 Panic 使用独立原子紧急信号，不会因普通命令队列满而丢失。
- CLI 增加 `--preset`、`--polyphony`、`--gain`、`--stats`、`--voice-policy`、
  `--cc74-channel` 和 Live 模式下可选的 `--interactive`。
- 实时统计包括 Callback/Frame、Voice、拒绝音符、抢占次数、队列溢出、峰值
  Render Time、回调预算超限及设备格式。预算超限不是 WASAPI Underrun 的证明。
- CMake 提取 `pencil_audio_core` 与 Windows-only `pencil_audio_windows`；
  旧离线渲染 `main` 保持独立并保留原 JSON 语义。

开发设计与实验记录见
[`note/Lesson_10_T8_Realtime_Synth_Engine.md`](note/Lesson_10_T8_Realtime_Synth_Engine.md)。

### 测试结果

- MinGW-w64 Release 下，`main`、`realtime_synth`、Windows 后端及全部测试目标
  均可构建。
- Release 与 Debug CTest 均为 16/16；Debug 构建启用 `assert`，用于验证依赖断言的既有用例。
- CTest 覆盖 Preset、Smoother、分配策略、命令队列、Transport、AudioEngine、
  64-voice 压力/Panic、CC74 截止频率映射、TempoMap、样本级事件调度、分块连续性、
  尾音结束、队列溢出恢复及 CLI 帮助。
- 已在 WASAPI 输出设备上播放仓库 demo MIDI；48 kHz 下输出约 2.86 秒，对应 2 秒
  MIDI 音符时长、Release 尾音和设备缓冲排空。
- 五种 Preset 均完成加载和 MIDI 播放冒烟测试；听感比较仍需人工确认。
- 本次 `--list-midi` 未发现 WinMM 输入设备，因此实体 MIDI 键盘、CC74 控制器及
  输入设备断开流程尚未完成硬件验证。

### 下一步

1. 使用真实 Windows 音频设备和 MIDI 控制器验证播放、设备枚举和队列溢出恢复。
2. 测量端到端延迟、CPU 占用和长时间播放稳定性。
3. 后续增加 Pitch Bend、更多 MIDI Controller、输入时间戳调度和无 Click 的 Voice
   Stealing。

# Technology Stack

## Programming Language

- C++17

## Build System

- MSVC (cl.exe) / g++ (MSYS2)
- VS Code

## Audio Technology

- PCM
- WAV / RIFF
- DSP Algorithm
- Additive Synthesis
- ADSR Envelope
- WASAPI / WinMM MIDI

## Mathematics

- Fourier Series
- Signal Processing
- Numerical Computing

## Development Tools

- Git
- Audacity
- Python (Audio Analysis)

---

# Project Structure

```text
pencil_mini_audio_lab/
├── main/
│   ├── src/
│   │   ├── audio/                       # WAV、PCM 与 WASAPI
│   │   ├── config/                      # 离线配置与实时 Preset loader
│   │   ├── core/                        # 固定大小的引擎命令
│   │   ├── dsp/                         # 实时参数平滑
│   │   ├── engine/                      # AudioEngine、Transport 与统计
│   │   ├── midi/                        # SMF、TempoMap、Sequencer、WinMM 输入
│   │   ├── synth/                       # 振荡器、Voice、合成器
│   │   └── realtime_main.cpp            # 实时 CLI 入口
│   ├── config/presets/                  # 实时 SynthPreset JSON 示例
│   ├── tests/                           # 单元与集成测试
│   └── CMakeLists.txt
├── note/                                # 教程、T6/T7 MIDI 与 T8 Engine 文档
├── legacy/                              # 历史课程代码存档
│   ├── Lesson_01/                       # PCM & WAV
│   ├── Lesson_02/                       # 加法合成器
│   └── Lesson_03/                       # ADSR 包络（线性）
└── README.md
```

---

# Technical Articles

| 期数  | 标题                                                         | 核心内容                                                |
| :---: | ------------------------------------------------------------ | ------------------------------------------------------- |
|  01   | 让 C++ 发出第一声：从 PCM 样本到手写 WAV 文件                | 数字音频基础、PCM、WAV 格式、二进制文件写入、正弦波生成 |
|  02   | 让 C++ 学会合成声音：从傅里叶级数到第一台软件合成器          | Fourier Series、Harmonics、加法合成器、波形表           |
|  03   | 让声音活起来：从状态机到线性插值，C++ 手搓 ADSR 包络（上）   | ADSR 状态机、线性插值、Attack/Decay/Sustain/Release     |
|  04   | 让声音活起来：线性插值到非线性插值，C++ 手搓 ADSR 包络（中） | 幂函数曲线、EaseIn/EaseOut、Curve Strength              |
|  05   | 让多个音符共同演奏，C++ 手搓 ADSR 收尾以及 PolySynth         | Voice 架构、PolySynth、和弦、琶音                       |

---

# Current Progress

## Completed

✅ WAV Writer（手写 RIFF/WAV 文件生成）

✅ PCM Generator（PCM 采样点生成与写入）

✅ Additive Synthesis（基于傅里叶级数的加法合成器）

✅ Wavetable Oscillator（波形表驱动的振荡器，支持 4 种波形）

✅ ADSR Envelope（状态机 + 线性 / 非线性插值）

✅ Voice Architecture（单音合成器单元）

✅ PolySynth（复音合成器，和弦与琶音）

✅ Digital Filters（FIR、IIR 与 Biquad）

✅ MIDI File Workflow（MIDI 文件解析与离线渲染）

✅ Realtime Synth、MIDI 文件帧级 Sequencer 与 SPSC Ring Buffer

✅ WinMM MIDI Input、事件分发和命令行模式

✅ Synth Preset、平滑参数、AudioEngine、Transport 与 Voice Allocation

## Future

📌 WASAPI 实际设备验证、延迟与稳定性测试

📌 Pitch Bend / 完整 MIDI Controller 与无 Click 的 Voice Stealing

---

# Long-Term Vision

未来三年，希望逐步完成一个完整的 C++ 数字合成器框架。

最终目标不是简单复刻商业合成器，而是通过工程实践深入理解：

- 数字信号处理
- 音频软件架构
- 声音生成机制

希望通过这个项目建立：

```
Mathematics → Signal Processing → Programming → Electronic Music
```

之间的连接。

---

# License

MIT License
