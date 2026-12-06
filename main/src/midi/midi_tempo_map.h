#pragma once

#include "midi_file_reader.h"

#include <cstdint>
#include <vector>

namespace miniaudiodsp
{
    class MidiTempoMap
    {
    public:
        void prepare(
            std::uint16_t format,
            std::uint16_t ticksPerQuarter,
            const std::vector<MidiTempoChange> &tempos,
            std::uint32_t sampleRate);

        std::uint64_t tickToFrame(std::uint64_t tick) const;

    private:
        struct Segment
        {
            std::uint64_t startTick;
            long double startSeconds;
            std::uint32_t microsecondsPerQuarter;
        };

        std::uint16_t ticksPerQuarter = 0;
        std::uint32_t sampleRate = 0;
        std::vector<Segment> segments;
    };
}
