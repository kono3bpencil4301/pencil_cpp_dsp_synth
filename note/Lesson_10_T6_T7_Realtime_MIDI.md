# Lesson 10：实时 MIDI Sequencer 与 WinMM 输入

本文记录 MIDI 文件帧级调度、WASAPI 实时事件消费、WinMM MIDI 输入和队列溢出恢复的实现约定。

## 处理流程

```mermaid
flowchart LR
    MIDI["SMF 0/1 文件"] --> Reader["MidiFileReader"]
    Reader --> Sequence["MidiSequence：绝对 tick + tempo changes"]
    Sequence --> Tempo["MidiTempoMap：tick → absolute frame"]
    Tempo --> Scheduler["MidiSequencer：稳定排序的 ScheduledMidiEvent"]
    Scheduler --> Engine["AudioEngine / WASAPI Render Callback"]
    Engine --> Dispatch["dispatchMidiEvent"]
    Dispatch --> Synth["RealtimeSynth"]
    Synth --> Voices["VoiceManager → Voice → Oscillator"]

    Device["Windows MIDI Device"] --> WinMM["WinMM CALLBACK_FUNCTION"]
    WinMM --> Decode["短消息解码器"]
    Decode --> Queue["SPSC 队列：WinMM 单生产者"]
    Queue --> Engine
```

WASAPI 的 Prepare 阶段取得设备采样率、声道数和缓冲帧数，并构造
`AudioEngine` 与其 `RealtimeSynth`。MIDI 文件也在这一阶段完成 TempoMap 和事件表准备。
Render Callback 不创建波表、不排序 MIDI 事件、不分配队列内存，也不访问设备配置界面。

## TempoMap 与顺序语义

- 仅支持 SMF format 0/1 和 PPQ time division；SMPTE division、零 PPQ、
  零 tempo、零采样率及无法表示的帧位置均会被拒绝。
- 默认读取器只在轨道数明显不可能且剩余内容全部通过完整轨道解析时，才兼容恢复
  Track Count/PPQ 对调；可通过 `MidiReadOptions::headerPolicy = Strict` 禁用恢复，
  CLI 可使用 `--strict-midi`。兼容结果会在 `MidiSequence` 中标记并由 CLI 警告。
- 没有 tempo meta event 时使用 MIDI 默认值 500,000 微秒/四分音符。
- Tempo changes 在初始化时按 tick 排序一次。相同 tick 按 track index 递增应用；
  同一轨道、同一 tick 的多个 tempo change 保留文件中的原始顺序。因此同 tick
  最后应用的 tempo 控制之后的时间段。
- MIDI 事件先按 tick、track index、轨内顺序排序，再转换为绝对帧。帧位置采用
  最接近的整数帧舍入；同一帧内保留上述确定性顺序。
- Note On velocity 0 等价于 Note Off。CC 120/123 分别作为 All Sound Off /
  All Notes Off 处理；T8 另将指定声道的 CC74 自定义映射为全局滤波器 Cutoff。
  普通 CC、Pitch Bend、Aftertouch 和 Program Change 不驱动合成器。
- VoiceManager 以 channel/note 的 FIFO 音符身份处理重复 Note On。抢占后的旧
  Note Off 只消费旧身份，不会释放后来复用 Voice 的音符。文件结尾会追加全局
  All Notes Off，处理没有配对 Note Off 的音符并等待 release tail。

## 实时工作预算

- 文件事件在播放前生成，Render Callback 根据事件帧位置切分子块，使事件在目标
  样本帧生效。
- `MidiSequencer::MaxEventsPerCallback` 为 1024。Prepare 阶段会检查任意一个
  设备缓冲区窗口内的事件密度；超过预算的 MIDI 文件会在开始播放前报错，而不是
  在音频线程静默丢弃事件。
- Render Callback 收到的帧数不得超过 Prepare 阶段的 `bufferFrames`；违反时会
  立即静音并设置错误标志，由主线程停止播放。
- 文件最后事件触发后，Synth 继续渲染 ADSR release tail；所有 Voice 结束后
  `MidiSequencer::isFinished()` 才变为 true。CLI 随后等待一个设备缓冲区排空。
- Live Input 暂未把 WinMM 短消息时间戳映射为音频帧，事件在音频回调边界分发；
  当前帧级调度保证适用于 MIDI 文件 Sequencer。

## SPSC 所有权与溢出恢复

Live 模式严格保持单生产者/单消费者：

1. 唯一生产者：单个 WinMM MIDI 输入设备的回调线程。
2. 唯一消费者：WASAPI Render Callback。
3. 主线程只负责设备选择、启动、停止和读取统计，不向 MIDI 队列写入事件。

T8 增加独立的 `EngineCommandQueue`，由 CLI 控制线程写入、音频线程读取；
参数和播放控制命令不与 MIDI 演奏事件共用队列。全局 Stop/Panic 走独立原子紧急信号。

队列容量为 1024，环形缓冲区预留一个槽位，因此最多可排队 1023 条消息。
音频回调每轮最多取出 256 条，避免输入突发造成无界实时工作。

队列满时，生产者增加 generation、记录 overflow 并设置 Panic 标志。下一次音频
回调执行 All Sound Off，然后只分发当前 generation 的消息；旧事件被消费并丢弃，
不会在清理后重新触发悬挂音符。队列计数和拒绝的 Note On 会在停止时由 CLI 输出。

## 命令行

```text
realtime_synth --help
realtime_synth --demo
realtime_synth --list-midi
realtime_synth --file <path.mid>
realtime_synth --midi-config <path.json>
realtime_synth --file <path.mid> --strict-midi
realtime_synth --live <device-index>
```

`--file` 在主线程解析文件，在 Prepare 阶段进行帧调度；`--midi-config` 从 JSON 的
`midiFile` 字段读取路径（相对路径以 JSON 文件所在目录为基准）。增加
`--strict-midi` 会拒绝 Track Count/PPQ 对调恢复；默认兼容模式仅在严格结构校验通过后恢复。`--demo` 使用
内存中的 MIDI 序列并经过相同的 Sequencer。`--live` 只打开一个 WinMM 输入设备，默认通过 Ctrl+C 退出；增加 `--interactive`
后可输入 `gain`、`cutoff`、`pause`、`resume`、`panic` 和 `quit`。主线程不会
使用阻塞 stdin 辅助线程。指定声道的 CC74 是 T8 加入的项目自定义 Cutoff 映射；
Pitch Bend 和其他通用 Controller 尚未映射。
对外发布的演示素材应使用 `main/assets/midi/` 中经许可确认的 MIDI；构建目录中的
个人 MIDI 和生成文件不应作为仓库示例分发。

T8 的 Preset、AudioEngine、Transport、实时统计及完整验收记录见
[`Lesson_10_T8_Realtime_Synth_Engine.md`](Lesson_10_T8_Realtime_Synth_Engine.md)。

## 验证

从仓库根目录构建并运行测试：

```powershell
cmake -S .\main -B .\main\build-wasapi -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build .\main\build-wasapi --target realtime_synth biquad_test midi_file_reader_test voice_test wavetable_test realtime_synth_test spsc_ring_buffer_test midi_tempo_map_test midi_event_test midi_sequencer_test
ctest --test-dir .\main\build-wasapi --output-on-failure
```

自动化测试覆盖 piecewise tempo、同 tick tempo 顺序、无效输入和溢出、MIDI 解码、
SPSC 满队列及 generation 恢复、帧级 Note On/Off、跨块连续性、release tail 和事件预算。
`realtime_synth --help` 不要求音频或 MIDI 硬件。

WASAPI 设备输出、真实 MIDI 设备枚举/输入、长时间压力和端到端延迟仍需在目标
Windows 硬件上验证；自动化测试不代表这些硬件路径已经完成实测。
