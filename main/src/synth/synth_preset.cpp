#include "synth_preset.h"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace
{
    bool isValid(OscillatorType type) noexcept
    {
        switch (type)
        {
        case OscillatorType::Sine:
        case OscillatorType::Square:
        case OscillatorType::Sawtooth:
        case OscillatorType::Triangle:
            return true;
        }
        return false;
    }

    bool isValid(CurveType type) noexcept
    {
        switch (type)
        {
        case CurveType::Linear:
        case CurveType::EaseIn:
        case CurveType::EaseOut:
            return true;
        }
        return false;
    }

    bool isValid(IIRDesigner::BiquadType type) noexcept
    {
        switch (type)
        {
        case IIRDesigner::BiquadType::Lowpass:
        case IIRDesigner::BiquadType::Highpass:
        case IIRDesigner::BiquadType::Bandpass:
        case IIRDesigner::BiquadType::Notch:
            return true;
        }
        return false;
    }

    void validateEnvelope(const EnvelopePreset &envelope, const char *name)
    {
        const auto validTime = [](float value)
        {
            return std::isfinite(value) && value >= 0.0f && value <= 60.0f;
        };

        if (!validTime(envelope.attack) ||
            !validTime(envelope.decay) ||
            !validTime(envelope.release) ||
            !std::isfinite(envelope.sustain) ||
            envelope.sustain < 0.0f ||
            envelope.sustain > 1.0f ||
            !isValid(envelope.curve))
        {
            throw std::invalid_argument(
                std::string("Invalid ") + name + " envelope");
        }
    }
}

SynthPreset SynthPreset::defaults()
{
    return SynthPreset{};
}

void SynthPreset::validate() const
{
    if (name.empty() || name.size() > 64)
        throw std::invalid_argument("Preset name must contain 1 to 64 characters");
    if (!isValid(oscillator))
        throw std::invalid_argument("Invalid oscillator type");
    validateEnvelope(amplitudeEnvelope, "amplitude");
    validateEnvelope(filterEnvelope, "filter");

    if (!isValid(filterType))
        throw std::invalid_argument("Invalid filter type");
    if (!std::isfinite(filterCutoff) || filterCutoff < 20.0f)
        throw std::invalid_argument("Filter cutoff must be finite and at least 20 Hz");
    if (!std::isfinite(filterResonance) ||
        filterResonance < 0.1f ||
        filterResonance > 20.0f)
    {
        throw std::invalid_argument("Filter Q must be between 0.1 and 20");
    }
    if (!std::isfinite(filterEnvelopeAmount) ||
        filterEnvelopeAmount < 0.0f ||
        filterEnvelopeAmount > 8.0f)
    {
        throw std::invalid_argument(
            "Filter envelope amount must be between 0 and 8 octaves");
    }
    if (!std::isfinite(masterGain) ||
        masterGain < 0.0f ||
        masterGain > 4.0f)
    {
        throw std::invalid_argument("Master gain must be between 0 and 4");
    }
    if (polyphony == 0 || polyphony > 64)
        throw std::invalid_argument("Polyphony must be between 1 and 64");
    if (!std::isfinite(smoothingTime) ||
        smoothingTime < 0.0f ||
        smoothingTime > 5.0f)
    {
        throw std::invalid_argument(
            "Parameter smoothing time must be between 0 and 5 seconds");
    }
}

void SynthPreset::validateForSampleRate(double sampleRate) const
{
    validate();
    if (!std::isfinite(sampleRate) || sampleRate <= 0.0)
        throw std::invalid_argument("Sample rate must be finite and positive");

    const double maxEnvelopeTime =
        static_cast<double>(std::numeric_limits<int>::max()) / sampleRate;
    for (const auto *envelope : {&amplitudeEnvelope, &filterEnvelope})
    {
        if (envelope->attack > maxEnvelopeTime ||
            envelope->decay > maxEnvelopeTime ||
            envelope->release > maxEnvelopeTime)
        {
            throw std::invalid_argument(
                "Envelope duration overflows the sample counter");
        }
    }

    if (filterCutoff >= sampleRate * 0.49)
        throw std::invalid_argument(
            "Filter cutoff must be below 0.49 times the device sample rate");

    IIRDesigner::Biquad(
        filterType,
        filterCutoff,
        sampleRate,
        filterResonance);
}
