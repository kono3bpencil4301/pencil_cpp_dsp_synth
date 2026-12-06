#include "synth/wavetable_bank.h"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <iostream>

int main()
{
    using Clock = std::chrono::steady_clock;

    constexpr double sampleRate = 48000.0;
    constexpr int iterations = 1000;
    volatile double checksum = 0.0;

    auto start = Clock::now();
    for (int i = 0; i < iterations; ++i)
    {
        const int note = 36 + i % 60;
        const double frequency =
            440.0 * std::pow(2.0, (note - 69) / 12.0);
        auto table =
            AdditiveWavetableFactory::createSawtoothTable(
                frequency,
                sampleRate);
        checksum += table[static_cast<std::size_t>(i) % table.size()];
    }
    auto end = Clock::now();
    const double dynamicTime =
        std::chrono::duration<double, std::milli>(end - start).count();

    start = Clock::now();
    WavetableBank bank(sampleRate);
    end = Clock::now();
    const double prepareTime =
        std::chrono::duration<double, std::milli>(end - start).count();

    start = Clock::now();
    for (int i = 0; i < iterations; ++i)
    {
        const int note = 36 + i % 60;
        const auto *table =
            bank.tryGet(OscillatorType::Sawtooth, note);
        if (table)
            checksum += (*table)[static_cast<std::size_t>(i) % table->size()];
    }
    end = Clock::now();
    const double cachedTime =
        std::chrono::duration<double, std::milli>(end - start).count();

    std::cout
        << "Dynamic generation: " << dynamicTime << " ms\n"
        << "Bank preparation: " << prepareTime << " ms\n"
        << "Cached lookup: " << cachedTime << " ms\n"
        << "Checksum: " << checksum << '\n';

    if (cachedTime > 0.0)
    {
        std::cout << "Speedup: " << dynamicTime / cachedTime << "x\n";
    }
}
