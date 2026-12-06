#include "midi/midi_tempo_map.h"

#include <cassert>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

namespace
{
    bool throwsInvalidArgument(
        std::uint16_t format,
        std::uint16_t ppq,
        const std::vector<miniaudiodsp::MidiTempoChange> &tempos,
        std::uint32_t sampleRate)
    {
        try
        {
            miniaudiodsp::MidiTempoMap map;
            map.prepare(format, ppq, tempos, sampleRate);
        }
        catch (const std::invalid_argument &)
        {
            return true;
        }
        return false;
    }
}

int main()
{
    miniaudiodsp::MidiTempoMap map;
    map.prepare(
        1,
        480,
        {{480, 0, 1000000}},
        48000);

    assert(map.tickToFrame(0) == 0);
    assert(map.tickToFrame(480) == 24000);
    assert(map.tickToFrame(960) == 72000);

    miniaudiodsp::MidiTempoMap sameTickMap;
    sameTickMap.prepare(
        0,
        480,
        {
            {0, 1, 1000000},
            {0, 0, 250000},
            {0, 1, 750000}},
        48000);
    assert(sameTickMap.tickToFrame(480) == 36000);

    miniaudiodsp::MidiTempoMap roundingMap;
    roundingMap.prepare(0, 7, {}, 48001);
    assert(roundingMap.tickToFrame(1) == 3429);

    assert(throwsInvalidArgument(2, 480, {}, 48000));
    assert(throwsInvalidArgument(0, 0, {}, 48000));
    assert(throwsInvalidArgument(0, 480, {}, 0));
    assert(throwsInvalidArgument(0, 480, {{0, 0, 0}}, 48000));

    miniaudiodsp::MidiTempoMap overflowMap;
    overflowMap.prepare(0, 1, {}, 4294967295U);
    bool overflowRejected = false;
    try
    {
        overflowMap.tickToFrame(
            std::numeric_limits<std::uint64_t>::max());
    }
    catch (const std::overflow_error &)
    {
        overflowRejected = true;
    }
    assert(overflowRejected);
}
