#pragma once

#include <cstdint>
#include <type_traits>

enum class EngineCommandType : std::uint8_t
{
    SetMasterGain,
    SetFilterCutoff,
    AllNotesOff,
    AllSoundOff,
    Pause,
    Resume,
    Stop,
    Play
};

struct EngineCommand
{
    EngineCommandType type = EngineCommandType::Pause;
    float value = 0.0f;
    std::uint8_t channel = 0xFFU;
};

static_assert(std::is_trivially_copyable<EngineCommand>::value);
static_assert(std::is_nothrow_copy_assignable<EngineCommand>::value);
