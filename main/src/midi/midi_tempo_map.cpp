#include "midi_tempo_map.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace miniaudiodsp
{
    void MidiTempoMap::prepare(
        std::uint16_t format,
        std::uint16_t ppq,
        const std::vector<MidiTempoChange> &inputTempos,
        std::uint32_t inputSampleRate)
    {
        if (format > 1)
            throw std::invalid_argument("Only MIDI formats 0 and 1 are supported");
        if (ppq == 0)
            throw std::invalid_argument("MIDI ticks per quarter must be positive");
        if (inputSampleRate == 0)
            throw std::invalid_argument("Sample rate must be positive");

        auto tempos = inputTempos;
        for (const auto &tempo : tempos)
        {
            if (tempo.microsecondsPerQuarter == 0)
                throw std::invalid_argument("MIDI tempo must be positive");
        }

        std::stable_sort(
            tempos.begin(),
            tempos.end(),
            [](const MidiTempoChange &left, const MidiTempoChange &right)
            {
                if (left.tick != right.tick)
                    return left.tick < right.tick;
                return left.trackIndex < right.trackIndex;
            });

        ticksPerQuarter = ppq;
        sampleRate = inputSampleRate;
        segments.clear();
        segments.reserve(tempos.size() + 1);

        std::uint64_t currentTick = 0;
        std::uint32_t currentTempo = 500000;
        long double elapsedSeconds = 0.0L;

        std::size_t index = 0;
        while (index < tempos.size())
        {
            const std::uint64_t changeTick = tempos[index].tick;
            if (changeTick > currentTick)
            {
                segments.push_back(
                    {currentTick, elapsedSeconds, currentTempo});

                const long double tickCount =
                    static_cast<long double>(changeTick - currentTick);
                elapsedSeconds +=
                    tickCount * static_cast<long double>(currentTempo) /
                    (static_cast<long double>(ppq) * 1000000.0L);

                if (!std::isfinite(elapsedSeconds))
                    throw std::overflow_error("MIDI tempo timeline overflow");

                currentTick = changeTick;
            }

            while (index < tempos.size() &&
                   tempos[index].tick == changeTick)
            {
                currentTempo = tempos[index].microsecondsPerQuarter;
                ++index;
            }
        }

        segments.push_back(
            {currentTick, elapsedSeconds, currentTempo});
    }

    std::uint64_t MidiTempoMap::tickToFrame(std::uint64_t tick) const
    {
        if (segments.empty() || ticksPerQuarter == 0 || sampleRate == 0)
            throw std::logic_error("MIDI tempo map has not been prepared");

        const auto next = std::upper_bound(
            segments.begin(),
            segments.end(),
            tick,
            [](std::uint64_t targetTick, const Segment &segment)
            {
                return targetTick < segment.startTick;
            });
        const auto &segment = *(next - 1);

        const long double elapsedSeconds =
            segment.startSeconds +
            static_cast<long double>(tick - segment.startTick) *
                static_cast<long double>(segment.microsecondsPerQuarter) /
                (static_cast<long double>(ticksPerQuarter) * 1000000.0L);
        const long double framePosition =
            elapsedSeconds * static_cast<long double>(sampleRate);
        const long double maxFrame =
            static_cast<long double>(
                std::numeric_limits<std::uint64_t>::max());

        if (!std::isfinite(framePosition) ||
            framePosition < 0.0L ||
            framePosition > maxFrame - 0.5L)
        {
            throw std::overflow_error("MIDI event frame position overflow");
        }

        return static_cast<std::uint64_t>(
            std::floor(framePosition + 0.5L));
    }
}
