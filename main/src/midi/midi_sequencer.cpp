#include "midi_sequencer.h"

#include "midi_event_dispatch.h"
#include "midi_tempo_map.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace miniaudiodsp
{
    namespace
    {
        struct UnscheduledEvent
        {
            std::uint64_t tick;
            std::uint16_t trackIndex;
            std::size_t trackOrder;
            std::size_t eventOrder;
            ::MidiEvent event;
        };

        bool convertEvent(
            const MidiEvent &source,
            ::MidiEvent &destination)
        {
            if (source.channel > 15)
                throw std::invalid_argument("Invalid MIDI channel");

            switch (source.type)
            {
            case MidiEventType::NoteOn:
                if (source.data1 > 127 || source.data2 > 127)
                    throw std::invalid_argument("Invalid MIDI note data");
                destination = {
                    source.data2 == 0
                        ? ::MidiEventType::NoteOff
                        : ::MidiEventType::NoteOn,
                    source.data1,
                    source.channel,
                    static_cast<float>(source.data2) / 127.0f};
                return true;

            case MidiEventType::NoteOff:
                if (source.data1 > 127 || source.data2 > 127)
                    throw std::invalid_argument("Invalid MIDI note data");
                destination = {
                    ::MidiEventType::NoteOff,
                    source.data1,
                    source.channel,
                    0.0f};
                return true;

            case MidiEventType::ControlChange:
                if (source.data1 > 127 || source.data2 > 127)
                    throw std::invalid_argument("Invalid MIDI controller data");
                if (source.data1 == 120)
                {
                    destination = {
                        ::MidiEventType::AllSoundOff,
                        0,
                        source.channel,
                        0.0f};
                    return true;
                }
                if (source.data1 == 123)
                {
                    destination = {
                        ::MidiEventType::AllNotesOff,
                        0,
                        source.channel,
                        0.0f};
                    return true;
                }
                if (source.data1 == 74)
                {
                    destination = {
                        ::MidiEventType::ControlChange,
                        source.data1,
                        source.channel,
                        static_cast<float>(source.data2) / 127.0f};
                    return true;
                }
                return false;

            default:
                return false;
            }
        }
    }

    void MidiSequencer::prepare(
        const MidiSequence &sequence,
        std::uint32_t sampleRate,
        std::uint32_t bufferFrames)
    {
        if (bufferFrames == 0)
            throw std::invalid_argument("Buffer frame count must be positive");

        MidiTempoMap tempoMap;
        tempoMap.prepare(
            sequence.format,
            sequence.ticksPerQuarter,
            sequence.tempos,
            sampleRate);

        std::vector<UnscheduledEvent> unscheduled;
        std::uint64_t endTick = 0;
        bool containsNoteEvent = false;

        for (std::size_t trackIndex = 0;
             trackIndex < sequence.tracks.size();
             ++trackIndex)
        {
            const auto &track = sequence.tracks[trackIndex];
            endTick = std::max(endTick, track.endTick);

            for (std::size_t eventIndex = 0;
                 eventIndex < track.events.size();
                 ++eventIndex)
            {
                const auto &source = track.events[eventIndex];
                endTick = std::max(endTick, source.tick);

                ::MidiEvent event;
                if (!convertEvent(source, event))
                    continue;

                if (event.type == ::MidiEventType::NoteOn ||
                    event.type == ::MidiEventType::NoteOff)
                {
                    containsNoteEvent = true;
                }

                unscheduled.push_back({
                    source.tick,
                    source.trackIndex,
                    trackIndex,
                    eventIndex,
                    event});
            }
        }

        if (containsNoteEvent)
        {
            unscheduled.push_back({
                endTick,
                std::numeric_limits<std::uint16_t>::max(),
                std::numeric_limits<std::size_t>::max(),
                std::numeric_limits<std::size_t>::max(),
                {
                    ::MidiEventType::AllNotesOff,
                    0,
                    0xFFU,
                    0.0f}});
        }

        std::stable_sort(
            unscheduled.begin(),
            unscheduled.end(),
            [](const UnscheduledEvent &left, const UnscheduledEvent &right)
            {
                if (left.tick != right.tick)
                    return left.tick < right.tick;
                if (left.trackIndex != right.trackIndex)
                    return left.trackIndex < right.trackIndex;
                if (left.trackOrder != right.trackOrder)
                    return left.trackOrder < right.trackOrder;
                return left.eventOrder < right.eventOrder;
            });

        std::vector<ScheduledMidiEvent> preparedEvents;
        preparedEvents.reserve(unscheduled.size());
        for (const auto &event : unscheduled)
        {
            preparedEvents.push_back({
                tempoMap.tickToFrame(event.tick),
                event.event});
        }

        std::size_t windowStart = 0;
        for (std::size_t windowEnd = 0;
             windowEnd < preparedEvents.size();
             ++windowEnd)
        {
            while (preparedEvents[windowEnd].frame -
                       preparedEvents[windowStart].frame >=
                   bufferFrames)
            {
                ++windowStart;
            }

            if (windowEnd - windowStart + 1 > MaxEventsPerCallback)
            {
                throw std::invalid_argument(
                    "MIDI event density exceeds the per-callback budget");
            }
        }

        events = std::move(preparedEvents);
        nextEvent = 0;
        framePosition = 0;
        preparedBufferFrames = bufferFrames;
        rejectedNoteCount.store(0, std::memory_order_relaxed);
        processingError.store(false, std::memory_order_release);
        finished.store(events.empty(), std::memory_order_release);
    }

    void MidiSequencer::reset() noexcept
    {
        nextEvent = 0;
        framePosition = 0;
        rejectedNoteCount.store(0, std::memory_order_relaxed);
        processingError.store(false, std::memory_order_release);
        finished.store(events.empty(), std::memory_order_release);
    }

    void MidiSequencer::failBlock(
        RealtimeSynth &synth,
        float *output,
        std::uint32_t frames,
        std::uint32_t channels) noexcept
    {
        processingError.store(true, std::memory_order_release);
        synth.allSoundOff();

        if (output)
        {
            const std::size_t sampleCount =
                static_cast<std::size_t>(frames) * channels;
            std::fill_n(output, sampleCount, 0.0f);
        }
    }

    void MidiSequencer::render(
        RealtimeSynth &synth,
        float *output,
        std::uint32_t frames,
        std::uint32_t channels) noexcept
    {
        if (processingError.load(std::memory_order_acquire))
        {
            if (output)
                std::fill_n(
                    output,
                    static_cast<std::size_t>(frames) * channels,
                    0.0f);
            return;
        }

        if (!output ||
            channels == 0 ||
            frames > preparedBufferFrames ||
            framePosition >
                std::numeric_limits<std::uint64_t>::max() - frames)
        {
            failBlock(synth, output, frames, channels);
            return;
        }

        const std::uint64_t blockStart = framePosition;
        std::uint32_t rendered = 0;
        std::size_t eventsThisBlock = 0;

        while (rendered < frames)
        {
            const std::uint64_t currentFrame =
                blockStart + rendered;

            while (nextEvent < events.size() &&
                   events[nextEvent].frame <= currentFrame)
            {
                if (eventsThisBlock >= MaxEventsPerCallback)
                {
                    failBlock(synth, output, frames, channels);
                    return;
                }

                const auto &event = events[nextEvent].event;
                if (!dispatchMidiEvent(synth, event) &&
                    event.type == ::MidiEventType::NoteOn)
                {
                    rejectedNoteCount.fetch_add(
                        1,
                        std::memory_order_relaxed);
                }

                ++nextEvent;
                ++eventsThisBlock;
            }

            std::uint32_t blockFrames = frames - rendered;
            if (nextEvent < events.size())
            {
                const std::uint64_t nextFrame =
                    events[nextEvent].frame;
                if (nextFrame > currentFrame)
                {
                    const std::uint64_t untilEvent =
                        nextFrame - currentFrame;
                    if (untilEvent < blockFrames)
                        blockFrames =
                            static_cast<std::uint32_t>(untilEvent);
                }
            }

            if (blockFrames == 0)
                continue;

            synth.renderBlock(
                output + static_cast<std::size_t>(rendered) * channels,
                blockFrames);
            rendered += blockFrames;
        }

        framePosition += frames;
        finished.store(
            nextEvent == events.size() &&
                synth.activeVoiceCount() == 0,
            std::memory_order_release);
    }
}
