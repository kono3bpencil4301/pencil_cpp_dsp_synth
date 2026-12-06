#include "synth/voice.h"
#include "synth/voice_manager.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>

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
        voice_manager manager(1);
        manager.setSampleRate(44100.0f);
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
        constexpr double sampleRate = 44100.0;
        const double frequency =
            440.0 * std::pow(2.0, (note - 69) / 12.0);
        const auto expectedTable =
            AdditiveWavetableFactory::createSquareTable(
                frequency,
                sampleRate);

        if (!manager.noteOn(note, 1.0f, 0))
        {
            std::cerr << "Voice manager rejected a valid note\n";
            return false;
        }

        bool clipped = false;
        float wavetablePosition = 0.0f;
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

            const float expected = std::clamp(
                expectedTable[static_cast<std::size_t>(wavetablePosition)] * 2.0f,
                -1.0f,
                1.0f);
            if (std::abs(sample - expected) > 0.0001)
            {
                std::cerr << "Voice manager did not use the note-specific wavetable\n";
                return false;
            }

            clipped = clipped || std::abs(sample) == 1.0;
            wavetablePosition += wavetableStep;
            if (wavetablePosition >= expectedTable.size())
                wavetablePosition -= static_cast<float>(expectedTable.size());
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
