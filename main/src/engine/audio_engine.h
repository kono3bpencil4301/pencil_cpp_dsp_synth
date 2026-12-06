#pragma once

#include "engine_command_queue.h"
#include "engine_config.h"
#include "engine_stats.h"
#include "midi/midi_file_reader.h"
#include "transport.h"
#include "midi/midi_event_queue.h"
#include "midi/midi_sequencer.h"
#include "synth/realtime_synth.h"

#include <atomic>
#include <cstddef>
#include <cstdint>

class AudioEngine
{
public:
    static constexpr std::size_t MaxCommandsPerCallback = 64;
    static constexpr std::size_t MaxMidiEventsPerCallback = 256;

    void configure(const EngineConfig &config);
    void setSequence(miniaudiodsp::MidiSequence sequence);
    void prepare(
        std::uint32_t sampleRate,
        std::uint32_t channels,
        std::uint32_t bufferFrames);

    bool postCommand(const EngineCommand &command) noexcept;
    bool postMidiEvent(const MidiEvent &event) noexcept;

    void renderBlock(float *output, std::uint32_t frames) noexcept;

    EngineStats getStats() const noexcept;
    EngineState state() const noexcept { return transport.state(); }

private:
    static constexpr std::uint32_t kUrgentStop = 1U;
    static constexpr std::uint32_t kUrgentPanic = 2U;

    void processUrgentControls() noexcept;
    void processCommands() noexcept;
    void processCommand(const EngineCommand &command) noexcept;
    void processMidiEvents() noexcept;
    void stopOnAudioThread() noexcept;
    void beginPlayback() noexcept;
    void publishStats(std::uint32_t frames) noexcept;
    void renderSilent(float *output, std::uint32_t frames) const noexcept;

    EngineConfig config;
    RealtimeSynth synth;
    miniaudiodsp::MidiSequencer sequencer;
    MidiEventQueue<> midiEvents;
    EngineCommandQueue<> commands;
    Transport transport;
    miniaudiodsp::MidiSequence sequence;
    std::uint32_t sampleRate = 0;
    std::uint32_t channels = 0;
    std::uint32_t bufferFrames = 0;
    std::uint32_t midiConsumerGeneration = 0;
    std::uint32_t commandConsumerGeneration = 0;
    bool configured = false;
    bool sequenceLoaded = false;
    std::atomic<std::uint32_t> urgentControls{0};
    std::atomic<std::uint64_t> rejectedNotes{0};
    std::atomic<std::uint64_t> statsVersion{0};

    std::uint64_t renderedFrames = 0;
    std::uint64_t callbackCount = 0;
    std::uint32_t peakActiveVoices = 0;
    std::uint64_t peakRenderTimeNanoseconds = 0;
    std::uint64_t callbackBudgetOverruns = 0;

    std::atomic<std::uint64_t> publishedRenderedFrames{0};
    std::atomic<std::uint64_t> publishedCallbackCount{0};
    std::atomic<std::uint32_t> publishedActiveVoices{0};
    std::atomic<std::uint32_t> publishedPeakActiveVoices{0};
    std::atomic<std::uint64_t> publishedRejectedNotes{0};
    std::atomic<std::uint64_t> publishedVoiceStealingCount{0};
    std::atomic<std::uint32_t> publishedMidiOverflows{0};
    std::atomic<std::uint32_t> publishedCommandOverflows{0};
    std::atomic<std::uint64_t> publishedPeakRenderTimeNanoseconds{0};
    std::atomic<std::uint64_t> publishedCallbackBudgetOverruns{0};
    std::atomic<std::uint32_t> publishedSampleRate{0};
    std::atomic<std::uint32_t> publishedChannels{0};
    std::atomic<std::uint32_t> publishedBufferFrames{0};
};
