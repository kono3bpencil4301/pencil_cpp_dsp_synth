#pragma once

#include "voice.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

class voice_manager
{
private:
    WavetableBank wavetableBank;
    std::vector<Voice> voices;
    const float sampleRate;
    float masterGain = 1.0f;
    OscillatorType wavetableType = OscillatorType::Sine;

public:
    explicit voice_manager(
        int numVoices = 8,
        float sampleRate = 44100.0f)
        : wavetableBank(sampleRate),
          sampleRate(sampleRate)
    {
        initVoices(numVoices);
    }

    voice_manager(const voice_manager &) = delete;
    voice_manager &operator=(const voice_manager &) = delete;
    voice_manager(voice_manager &&) = delete;
    voice_manager &operator=(voice_manager &&) = delete;

    void setADSRAll(
        float attackTime,
        float decayTime,
        float sustainLevel,
        float releaseTime)
    {
        for (auto &voice : voices)
            voice.setADSRAll(attackTime, decayTime, sustainLevel, releaseTime);
    }

    void setWavetable(OscillatorType type)
    {
        wavetableType = type;
        for (auto &voice : voices)
            voice.setWavetable(type);
    }

    void setVoiceFilter(
        bool enabled,
        float amount,
        float cutoff,
        float resonance,
        IIRDesigner::BiquadType type,
        CurveType curveType,
        float attack,
        float decay,
        float sustain,
        float release)
    {
        for (auto &voice : voices)
        {
            voice.setVoiceFilter(
                enabled,
                amount,
                cutoff,
                resonance,
                type,
                curveType,
                attack,
                decay,
                sustain,
                release);
        }
    }

    void setMasterGain(float gain)
    {
        if (!std::isfinite(gain) || gain < 0.0f)
            throw std::invalid_argument("masterGain must be non-negative and finite");

        masterGain = gain;
    }

    std::size_t getVoiceCount() const
    {
        return voices.size();
    }

    bool noteOn(int note, float velocity, uint8_t channel)
    {
        if (!std::isfinite(velocity) ||
            !wavetableBank.tryGet(wavetableType, note))
        {
            return false;
        }

        for (auto &voice : voices)
        {
            if (!voice.isActive())
            {
                if (voice.noteOn(note, velocity, channel))
                    return true;
            }
        }

        return false;
    }

    void noteOff(int note, uint8_t channel)
    {
        for (auto &voice : voices)
        {
            if (voice.matchesNote(note, channel))
            {
                voice.noteOff();
            }
        }
    }

    void allNotesOff()
    {
        for (auto &voice : voices)
            voice.noteOff();
    }

    void allNotesOff(uint8_t channel)
    {
        for (auto &voice : voices)
        {
            if (voice.matchesChannel(channel))
                voice.noteOff();
        }
    }

    void allSoundOff()
    {
        for (auto &voice : voices)
            voice.allSoundOff();
    }

    void allSoundOff(uint8_t channel)
    {
        for (auto &voice : voices)
        {
            if (voice.matchesChannel(channel))
                voice.allSoundOff();
        }
    }

    std::size_t getActiveVoiceCount() const
    {
        return static_cast<std::size_t>(
            std::count_if(
                voices.begin(),
                voices.end(),
                [](const Voice &voice)
                {
                    return voice.isActive();
                }));
    }

    double process()
    {
        double output = 0.0;
        for (auto &voice : voices)
            output += voice.process();

        return std::clamp(
            output * static_cast<double>(masterGain),
            -1.0,
            1.0);
    }

private:
    void initVoices(int numVoices)
    {
        if (numVoices < 0)
            throw std::invalid_argument("numVoices must not be negative");

        voices.reserve(static_cast<std::size_t>(numVoices));
        for (int i = 0; i < numVoices; ++i)
        {
            voices.emplace_back();
            voices.back().setSampleRate(sampleRate);
            voices.back().setWavetableBank(wavetableBank);
            voices.back().setWavetable(wavetableType);
        }
    }
};
