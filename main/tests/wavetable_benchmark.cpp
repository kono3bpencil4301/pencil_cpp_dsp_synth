#include "synth/realtime_synth.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
    using Clock = std::chrono::steady_clock;

    struct Measurement
    {
        double averageMicroseconds = 0.0;
        double p95Microseconds = 0.0;
        double p99Microseconds = 0.0;
        double maximumMicroseconds = 0.0;
    };

    Measurement measure(
        RealtimeSynth &synth,
        std::uint32_t frames,
        std::vector<float> &buffer)
    {
        constexpr std::size_t warmupBlocks = 30;
        constexpr std::size_t measuredBlocks = 301;
        for (std::size_t i = 0; i < warmupBlocks; ++i)
            synth.renderBlock(buffer.data(), frames);

        std::vector<double> samples;
        samples.reserve(measuredBlocks);
        for (std::size_t i = 0; i < measuredBlocks; ++i)
        {
            const auto start = Clock::now();
            synth.renderBlock(buffer.data(), frames);
            const auto elapsed =
                std::chrono::duration<double, std::micro>(
                    Clock::now() - start)
                    .count();
            samples.push_back(elapsed);
        }

        std::sort(samples.begin(), samples.end());
        double total = 0.0;
        for (double value : samples)
            total += value;
        return {
            total / samples.size(),
            samples[(samples.size() - 1) * 95 / 100],
            samples[(samples.size() - 1) * 99 / 100],
            samples.back()};
    }

    void runCase(
        std::uint32_t sampleRate,
        std::uint32_t polyphony,
        bool filterEnabled)
    {
        SynthPreset preset = SynthPreset::defaults();
        preset.polyphony = polyphony;
        preset.masterGain = 0.1f;
        preset.smoothingTime = 0.01f;
        preset.voiceFilterEnabled = filterEnabled;
        preset.filterCutoff =
            std::min(2500.0f, static_cast<float>(sampleRate) * 0.2f);

        RealtimeSynth synth;
        synth.prepare(sampleRate, 2, preset);
        for (std::uint32_t voice = 0; voice < polyphony; ++voice)
        {
            if (!synth.noteOn(36 + static_cast<int>(voice), 0.8f))
                throw std::runtime_error(
                    "Benchmark could not fill the voice pool");
        }

        std::vector<float> buffer(512U * 2U);
        constexpr std::array<std::uint32_t, 3> blockSizes{
            128, 256, 512};
        for (std::uint32_t frames : blockSizes)
        {
            const auto result = measure(synth, frames, buffer);
            const double budgetMicroseconds =
                1.0e6 * frames / sampleRate;
            const double budgetPercent =
                100.0 * result.averageMicroseconds /
                budgetMicroseconds;
            const double realtimeMultiplier =
                budgetMicroseconds / result.averageMicroseconds;

            std::cout << sampleRate << ','
                      << polyphony << ','
                      << (filterEnabled ? "on" : "off") << ','
                      << frames << ','
                      << result.averageMicroseconds << ','
                      << result.p95Microseconds << ','
                      << result.p99Microseconds << ','
                      << result.maximumMicroseconds << ','
                      << budgetPercent << ','
                      << realtimeMultiplier << '\n';
        }
    }
}

int main()
{
    std::cout
        << "sample_rate,voices,filter,block_frames,average_us,p95_us,"
           "p99_us,max_us,average_budget_percent,realtime_multiplier\n";
    try
    {
        constexpr std::array<std::uint32_t, 3> sampleRates{
            44100, 48000, 96000};
        constexpr std::array<std::uint32_t, 4> polyphonies{
            8, 16, 32, 64};

        for (std::uint32_t sampleRate : sampleRates)
        {
            for (std::uint32_t polyphony : polyphonies)
            {
                runCase(sampleRate, polyphony, false);
                runCase(sampleRate, polyphony, true);
            }
        }
    }
    catch (const std::exception &error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';
        return 1;
    }
}
