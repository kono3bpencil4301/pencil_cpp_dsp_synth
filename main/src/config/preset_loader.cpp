#include "preset_loader.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <stdexcept>
#include <string>

namespace
{
    using json = nlohmann::json;

    float readFloat(
        const json &object,
        const char *key,
        float fallback)
    {
        if (!object.contains(key))
            return fallback;
        if (!object.at(key).is_number())
            throw std::runtime_error(
                std::string(key) + " must be a number");
        return object.at(key).get<float>();
    }

    std::string readString(
        const json &object,
        const char *key,
        const std::string &fallback)
    {
        if (!object.contains(key))
            return fallback;
        if (!object.at(key).is_string())
            throw std::runtime_error(
                std::string(key) + " must be a string");
        return object.at(key).get<std::string>();
    }

    bool readBool(
        const json &object,
        const char *key,
        bool fallback)
    {
        if (!object.contains(key))
            return fallback;
        if (!object.at(key).is_boolean())
            throw std::runtime_error(
                std::string(key) + " must be a boolean");
        return object.at(key).get<bool>();
    }

    CurveType parseCurve(const std::string &name)
    {
        if (name == "linear")
            return CurveType::Linear;
        if (name == "ease_in")
            return CurveType::EaseIn;
        if (name == "ease_out")
            return CurveType::EaseOut;
        throw std::runtime_error("Unknown envelope curve: " + name);
    }

    OscillatorType parseOscillator(const std::string &name)
    {
        if (name == "sine")
            return OscillatorType::Sine;
        if (name == "square")
            return OscillatorType::Square;
        if (name == "sawtooth")
            return OscillatorType::Sawtooth;
        if (name == "triangle")
            return OscillatorType::Triangle;
        throw std::runtime_error("Unknown oscillator type: " + name);
    }

    IIRDesigner::BiquadType parseFilterType(const std::string &name)
    {
        if (name == "lowpass")
            return IIRDesigner::BiquadType::Lowpass;
        if (name == "highpass")
            return IIRDesigner::BiquadType::Highpass;
        if (name == "bandpass")
            return IIRDesigner::BiquadType::Bandpass;
        if (name == "notch")
            return IIRDesigner::BiquadType::Notch;
        throw std::runtime_error("Unknown filter type: " + name);
    }

    EnvelopePreset parseEnvelope(
        const json &object,
        const EnvelopePreset &defaults,
        const char *name)
    {
        if (!object.is_object())
            throw std::runtime_error(
                std::string(name) + " must be an object");

        EnvelopePreset result;
        result.attack = readFloat(object, "attack", defaults.attack);
        result.decay = readFloat(object, "decay", defaults.decay);
        result.sustain = readFloat(object, "sustain", defaults.sustain);
        result.release = readFloat(object, "release", defaults.release);
        result.curve = parseCurve(
            readString(
                object,
                "curve",
                defaults.curve == CurveType::EaseIn
                    ? "ease_in"
                    : defaults.curve == CurveType::EaseOut
                          ? "ease_out"
                          : "linear"));
        return result;
    }
}

SynthPreset LoadSynthPreset(const std::filesystem::path &path)
{
    std::ifstream input(path);
    if (!input)
        throw std::runtime_error(
            "Cannot open synth preset: " + path.string());

    json root;
    input >> root;
    if (!root.is_object())
        throw std::runtime_error("Synth preset root must be an object");

    SynthPreset preset = SynthPreset::defaults();
    preset.name = readString(root, "name", preset.name);
    preset.oscillator = parseOscillator(
        readString(root, "oscillator", "sawtooth"));
    preset.amplitudeEnvelope = parseEnvelope(
        root.value("amplitudeEnvelope", json::object()),
        preset.amplitudeEnvelope,
        "amplitudeEnvelope");

    if (root.contains("voiceFilter"))
    {
        const auto &filter = root.at("voiceFilter");
        if (!filter.is_object())
            throw std::runtime_error("voiceFilter must be an object");

        preset.voiceFilterEnabled =
            readBool(filter, "enabled", preset.voiceFilterEnabled);
        preset.filterType = parseFilterType(
            readString(filter, "type", "lowpass"));
        preset.filterCutoff =
            readFloat(filter, "cutoff", preset.filterCutoff);
        preset.filterResonance =
            readFloat(filter, "resonance", preset.filterResonance);
        preset.filterEnvelopeAmount =
            readFloat(filter, "envelopeAmount", preset.filterEnvelopeAmount);
        preset.filterEnvelope = parseEnvelope(
            filter.value("envelope", json::object()),
            preset.filterEnvelope,
            "voiceFilter.envelope");
    }

    if (root.contains("polyphony"))
    {
        if (!root.at("polyphony").is_number_integer())
            throw std::runtime_error("polyphony must be an integer");
        const int polyphony = root.at("polyphony").get<int>();
        if (polyphony < 0)
            throw std::runtime_error("polyphony must not be negative");
        preset.polyphony = static_cast<std::uint32_t>(polyphony);
    }

    preset.masterGain = readFloat(root, "masterGain", preset.masterGain);
    preset.smoothingTime =
        readFloat(root, "smoothingTime", preset.smoothingTime);
    preset.validate();
    return preset;
}
