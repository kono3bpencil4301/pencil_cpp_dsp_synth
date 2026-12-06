#include "midi/midi_sequencer.h"
#include "synth/realtime_synth.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace
{
    miniaudiodsp::MidiSequence makeSequence(
        bool includeNoteOff = true)
    {
        miniaudiodsp::MidiSequence sequence;
        sequence.format = 0;
        sequence.ticksPerQuarter = 480;
        sequence.tracks.emplace_back();
        auto &track = sequence.tracks.back();
        track.events.push_back({
            2,
            0,
            miniaudiodsp::MidiEventType::NoteOn,
            0,
            60,
            96});
        if (includeNoteOff)
        {
            track.events.push_back({
                4,
                0,
                miniaudiodsp::MidiEventType::NoteOff,
                0,
                60,
                0});
        }
        track.endTick = 4;
        return sequence;
    }

    bool sameAudio(
        const std::vector<float> &left,
        const std::vector<float> &right)
    {
        if (left.size() != right.size())
            return false;

        for (std::size_t index = 0; index < left.size(); ++index)
        {
            if (std::abs(left[index] - right[index]) > 0.000001f)
                return false;
        }
        return true;
    }

    bool testSampleAccurateScheduling()
    {
        constexpr std::uint32_t sampleRate = 48000;
        constexpr std::uint32_t totalFrames = 256;

        const auto sequence = makeSequence();
        miniaudiodsp::MidiSequencer sequencer;
        sequencer.prepare(sequence, sampleRate, totalFrames);

        const auto &events = sequencer.scheduledEvents();
        if (events.size() != 3 ||
            events[0].frame != 100 ||
            events[1].frame != 200 ||
            events[2].frame != 200)
        {
            return false;
        }

        RealtimeSynth scheduledSynth(4);
        scheduledSynth.prepare(sampleRate, 1);
        std::vector<float> scheduled(totalFrames);
        sequencer.render(
            scheduledSynth,
            scheduled.data(),
            totalFrames,
            1);

        RealtimeSynth referenceSynth(4);
        referenceSynth.prepare(sampleRate, 1);
        std::vector<float> reference(totalFrames);
        referenceSynth.renderBlock(reference.data(), 100);
        if (!referenceSynth.noteOn(60, 96.0f / 127.0f))
            return false;
        referenceSynth.renderBlock(reference.data() + 100, 100);
        referenceSynth.noteOff(60);
        referenceSynth.renderBlock(reference.data() + 200, 56);

        return sameAudio(scheduled, reference);
    }

    bool testBlockContinuity()
    {
        constexpr std::uint32_t sampleRate = 48000;
        constexpr std::uint32_t totalFrames = 512;

        const auto sequence = makeSequence();
        miniaudiodsp::MidiSequencer wholeSequencer;
        miniaudiodsp::MidiSequencer splitSequencer;
        wholeSequencer.prepare(sequence, sampleRate, totalFrames);
        splitSequencer.prepare(sequence, sampleRate, totalFrames);

        RealtimeSynth wholeSynth(4);
        RealtimeSynth splitSynth(4);
        wholeSynth.prepare(sampleRate, 1);
        splitSynth.prepare(sampleRate, 1);

        std::vector<float> whole(totalFrames);
        std::vector<float> split(totalFrames);
        wholeSequencer.render(
            wholeSynth,
            whole.data(),
            totalFrames,
            1);

        constexpr std::uint32_t first = 73;
        constexpr std::uint32_t second = 128;
        splitSequencer.render(splitSynth, split.data(), first, 1);
        splitSequencer.render(
            splitSynth,
            split.data() + first,
            second,
            1);
        splitSequencer.render(
            splitSynth,
            split.data() + first + second,
            totalFrames - first - second,
            1);

        return sameAudio(whole, split);
    }

    bool testTempoChangeAndReleaseTail()
    {
        miniaudiodsp::MidiSequence sequence;
        sequence.format = 1;
        sequence.ticksPerQuarter = 480;
        sequence.tempos = {{240, 0, 1000000}};
        sequence.tracks.emplace_back();
        sequence.tracks[0].events.push_back({
            0,
            0,
            miniaudiodsp::MidiEventType::NoteOn,
            0,
            69,
            100});
        sequence.tracks[0].endTick = 480;

        miniaudiodsp::MidiSequencer sequencer;
        sequencer.prepare(sequence, 48000, 512);
        const auto &events = sequencer.scheduledEvents();
        if (events.size() != 2 || events[1].frame != 36000)
            return false;

        RealtimeSynth synth(2);
        synth.prepare(48000, 1);
        std::vector<float> block(512);
        for (int blockIndex = 0;
             blockIndex < 220 && !sequencer.isFinished();
             ++blockIndex)
        {
            sequencer.render(synth, block.data(), 512, 1);
            for (float sample : block)
            {
                if (!std::isfinite(sample))
                    return false;
            }
        }
        return sequencer.isFinished() &&
               !sequencer.hasProcessingError();
    }

    bool testEventBudget()
    {
        miniaudiodsp::MidiSequence sequence;
        sequence.format = 0;
        sequence.ticksPerQuarter = 480;
        sequence.tracks.emplace_back();
        for (std::size_t index = 0;
             index <= miniaudiodsp::MidiSequencer::MaxEventsPerCallback;
             ++index)
        {
            sequence.tracks[0].events.push_back({
                0,
                0,
                miniaudiodsp::MidiEventType::NoteOn,
                0,
                60,
                100});
        }

        try
        {
            miniaudiodsp::MidiSequencer sequencer;
            sequencer.prepare(sequence, 48000, 512);
        }
        catch (const std::invalid_argument &)
        {
            return true;
        }
        return false;
    }

    bool testSameTickOrderingAndVoiceRejection()
    {
        miniaudiodsp::MidiSequence sequence;
        sequence.format = 1;
        sequence.ticksPerQuarter = 480;
        sequence.tracks.resize(2);
        sequence.tracks[0].events = {
            {
                0,
                0,
                miniaudiodsp::MidiEventType::NoteOn,
                0,
                60,
                100},
            {
                0,
                0,
                miniaudiodsp::MidiEventType::NoteOff,
                0,
                60,
                0}};
        sequence.tracks[1].events = {
            {
                0,
                1,
                miniaudiodsp::MidiEventType::NoteOn,
                0,
                64,
                100}};

        miniaudiodsp::MidiSequencer sequencer;
        sequencer.prepare(sequence, 48000, 512);

        const auto &events = sequencer.scheduledEvents();
        if (events.size() != 4 ||
            events[0].event.type != MidiEventType::NoteOn ||
            events[0].event.note != 60 ||
            events[1].event.type != MidiEventType::NoteOff ||
            events[1].event.note != 60 ||
            events[2].event.type != MidiEventType::NoteOn ||
            events[2].event.note != 64)
        {
            return false;
        }

        RealtimeSynth synth(1);
        synth.prepare(48000, 1);
        float output = 0.0f;
        sequencer.render(synth, &output, 1, 1);
        return sequencer.rejectedNotes() == 1;
    }
}

int main()
{
    assert(testSampleAccurateScheduling());
    assert(testBlockContinuity());
    assert(testTempoChangeAndReleaseTail());
    assert(testEventBudget());
    assert(testSameTickOrderingAndVoiceRejection());
}
