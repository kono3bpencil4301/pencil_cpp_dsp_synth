#pragma once

#include "filters/iir_designer.h"
#include "synth/additive_synth.h"
#include "synth/envelope_adsr.h"

#include <cstdint>
#include <string>

struct EnvelopePreset
{
    float attack = 0.05f;
    float decay = 0.3f;
    float sustain = 0.6f;
    float release = 0.8f;
    CurveType curve = CurveType::Linear;
};

struct SynthPreset
{
    std::string name = "init";
    OscillatorType oscillator = OscillatorType::Sawtooth;
    EnvelopePreset amplitudeEnvelope;
    bool voiceFilterEnabled = false;
    IIRDesigner::BiquadType filterType =
        IIRDesigner::BiquadType::Lowpass;
    float filterCutoff = 2000.0f;
    float filterResonance = 0.70710678f;
    float filterEnvelopeAmount = 2.0f;
    EnvelopePreset filterEnvelope{
        0.05f,
        0.3f,
        0.3f,
        1.5f,
        CurveType::Linear};
    float masterGain = 0.15f;
    std::uint32_t polyphony = 8;
    float smoothingTime = 0.01f;

    static SynthPreset defaults();

    void validate() const;
    void validateForSampleRate(double sampleRate) const;
};
