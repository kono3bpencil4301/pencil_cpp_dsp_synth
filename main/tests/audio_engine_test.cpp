#include "engine/audio_engine.h"

#include <cmath>
#include <vector>

namespace
{
    bool allSilent(const std::vector<float> &audio)
    {
        for (float sample : audio)
        {
            if (sample != 0.0f)
                return false;
        }
        return true;
    }

    bool allFinite(const std::vector<float> &audio)
    {
        for (float sample : audio)
        {
            if (!std::isfinite(sample))
                return false;
        }
        return true;
    }

    miniaudiodsp::MidiSequence makeSequence()
    {
        miniaudiodsp::MidiSequence sequence;
        sequence.format = 0;
        sequence.ticksPerQuarter = 480;
        sequence.tracks.emplace_back();
        sequence.tracks[0].events = {
            {
                0,
                0,
                miniaudiodsp::MidiEventType::NoteOn,
                0,
                60,
                100},
            {
                960,
                0,
                miniaudiodsp::MidiEventType::NoteOff,
                0,
                60,
                0}};
        sequence.tracks[0].endTick = 960;
        return sequence;
    }

    bool testPlaybackPauseAndUrgentStop()
    {
        AudioEngine engine;
        EngineConfig config;
        config.measureRenderTime = true;
        config.preset.smoothingTime = 0.0f;
        engine.configure(config);
        engine.prepare(48000, 1, 128);

        std::vector<float> audio(128);
        if (!engine.postCommand({EngineCommandType::Play, 0.0f, 0xFFU}))
            return false;
        engine.renderBlock(audio.data(), 128);
        if (engine.state() != EngineState::Playing ||
            !allSilent(audio))
        {
            return false;
        }

        if (!engine.postMidiEvent({
                MidiEventType::NoteOn,
                69,
                0,
                1.0f}))
        {
            return false;
        }
        engine.renderBlock(audio.data(), 128);
        if (!allFinite(audio) || engine.getStats().activeVoices != 1)
            return false;

        if (!engine.postCommand({EngineCommandType::Pause, 0.0f, 0xFFU}))
            return false;
        engine.renderBlock(audio.data(), 128);
        if (engine.state() != EngineState::Paused || !allSilent(audio))
            return false;

        if (!engine.postCommand({EngineCommandType::Resume, 0.0f, 0xFFU}))
            return false;
        engine.renderBlock(audio.data(), 128);
        if (engine.state() != EngineState::Playing || !allFinite(audio))
            return false;

        if (!engine.postCommand({EngineCommandType::Stop, 0.0f, 0xFFU}))
            return false;
        engine.renderBlock(audio.data(), 128);
        return engine.state() == EngineState::Stopped &&
               allSilent(audio) &&
               engine.getStats().renderedFrames == 640 &&
               engine.getStats().callbackCount == 5;
    }

    bool testInvalidBlockSetsError()
    {
        AudioEngine engine;
        engine.configure(EngineConfig{});
        engine.prepare(44100, 2, 64);
        std::vector<float> audio(128);
        engine.renderBlock(audio.data(), 65);
        return engine.state() == EngineState::Error &&
               allSilent(audio);
    }

    bool testGainCommandsAndQueueFullStop()
    {
        AudioEngine engine;
        EngineConfig config;
        config.preset.smoothingTime = 0.0f;
        config.preset.polyphony = 1;
        engine.configure(config);
        engine.prepare(48000, 1, 128);

        if (!engine.postCommand(
                {EngineCommandType::Play, 0.0f, 0xFFU}) ||
            !engine.postCommand(
                {EngineCommandType::SetMasterGain, 0.0f, 0xFFU}) ||
            !engine.postCommand(
                {EngineCommandType::SetFilterCutoff, 1400.0f, 0xFFU}) ||
            engine.postCommand(
                {EngineCommandType::SetFilterCutoff, 0.0f, 0xFFU}))
        {
            return false;
        }

        std::vector<float> audio(128);
        engine.renderBlock(audio.data(), 128);
        if (!engine.postMidiEvent({
                MidiEventType::NoteOn,
                60,
                0,
                1.0f}))
        {
            return false;
        }
        engine.renderBlock(audio.data(), 128);
        if (!allSilent(audio))
            return false;

        if (!engine.postCommand(
                {EngineCommandType::SetMasterGain, 1.0f, 0xFFU}))
        {
            return false;
        }
        engine.renderBlock(audio.data(), 128);
        bool audible = false;
        for (float sample : audio)
            audible = audible || std::abs(sample) > 0.0001f;
        if (!audible || !allFinite(audio))
            return false;

        for (std::size_t i = 0;
             i < AudioEngine::MaxCommandsPerCallback + 200;
             ++i)
        {
            engine.postCommand(
                {EngineCommandType::Pause, 0.0f, 0xFFU});
        }
        if (!engine.postCommand(
                {EngineCommandType::Stop, 0.0f, 0xFFU}))
        {
            return false;
        }
        engine.renderBlock(audio.data(), 128);
        const auto stats = engine.getStats();
        if (engine.state() != EngineState::Stopped ||
            stats.commandQueueOverflows == 0 ||
            !allSilent(audio))
        {
            return false;
        }

        engine.prepare(48000, 1, 128);
        if (engine.state() != EngineState::Ready ||
            !engine.postCommand(
                {EngineCommandType::Play, 0.0f, 0xFFU}))
        {
            return false;
        }
        for (int callback = 0;
             callback < 5 && engine.state() != EngineState::Playing;
             ++callback)
        {
            engine.renderBlock(audio.data(), 128);
        }
        return engine.state() == EngineState::Playing;
    }

    bool testPauseFreezesSequencerAndDsp()
    {
        EngineConfig config;
        config.mode = EngineMode::Sequence;
        config.preset.smoothingTime = 0.0f;
        config.preset.amplitudeEnvelope.attack = 0.0f;
        config.preset.amplitudeEnvelope.decay = 0.0f;
        config.preset.amplitudeEnvelope.sustain = 0.7f;
        config.preset.amplitudeEnvelope.release = 0.01f;

        AudioEngine pausedEngine;
        pausedEngine.configure(config);
        pausedEngine.setSequence(makeSequence());
        pausedEngine.prepare(48000, 1, 64);

        AudioEngine referenceEngine;
        referenceEngine.configure(config);
        referenceEngine.setSequence(makeSequence());
        referenceEngine.prepare(48000, 1, 64);

        std::vector<float> pausedFirst(64);
        std::vector<float> silence(64);
        std::vector<float> resumed(64);
        std::vector<float> referenceFirst(64);
        std::vector<float> referenceSecond(64);

        if (!pausedEngine.postCommand(
                {EngineCommandType::Play, 0.0f, 0xFFU}) ||
            !referenceEngine.postCommand(
                {EngineCommandType::Play, 0.0f, 0xFFU}))
        {
            return false;
        }
        pausedEngine.renderBlock(pausedFirst.data(), 64);
        referenceEngine.renderBlock(referenceFirst.data(), 64);
        if (!pausedEngine.postCommand(
                {EngineCommandType::Pause, 0.0f, 0xFFU}))
        {
            return false;
        }
        pausedEngine.renderBlock(silence.data(), 64);
        if (pausedEngine.state() != EngineState::Paused ||
            !allSilent(silence) ||
            pausedEngine.getStats().activeVoices != 1)
        {
            return false;
        }
        if (!pausedEngine.postCommand(
                {EngineCommandType::Resume, 0.0f, 0xFFU}))
        {
            return false;
        }
        pausedEngine.renderBlock(resumed.data(), 64);
        referenceEngine.renderBlock(referenceSecond.data(), 64);

        if (!allFinite(resumed))
            return false;
        for (std::size_t i = 0; i < resumed.size(); ++i)
        {
            if (std::abs(resumed[i] - referenceSecond[i]) > 0.000001f)
                return false;
        }
        return pausedEngine.state() == EngineState::Playing;
    }

    bool testHighPolyphonyStressAndMidiPanic()
    {
        AudioEngine engine;
        EngineConfig config;
        config.preset.polyphony = 64;
        config.preset.smoothingTime = 0.0f;
        config.voiceAllocationPolicy =
            VoiceAllocationPolicy::StealOldest;
        engine.configure(config);
        engine.prepare(48000, 1, 128);

        std::vector<float> audio(128);
        if (!engine.postCommand(
                {EngineCommandType::Play, 0.0f, 0xFFU}))
        {
            return false;
        }
        engine.renderBlock(audio.data(), 128);

        for (std::uint8_t note = 24; note < 89; ++note)
        {
            if (!engine.postMidiEvent({
                    MidiEventType::NoteOn,
                    note,
                    0,
                    0.8f}))
            {
                return false;
            }
        }
        engine.renderBlock(audio.data(), 128);
        auto stats = engine.getStats();
        if (stats.activeVoices != 64 ||
            stats.peakActiveVoices != 64 ||
            stats.voiceStealingCount == 0)
        {
            return false;
        }

        for (int block = 0; block < 128; ++block)
        {
            engine.renderBlock(audio.data(), 128);
            if (!allFinite(audio))
                return false;
        }

        if (!engine.postMidiEvent({
                MidiEventType::AllSoundOff,
                0,
                0xFFU,
                0.0f}))
        {
            return false;
        }
        engine.renderBlock(audio.data(), 128);
        stats = engine.getStats();
        return stats.activeVoices == 0 &&
               allSilent(audio) &&
               stats.renderedFrames == 131 * 128;
    }
}

int main()
{
    return testPlaybackPauseAndUrgentStop() &&
                   testInvalidBlockSetsError() &&
                   testGainCommandsAndQueueFullStop() &&
                   testPauseFreezesSequencerAndDsp() &&
                   testHighPolyphonyStressAndMidiPanic()
               ? 0
               : 1;
}
