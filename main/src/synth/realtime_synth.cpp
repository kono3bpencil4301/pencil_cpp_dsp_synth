#include "realtime_synth.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

RealtimeSynth::RealtimeSynth(int polyphony)
    : polyphony(polyphony)
{
    if (polyphony <= 0)
        throw std::invalid_argument(
            "Invalid polyphony");
}

void RealtimeSynth::prepare(
    uint32_t sampleRate,
    uint32_t channels)
{
    if (sampleRate == 0 || channels == 0)
        throw std::invalid_argument(
            "Invalid audio format");

    this->sampleRate = sampleRate;
    this->channels = channels;

    voices = std::make_unique<voice_manager>(
        polyphony,
        static_cast<float>(sampleRate));

    voices->setWavetable(
        OscillatorType::Sawtooth);

    voices->setADSRAll(
        0.05f,
        0.3f,
        0.6f,
        0.8f);

    voices->setMasterGain(0.15f);
}

bool RealtimeSynth::noteOn(
    int note,
    float velocity,
    uint8_t channel)
{
    if (!voices || !std::isfinite(velocity))
        return false;

    return voices->noteOn(
        note, velocity, channel);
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

std::size_t RealtimeSynth::activeVoiceCount() const noexcept
{
    return voices ? voices->getActiveVoiceCount() : 0;
}

void RealtimeSynth::renderBlock(
    float *output,
    uint32_t frames) noexcept
{
    if (!output)
        return;

    if (!voices)
    {
        std::fill_n(
            output,
            static_cast<std::size_t>(frames) * channels,
            0.0f);
        return;
    }

    for (uint32_t i = 0; i < frames; ++i)
    {
        double sample = voices->process();

        if (!std::isfinite(sample))
            sample = 0.0;

        for (uint32_t ch = 0; ch < channels; ++ch)
        {
            output[i * channels + ch] =
                static_cast<float>(sample);
        }
    }
}