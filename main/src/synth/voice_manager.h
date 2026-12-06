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
    float sampleRate = 44100.0f;
    float masterGain = 1.0f;
    OscillatorType wavetableType = OscillatorType::Sine;

public:
    explicit voice_manager(int numVoices = 8)
    {
        initVoices(numVoices);
    }

    void initVoices(int numVoices)
    {
        if (numVoices < 0)
            throw std::invalid_argument("numVoices must not be negative");

        voices.clear();
        voices.reserve(static_cast<std::size_t>(numVoices));
        for (int i = 0; i < numVoices; ++i)
        {
            voices.emplace_back();
            voices.back().setSampleRate(sampleRate);
            voices.back().setWavetableBank(wavetableBank);
            voices.back().setWavetable(wavetableType);
        }
    }

    void setSampleRate(float sampleRate)
    {
        if (!std::isfinite(sampleRate) || sampleRate <= 0.0f)
            throw std::invalid_argument("sampleRate must be positive and finite");

        const bool sampleRateChanged = this->sampleRate != sampleRate;
        this->sampleRate = sampleRate;
        if (sampleRateChanged)
            wavetableBank = WavetableBank(sampleRate);
        for (auto &voice : voices)
        {
            voice.setSampleRate(sampleRate);
            voice.setWavetableBank(wavetableBank);
            voice.setWavetable(wavetableType);
        }
    }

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
        if (note < 0 || note >= 128)
            return false;

        for (auto &voice : voices)
        {
            if (!voice.isActive())
            {
                voice.noteOn(note, velocity, channel);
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
};
