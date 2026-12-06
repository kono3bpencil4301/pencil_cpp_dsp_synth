#include "config/preset_loader.h"

#include <cmath>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

#ifndef PRESET_DIRECTORY
#error PRESET_DIRECTORY must be defined by CMake
#endif

namespace
{
    bool rejects(const SynthPreset &preset)
    {
        try
        {
            preset.validate();
        }
        catch (const std::invalid_argument &)
        {
            return true;
        }
        return false;
    }

    bool testDefaultsAndFiles()
    {
        const auto defaults = SynthPreset::defaults();
        defaults.validateForSampleRate(48000.0);
        if (defaults.oscillator != OscillatorType::Sawtooth ||
            defaults.amplitudeEnvelope.sustain != 0.6f ||
            defaults.masterGain != 0.15f ||
            defaults.polyphony != 8)
        {
            return false;
        }

        for (const char *name : {
                 "init.json",
                 "saw_lead.json",
                 "soft_pad.json",
                 "square_pluck.json",
                 "bass.json"})
        {
            const auto preset =
                LoadSynthPreset(std::string(PRESET_DIRECTORY) + "\\" + name);
            preset.validateForSampleRate(48000.0);
        }
        return true;
    }

    bool testInvalidValues()
    {
        auto preset = SynthPreset::defaults();
        preset.masterGain = std::numeric_limits<float>::quiet_NaN();
        if (!rejects(preset))
            return false;

        preset = SynthPreset::defaults();
        preset.amplitudeEnvelope.sustain = 1.1f;
        if (!rejects(preset))
            return false;

        preset = SynthPreset::defaults();
        preset.filterResonance = std::numeric_limits<float>::infinity();
        if (!rejects(preset))
            return false;

        preset = SynthPreset::defaults();
        preset.filterCutoff = 24000.0f;
        try
        {
            preset.validateForSampleRate(48000.0);
        }
        catch (const std::invalid_argument &)
        {
            return true;
        }
        return false;
    }

    bool testLoaderRejectsUnknownEnum()
    {
        const auto suffix =
            std::chrono::steady_clock::now()
                .time_since_epoch()
                .count();
        const auto path =
            std::filesystem::temp_directory_path() /
            ("mini_audio_lab_invalid_preset_" +
             std::to_string(suffix) + ".json");
        {
            std::ofstream output(path);
            if (!output)
                return false;
            output << R"({"oscillator":"unknown"})";
        }

        bool rejected = false;
        try
        {
            (void)LoadSynthPreset(path);
        }
        catch (const std::runtime_error &)
        {
            rejected = true;
        }
        std::error_code error;
        std::filesystem::remove(path, error);
        return rejected && !error;
    }
}

int main()
{
    return testDefaultsAndFiles() &&
                   testInvalidValues() &&
                   testLoaderRejectsUnknownEnum()
               ? 0
               : 1;
}
