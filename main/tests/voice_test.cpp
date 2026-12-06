#include "synth/voice.h"
#include "synth/voice_manager.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <limits>

namespace
{
    bool testDefaultEnvelopeIsAudible()
    {
        Voice voice;
        voice.noteOn(69, 1.0f);

        for (int i = 0; i < 128; ++i)
        {
            if (std::abs(voice.process()) > 0.01)
                return true;
        }

        std::cerr << "Default envelope produced no audible samples\n";
        return false;
    }

    bool testVoiceManagerConfigurationAndOutputProtection()
    {
        constexpr double sampleRate = 48000.0;
        voice_manager manager(1, static_cast<float>(sampleRate));
        manager.setWavetable(OscillatorType::Square);
        manager.setADSRAll(0.0f, 0.0f, 1.0f, 0.01f);
        manager.setVoiceFilter(
            false,
            2.0f,
            2000.0f,
            0.70710678f,
            IIRDesigner::BiquadType::Lowpass,
            CurveType::Linear,
            0.0f,
            0.0f,
            1.0f,
            0.01f);
        manager.setMasterGain(2.0f);

        constexpr int note = 120;
        const double frequency =
            440.0 * std::pow(2.0, (note - 69) / 12.0);
        const auto expectedTable =
            AdditiveWavetableFactory::createSquareTable(
                frequency,
                sampleRate);

        if (manager.noteOn(
                note,
                std::numeric_limits<float>::quiet_NaN(),
                0))
        {
            std::cerr << "Voice manager accepted a non-finite velocity\n";
            return false;
        }

        if (!manager.noteOn(note, 1.0f, 0))
        {
            std::cerr << "Voice manager rejected a valid note\n";
            return false;
        }

        bool clipped = false;
        double wavetablePosition = 0.0;
        const float wavetableStep =
            static_cast<float>(expectedTable.size()) *
            static_cast<float>(frequency) /
            static_cast<float>(sampleRate);
        for (int i = 0; i < 128; ++i)
        {
            const double sample = manager.process();
            if (std::abs(sample) > 1.0)
            {
                std::cerr << "Master output exceeded the clipping limit\n";
                return false;
            }

            const std::size_t index0 =
                static_cast<std::size_t>(wavetablePosition);
            const std::size_t index1 =
                (index0 + 1) % expectedTable.size();
            const double fraction =
                wavetablePosition - static_cast<double>(index0);
            const float interpolated = static_cast<float>(
                expectedTable[index0] +
                fraction * (expectedTable[index1] - expectedTable[index0]));
            const float expected = std::clamp(
                interpolated * 2.0f,
                -1.0f,
                1.0f);
            if (std::abs(sample - expected) > 0.0001)
            {
                std::cerr << "Voice manager did not use the note-specific wavetable\n";
                return false;
            }

            clipped = clipped || std::abs(sample) == 1.0;
            wavetablePosition += wavetableStep;
            if (wavetablePosition >=
                static_cast<double>(expectedTable.size()))
            {
                wavetablePosition -=
                    static_cast<double>(expectedTable.size());
            }
        }

        if (!clipped)
        {
            std::cerr << "Master gain did not exercise the clipping guard\n";
            return false;
        }

        return true;
    }
}

int main()
{
    return testDefaultEnvelopeIsAudible() &&
                   testVoiceManagerConfigurationAndOutputProtection()
               ? 0
               : 1;
}
