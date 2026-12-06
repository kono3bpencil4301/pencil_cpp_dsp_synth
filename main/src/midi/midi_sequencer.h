#pragma once

#include "midi_event.h"
#include "midi_file_reader.h"
#include "synth/realtime_synth.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace miniaudiodsp
{
    struct ScheduledMidiEvent
    {
        std::uint64_t frame = 0;
        ::MidiEvent event;
    };

    class MidiSequencer
    {
    public:
        static constexpr std::size_t MaxEventsPerCallback = 1024;

        void prepare(
            const MidiSequence &sequence,
            std::uint32_t sampleRate,
            std::uint32_t bufferFrames);
        void reset() noexcept;

        void render(
            RealtimeSynth &synth,
            float *output,
            std::uint32_t frames,
            std::uint32_t channels) noexcept;

        bool isFinished() const noexcept
        {
            return finished.load(std::memory_order_acquire);
        }

        bool hasProcessingError() const noexcept
        {
            return processingError.load(std::memory_order_acquire);
        }

        std::uint32_t rejectedNotes() const noexcept
        {
            return rejectedNoteCount.load(std::memory_order_relaxed);
        }

        std::uint64_t currentFrame() const noexcept
        {
            return framePosition;
        }

        const std::vector<ScheduledMidiEvent> &scheduledEvents() const noexcept
        {
            return events;
        }

    private:
        void failBlock(
            RealtimeSynth &synth,
            float *output,
            std::uint32_t frames,
            std::uint32_t channels) noexcept;

        std::vector<ScheduledMidiEvent> events;
        std::size_t nextEvent = 0;
        std::uint64_t framePosition = 0;
        std::uint32_t preparedBufferFrames = 0;
        std::atomic<std::uint32_t> rejectedNoteCount{0};
        std::atomic<bool> processingError{false};
        std::atomic<bool> finished{true};
    };
}
