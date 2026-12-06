#pragma once

#include "dsp/parameter_smoother.h"
#include "synth/synth_preset.h"
#include "voice_manager.h"

#include <cstdint>
#include <memory>

class RealtimeSynth
{
public:
    explicit RealtimeSynth(int polyphonyOverride = 0);

    void prepare(
        uint32_t sampleRate,
        uint32_t channels);
    void prepare(
        uint32_t sampleRate,
        uint32_t channels,
        const SynthPreset &preset,
        VoiceAllocationPolicy allocationPolicy =
            VoiceAllocationPolicy::RejectNew,
        std::uint32_t polyphonyOverride = 0);

    bool noteOn(
        int note,
        float velocity,
        uint8_t channel = 0);

    void noteOff(
        int note,
        uint8_t channel = 0);

    void allNotesOff() noexcept;
    void allNotesOff(uint8_t channel) noexcept;
    void allSoundOff() noexcept;
    void allSoundOff(uint8_t channel) noexcept;
    void resetNoteTracking() noexcept;

    bool setMasterGainTarget(float gain) noexcept;
    bool setFilterCutoffTarget(float cutoff) noexcept;
    void setFilterControllerChannel(uint8_t channel) noexcept;
    bool setFilterCutoffFromMidiCC(
        uint8_t channel,
        float normalizedValue) noexcept;

    std::size_t activeVoiceCount() const noexcept;
    std::uint64_t voiceStealingCount() const noexcept;

    void renderBlock(
        float *output,
        uint32_t frames) noexcept;

private:
    const int polyphonyOverride;

    uint32_t sampleRate = 0;
    uint32_t channels = 0;

    std::unique_ptr<voice_manager> voices;
    ParameterSmoother masterGainSmoother;
    uint8_t filterControllerChannel = 0;
};