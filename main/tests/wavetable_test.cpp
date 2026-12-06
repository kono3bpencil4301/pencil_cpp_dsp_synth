#include "synth/wavetable_bank.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <limits>
#include <vector>

namespace
{
    bool testBankQueries()
    {
        WavetableBank bank(48000.0);
        constexpr std::array<OscillatorType, 4> types{
            OscillatorType::Sine,
            OscillatorType::Square,
            OscillatorType::Sawtooth,
            OscillatorType::Triangle};

        for (const auto type : types)
        {
            const auto *table = bank.tryGet(type, 69);
            if (!table || table->size() != AdditiveWavetableFactory::kDefaultTableSize)
                return false;

            for (float sample : *table)
            {
                if (!std::isfinite(sample))
                    return false;
            }

            if (bank.tryGet(type, 69) != table)
                return false;
        }

        if (bank.tryGet(OscillatorType::Sine, -1) ||
            bank.tryGet(OscillatorType::Sine, 128) ||
            bank.tryGet(static_cast<OscillatorType>(4), 69))
        {
            return false;
        }

        WavetableBank nyquistBank(880.0);
        return nyquistBank.tryGet(OscillatorType::Sine, 69) == nullptr &&
               nyquistBank.tryGet(OscillatorType::Sine, 68) != nullptr;
    }

    bool testInterpolationAndPeriodicWrap()
    {
        const std::vector<float> table{0.0f, 1.0f, 0.0f, -1.0f};
        constexpr std::array<float, 8> expected{
            0.0f, 0.5f, 1.0f, 0.5f,
            0.0f, -0.5f, -1.0f, -0.5f};

        Oscillator oscillator;
        oscillator.setSampleRate(8000.0f);
        oscillator.setFrequency(1000.0f);
        oscillator.setAmplitude(1.0f);
        oscillator.useWavetable(table);

        for (float value : expected)
        {
            if (std::abs(oscillator.process() - value) > 0.00001f)
                return false;
        }

        return true;
    }

    bool testInvalidOscillatorInputsAreSilent()
    {
        Oscillator oscillator;
        oscillator.setSampleRate(8000.0f);
        oscillator.setFrequency(1000.0f);
        oscillator.setAmplitude(1.0f);

        const std::vector<float> emptyTable;
        const std::vector<float> validTable{0.0f, 1.0f};
        oscillator.useWavetable(emptyTable);
        if (oscillator.process() != 0.0f)
            return false;

        oscillator.useWavetable(validTable);
        oscillator.setFrequency(4000.0f);
        if (oscillator.process() != 0.0f)
            return false;

        oscillator.setFrequency(-1.0f);
        if (oscillator.process() != 0.0f)
            return false;

        oscillator.setFrequency(std::numeric_limits<float>::quiet_NaN());
        if (oscillator.process() != 0.0f)
            return false;

        oscillator.setFrequency(1000.0f);
        oscillator.setSampleRate(0.0f);
        return oscillator.process() == 0.0f;
    }

    bool testOwnedWavetableCopiesIndependently()
    {
        constexpr float sampleRate = 8000.0f;
        constexpr float frequency = 1000.0f;
        const auto expectedTable =
            AdditiveWavetableFactory::createSquareTable(
                frequency,
                sampleRate);

        Oscillator original;
        original.setSampleRate(sampleRate);
        original.setFrequency(frequency);
        original.setAmplitude(1.0f);
        original.setWavetable(OscillatorType::Square);

        Oscillator copy = original;
        original.setWavetable(OscillatorType::Sine);

        double position = 0.0;
        const double step =
            static_cast<double>(expectedTable.size()) *
            frequency / sampleRate;
        for (int i = 0; i < 32; ++i)
        {
            const std::size_t index0 =
                static_cast<std::size_t>(position);
            const std::size_t index1 =
                (index0 + 1) % expectedTable.size();
            const double fraction =
                position - static_cast<double>(index0);
            const float expected = static_cast<float>(
                expectedTable[index0] +
                fraction * (expectedTable[index1] - expectedTable[index0]));

            if (std::abs(copy.process() - expected) > 0.00001f)
                return false;

            position += step;
            if (position >= expectedTable.size())
                position -= expectedTable.size();
        }

        return true;
    }
}

int main()
{
    if (!testBankQueries())
    {
        std::cerr << "Wavetable bank query test failed\n";
        return 1;
    }
    if (!testInterpolationAndPeriodicWrap())
    {
        std::cerr << "Wavetable interpolation test failed\n";
        return 1;
    }
    if (!testInvalidOscillatorInputsAreSilent())
    {
        std::cerr << "Oscillator input validation test failed\n";
        return 1;
    }
    if (!testOwnedWavetableCopiesIndependently())
    {
        std::cerr << "Owned wavetable copy test failed\n";
        return 1;
    }

    return 0;
}
