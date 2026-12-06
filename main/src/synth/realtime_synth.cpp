#include "realtime_synth.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

RealtimeSynth::RealtimeSynth(int polyphonyOverride)
    : polyphonyOverride(polyphonyOverride)
{
    if (polyphonyOverride < 0 || polyphonyOverride > 64)
        throw std::invalid_argument(
            "Polyphony override must be between 0 and 64");
}

void RealtimeSynth::prepare(
    uint32_t sampleRate,
    uint32_t channels)
{
    prepare(
        sampleRate,
        channels,
        SynthPreset::defaults(),
        VoiceAllocationPolicy::RejectNew,
        static_cast<std::uint32_t>(polyphonyOverride));
}

void RealtimeSynth::prepare(
    uint32_t sampleRate,
    uint32_t channels,
    const SynthPreset &preset,
    VoiceAllocationPolicy allocationPolicy,
    std::uint32_t polyphonyOverride)
{
    if (sampleRate == 0 || channels == 0)
        throw std::invalid_argument("Invalid audio format");

    preset.validateForSampleRate(sampleRate);
    if (polyphonyOverride > 64)
        throw std::invalid_argument(
            "Polyphony override must not exceed 64");

    const auto selectedOverride =
        polyphonyOverride == 0
            ? static_cast<std::uint32_t>(this->polyphonyOverride)
            : polyphonyOverride;
    const auto polyphony = selectedOverride == 0
                               ? preset.polyphony
                               : selectedOverride;

    auto preparedVoices = std::make_unique<voice_manager>(
        static_cast<int>(polyphony),
        static_cast<float>(sampleRate),
        allocationPolicy,
        preset.smoothingTime);
    preparedVoices->setWavetable(preset.oscillator);
    preparedVoices->setADSRAll(
        preset.amplitudeEnvelope.attack,
        preset.amplitudeEnvelope.decay,
        preset.amplitudeEnvelope.sustain,
        preset.amplitudeEnvelope.release);
    preparedVoices->setCurveTypeAll(preset.amplitudeEnvelope.curve);
    preparedVoices->setVoiceFilter(
        preset.voiceFilterEnabled,
        preset.filterEnvelopeAmount,
        preset.filterCutoff,
        preset.filterResonance,
        preset.filterType,
        preset.filterEnvelope.curve,
        preset.filterEnvelope.attack,
        preset.filterEnvelope.decay,
        preset.filterEnvelope.sustain,
        preset.filterEnvelope.release);
    preparedVoices->setMasterGain(1.0f);

    ParameterSmoother preparedGain;
    preparedGain.prepare(sampleRate, preset.smoothingTime);
    preparedGain.reset(preset.masterGain);

    this->sampleRate = sampleRate;
    this->channels = channels;
    voices = std::move(preparedVoices);
    masterGainSmoother = preparedGain;
}

bool RealtimeSynth::noteOn(
    int note,
    float velocity,
    uint8_t channel)
{
    if (!voices || !std::isfinite(velocity))
        return false;

    return voices->noteOn(note, velocity, channel);
}

void RealtimeSynth::noteOff(
    int note,
    uint8_t channel)
{
    if (voices)
        voices->noteOff(note, channel);
}

void RealtimeSynth::allNotesOff() noexcept
{
    if (voices)
        voices->allNotesOff();
}

void RealtimeSynth::allNotesOff(uint8_t channel) noexcept
{
    if (voices)
        voices->allNotesOff(channel);
}

void RealtimeSynth::allSoundOff() noexcept
{
    if (voices)
        voices->allSoundOff();
}

void RealtimeSynth::allSoundOff(uint8_t channel) noexcept
{
    if (voices)
        voices->allSoundOff(channel);
}

void RealtimeSynth::resetNoteTracking() noexcept
{
    if (voices)
        voices->resetNoteTracking();
}

bool RealtimeSynth::setMasterGainTarget(float gain) noexcept
{
    if (!std::isfinite(gain) || gain < 0.0f || gain > 4.0f)
        return false;
    masterGainSmoother.setTarget(gain);
    return true;
}

bool RealtimeSynth::setFilterCutoffTarget(float cutoff) noexcept
{
    return voices && voices->setFilterCutoffTarget(cutoff);
}

void RealtimeSynth::setFilterControllerChannel(
    uint8_t channel) noexcept
{
    if (channel < 16)
        filterControllerChannel = channel;
}

bool RealtimeSynth::setFilterCutoffFromMidiCC(
    uint8_t channel,
    float normalizedValue) noexcept
{
    if (channel != filterControllerChannel ||
        !std::isfinite(normalizedValue) ||
        normalizedValue < 0.0f ||
        normalizedValue > 1.0f ||
        !voices ||
        sampleRate == 0)
    {
        return false;
    }

    const float minimumCutoff = 20.0f;
    const float maximumCutoff =
        static_cast<float>(sampleRate) * 0.489f;
    const float cutoff =
        minimumCutoff +
        normalizedValue * (maximumCutoff - minimumCutoff);
    return voices->setFilterCutoffTarget(cutoff);
}

std::size_t RealtimeSynth::activeVoiceCount() const noexcept
{
    return voices ? voices->getActiveVoiceCount() : 0;
}

std::uint64_t RealtimeSynth::voiceStealingCount() const noexcept
{
    return voices ? voices->getVoiceStealingCount() : 0;
}

void RealtimeSynth::renderBlock(
    float *output,
    uint32_t frames) noexcept
{
    if (!output)
        return;

    const std::size_t sampleCount =
        static_cast<std::size_t>(frames) * channels;
    if (!voices)
    {
        std::fill_n(output, sampleCount, 0.0f);
        return;
    }

    for (uint32_t frame = 0; frame < frames; ++frame)
    {
        double sample =
            voices->processUnclipped() * masterGainSmoother.process();
        if (!std::isfinite(sample))
            sample = 0.0;
        sample = std::clamp(sample, -1.0, 1.0);

        for (uint32_t channel = 0; channel < channels; ++channel)
        {
            output[static_cast<std::size_t>(frame) * channels + channel] =
                static_cast<float>(sample);
        }
    }
}
