#pragma once

#include "synth/synth_preset.h"
#include "synth/voice_manager.h"

#include <cstdint>

enum class EngineMode : std::uint8_t
{
    Live,
    Sequence
};

struct EngineConfig
{
    SynthPreset preset = SynthPreset::defaults();
    VoiceAllocationPolicy voiceAllocationPolicy =
        VoiceAllocationPolicy::RejectNew;
    EngineMode mode = EngineMode::Live;
    std::uint32_t polyphonyOverride = 0;
    std::uint8_t filterControllerChannel = 0;
    bool measureRenderTime = false;
};
