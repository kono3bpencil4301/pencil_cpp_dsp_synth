#pragma once

#include "voice_manager.h"

#include <cstdint>
#include <memory>

class RealtimeSynth
{
public:
    explicit RealtimeSynth(int polyphony = 8);

    void prepare(
        uint32_t sampleRate,
        uint32_t channels);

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

    std::size_t activeVoiceCount() const noexcept;

    void renderBlock(
        float *output,
        uint32_t frames) noexcept;

private:
    const int polyphony;

    uint32_t sampleRate = 0;
    uint32_t channels = 0;

    std::unique_ptr<voice_manager> voices;
};