#include "audio_engine.h"

#include "midi/midi_event_dispatch.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>

void AudioEngine::configure(const EngineConfig &newConfig)
{
    const EngineState currentState = transport.state();
    if (currentState == EngineState::Playing ||
        currentState == EngineState::Paused ||
        currentState == EngineState::Ready)
    {
        throw std::logic_error(
            "AudioEngine configuration can only change while stopped");
    }

    newConfig.preset.validate();
    if (newConfig.polyphonyOverride > 64 ||
        newConfig.filterControllerChannel >= 16)
    {
        throw std::invalid_argument("Invalid AudioEngine configuration");
    }
    switch (newConfig.voiceAllocationPolicy)
    {
    case VoiceAllocationPolicy::RejectNew:
    case VoiceAllocationPolicy::StealOldest:
    case VoiceAllocationPolicy::PreferReleased:
        break;
    default:
        throw std::invalid_argument("Invalid voice allocation policy");
    }

    config = newConfig;
    configured = true;
}

void AudioEngine::setSequence(miniaudiodsp::MidiSequence newSequence)
{
    const EngineState currentState = transport.state();
    if (currentState == EngineState::Playing ||
        currentState == EngineState::Paused ||
        currentState == EngineState::Ready)
    {
        throw std::logic_error(
            "A MIDI sequence can only be loaded while stopped");
    }
    sequence = std::move(newSequence);
    sequenceLoaded = true;
    config.mode = EngineMode::Sequence;
}

void AudioEngine::prepare(
    std::uint32_t sampleRate,
    std::uint32_t channels,
    std::uint32_t bufferFrames)
{
    if (!configured)
    {
        config.preset.validate();
        configured = true;
    }

    const EngineState currentState = transport.state();
    if (currentState == EngineState::Playing ||
        currentState == EngineState::Paused)
    {
        throw std::logic_error(
            "AudioEngine cannot be prepared while active");
    }
    if (sampleRate == 0 || channels == 0 || bufferFrames == 0)
        throw std::invalid_argument("Invalid device audio format");
    if (config.mode == EngineMode::Sequence && !sequenceLoaded)
        throw std::logic_error(
            "Sequence mode requires a loaded MIDI sequence");

    try
    {
        config.preset.validateForSampleRate(sampleRate);
        synth.prepare(
            sampleRate,
            channels,
            config.preset,
            config.voiceAllocationPolicy,
            config.polyphonyOverride);
        synth.setFilterControllerChannel(
            config.filterControllerChannel);

        if (config.mode == EngineMode::Sequence)
            sequencer.prepare(sequence, sampleRate, bufferFrames);
        else
            sequencer.reset();

        this->sampleRate = sampleRate;
        this->channels = channels;
        this->bufferFrames = bufferFrames;
        midiEvents.invalidatePending(midiConsumerGeneration);
        commandConsumerGeneration = commands.currentGeneration();
        renderedFrames = 0;
        callbackCount = 0;
        peakActiveVoices = 0;
        peakRenderTimeNanoseconds = 0;
        callbackBudgetOverruns = 0;
        rejectedNotes.store(0, std::memory_order_relaxed);

        statsVersion.fetch_add(1, std::memory_order_acq_rel);
        publishedRenderedFrames.store(0, std::memory_order_relaxed);
        publishedCallbackCount.store(0, std::memory_order_relaxed);
        publishedActiveVoices.store(0, std::memory_order_relaxed);
        publishedPeakActiveVoices.store(0, std::memory_order_relaxed);
        publishedRejectedNotes.store(0, std::memory_order_relaxed);
        publishedVoiceStealingCount.store(0, std::memory_order_relaxed);
        publishedMidiOverflows.store(
            midiEvents.getOverflowCount(),
            std::memory_order_relaxed);
        publishedCommandOverflows.store(
            commands.getOverflowCount(),
            std::memory_order_relaxed);
        publishedPeakRenderTimeNanoseconds.store(
            0,
            std::memory_order_relaxed);
        publishedCallbackBudgetOverruns.store(
            0,
            std::memory_order_relaxed);
        publishedSampleRate.store(sampleRate, std::memory_order_relaxed);
        publishedChannels.store(channels, std::memory_order_relaxed);
        publishedBufferFrames.store(
            bufferFrames,
            std::memory_order_relaxed);
        statsVersion.fetch_add(1, std::memory_order_release);

        if (!transport.markReady())
            throw std::logic_error(
                "AudioEngine transport cannot enter Ready state");
    }
    catch (...)
    {
        transport.fail();
        throw;
    }
}

bool AudioEngine::postCommand(const EngineCommand &command) noexcept
{
    switch (command.type)
    {
    case EngineCommandType::SetMasterGain:
        if (!std::isfinite(command.value) ||
            command.value < 0.0f ||
            command.value > 4.0f)
        {
            return false;
        }
        break;

    case EngineCommandType::SetFilterCutoff:
        if (!std::isfinite(command.value) ||
            sampleRate == 0 ||
            command.value < 20.0f ||
            command.value >= static_cast<float>(sampleRate) * 0.49f)
        {
            return false;
        }
        break;

    case EngineCommandType::AllNotesOff:
    case EngineCommandType::Pause:
    case EngineCommandType::Resume:
    case EngineCommandType::Play:
        if (command.channel != 0xFFU && command.channel >= 16)
            return false;
        break;

    case EngineCommandType::AllSoundOff:
        if (command.channel != 0xFFU && command.channel >= 16)
            return false;
        if (command.channel == 0xFFU)
        {
            urgentControls.fetch_or(
                kUrgentPanic,
                std::memory_order_release);
            return true;
        }
        break;

    case EngineCommandType::Stop:
        commands.invalidatePendingFromProducer();
        urgentControls.fetch_or(
            kUrgentStop,
            std::memory_order_release);
        return true;

    default:
        return false;
    }

    return commands.tryPush(command);
}

bool AudioEngine::postMidiEvent(const MidiEvent &event) noexcept
{
    if (event.channel >= 16 &&
        !(event.type == MidiEventType::AllNotesOff &&
          event.channel == 0xFFU) &&
        !(event.type == MidiEventType::AllSoundOff &&
          event.channel == 0xFFU))
    {
        return false;
    }

    switch (event.type)
    {
    case MidiEventType::NoteOn:
    case MidiEventType::NoteOff:
        if (event.note >= 128 ||
            !std::isfinite(event.velocity) ||
            event.velocity < 0.0f ||
            event.velocity > 1.0f)
        {
            return false;
        }
        break;
    case MidiEventType::ControlChange:
        if (event.note >= 128 ||
            !std::isfinite(event.velocity) ||
            event.velocity < 0.0f ||
            event.velocity > 1.0f)
        {
            return false;
        }
        break;
    case MidiEventType::AllNotesOff:
    case MidiEventType::AllSoundOff:
        break;
    default:
        return false;
    }
    return midiEvents.tryPush(event);
}

void AudioEngine::renderBlock(
    float *output,
    std::uint32_t frames) noexcept
{
    if (!output)
        return;

    using Clock = std::chrono::steady_clock;
    const bool measureTime = config.measureRenderTime;
    const auto start = measureTime ? Clock::now() : Clock::time_point{};

    processUrgentControls();
    processCommands();

    if (frames > bufferFrames ||
        channels == 0 ||
        sampleRate == 0)
    {
        synth.allSoundOff();
        transport.fail();
        renderSilent(output, frames);
    }
    else if (transport.state() != EngineState::Playing)
    {
        renderSilent(output, frames);
    }
    else if (config.mode == EngineMode::Sequence)
    {
        sequencer.render(synth, output, frames, channels);
        if (sequencer.hasProcessingError())
        {
            synth.allSoundOff();
            transport.fail();
            renderSilent(output, frames);
        }
        else if (sequencer.isFinished())
        {
            transport.finish();
        }
    }
    else
    {
        processMidiEvents();
        synth.renderBlock(output, frames);
    }

    if (measureTime && sampleRate != 0)
    {
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                Clock::now() - start)
                .count();
        const auto elapsedNs =
            elapsed > 0 ? static_cast<std::uint64_t>(elapsed) : 0;
        peakRenderTimeNanoseconds =
            std::max(peakRenderTimeNanoseconds, elapsedNs);
        const double budgetNs =
            1.0e9 * static_cast<double>(frames) / sampleRate;
        if (static_cast<double>(elapsedNs) > budgetNs)
            ++callbackBudgetOverruns;
    }
    publishStats(frames);
}

EngineStats AudioEngine::getStats() const noexcept
{
    EngineStats snapshot;
    std::uint64_t versionBefore = 0;
    std::uint64_t versionAfter = 0;
    do
    {
        versionBefore = statsVersion.load(std::memory_order_acquire);
        if ((versionBefore & 1U) != 0)
            continue;

        snapshot = {
            publishedRenderedFrames.load(std::memory_order_relaxed),
            publishedCallbackCount.load(std::memory_order_relaxed),
            publishedActiveVoices.load(std::memory_order_relaxed),
            publishedPeakActiveVoices.load(std::memory_order_relaxed),
            publishedRejectedNotes.load(std::memory_order_relaxed),
            publishedVoiceStealingCount.load(std::memory_order_relaxed),
            publishedMidiOverflows.load(std::memory_order_relaxed),
            publishedCommandOverflows.load(std::memory_order_relaxed),
            publishedPeakRenderTimeNanoseconds.load(
                std::memory_order_relaxed),
            publishedCallbackBudgetOverruns.load(
                std::memory_order_relaxed),
            publishedSampleRate.load(std::memory_order_relaxed),
            publishedChannels.load(std::memory_order_relaxed),
            publishedBufferFrames.load(std::memory_order_relaxed)};
        versionAfter = statsVersion.load(std::memory_order_acquire);
    } while (versionBefore != versionAfter ||
             (versionAfter & 1U) != 0);
    return snapshot;
}

void AudioEngine::processUrgentControls() noexcept
{
    const std::uint32_t urgent =
        urgentControls.exchange(0, std::memory_order_acq_rel);
    if ((urgent & kUrgentStop) != 0)
        stopOnAudioThread();

    if ((urgent & kUrgentPanic) != 0)
    {
        synth.allSoundOff();
        synth.resetNoteTracking();
        midiEvents.invalidatePending(midiConsumerGeneration);
    }
}

void AudioEngine::processCommands() noexcept
{
    const auto currentGeneration = commands.currentGeneration();
    if (currentGeneration != commandConsumerGeneration)
        commandConsumerGeneration = currentGeneration;

    QueuedEngineCommand queued;
    for (std::size_t count = 0;
         count < MaxCommandsPerCallback;
         ++count)
    {
        if (commands.currentGeneration() != commandConsumerGeneration ||
            !commands.tryPop(queued))
        {
            break;
        }
        if (commands.isCurrent(queued, commandConsumerGeneration))
            processCommand(queued.command);
    }
}

void AudioEngine::processCommand(
    const EngineCommand &command) noexcept
{
    switch (command.type)
    {
    case EngineCommandType::SetMasterGain:
        synth.setMasterGainTarget(command.value);
        break;

    case EngineCommandType::SetFilterCutoff:
        synth.setFilterCutoffTarget(command.value);
        break;

    case EngineCommandType::AllNotesOff:
        if (command.channel == 0xFFU)
            synth.allNotesOff();
        else
            synth.allNotesOff(command.channel);
        break;

    case EngineCommandType::AllSoundOff:
        if (command.channel == 0xFFU)
        {
            synth.allSoundOff();
            synth.resetNoteTracking();
        }
        else
            synth.allSoundOff(command.channel);
        break;

    case EngineCommandType::Pause:
        transport.pause();
        break;

    case EngineCommandType::Resume:
        transport.resume();
        break;

    case EngineCommandType::Stop:
        stopOnAudioThread();
        break;

    case EngineCommandType::Play:
        beginPlayback();
        break;
    }
}

void AudioEngine::processMidiEvents() noexcept
{
    if (midiEvents.synchronizeAfterOverflow(midiConsumerGeneration))
    {
        synth.allSoundOff();
        synth.resetNoteTracking();
    }

    QueuedMidiEvent queued;
    for (std::size_t count = 0;
         count < MaxMidiEventsPerCallback &&
         midiEvents.tryPop(queued);
         ++count)
    {
        if (!midiEvents.isCurrent(queued, midiConsumerGeneration))
            continue;
        if (!dispatchMidiEvent(synth, queued.event) &&
            queued.event.type == MidiEventType::NoteOn)
        {
            rejectedNotes.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

void AudioEngine::stopOnAudioThread() noexcept
{
    transport.stop();
    synth.allSoundOff();
    synth.resetNoteTracking();
    sequencer.reset();
    midiEvents.invalidatePending(midiConsumerGeneration);
    commandConsumerGeneration = commands.currentGeneration();
}

void AudioEngine::beginPlayback() noexcept
{
    const EngineState previousState = transport.state();
    if (previousState == EngineState::Stopped ||
        previousState == EngineState::Finished)
    {
        synth.allSoundOff();
        synth.resetNoteTracking();
        if (config.mode == EngineMode::Sequence)
            sequencer.reset();
        midiEvents.invalidatePending(midiConsumerGeneration);
    }
    transport.play();
}

void AudioEngine::publishStats(std::uint32_t frames) noexcept
{
    statsVersion.fetch_add(1, std::memory_order_acq_rel);
    renderedFrames += frames;
    ++callbackCount;
    const auto activeVoices =
        static_cast<std::uint32_t>(synth.activeVoiceCount());
    peakActiveVoices = std::max(peakActiveVoices, activeVoices);

    const std::uint64_t sequenceRejected =
        config.mode == EngineMode::Sequence
            ? sequencer.rejectedNotes()
            : 0;
    publishedRenderedFrames.store(
        renderedFrames,
        std::memory_order_release);
    publishedCallbackCount.store(
        callbackCount,
        std::memory_order_release);
    publishedActiveVoices.store(
        activeVoices,
        std::memory_order_release);
    publishedPeakActiveVoices.store(
        peakActiveVoices,
        std::memory_order_release);
    publishedRejectedNotes.store(
        rejectedNotes.load(std::memory_order_relaxed) +
            sequenceRejected,
        std::memory_order_release);
    publishedVoiceStealingCount.store(
        synth.voiceStealingCount(),
        std::memory_order_release);
    publishedMidiOverflows.store(
        midiEvents.getOverflowCount(),
        std::memory_order_release);
    publishedCommandOverflows.store(
        commands.getOverflowCount(),
        std::memory_order_release);
    publishedPeakRenderTimeNanoseconds.store(
        peakRenderTimeNanoseconds,
        std::memory_order_release);
    publishedCallbackBudgetOverruns.store(
        callbackBudgetOverruns,
        std::memory_order_relaxed);
    statsVersion.fetch_add(1, std::memory_order_release);
}

void AudioEngine::renderSilent(
    float *output,
    std::uint32_t frames) const noexcept
{
    std::fill_n(
        output,
        static_cast<std::size_t>(frames) * channels,
        0.0f);
}
