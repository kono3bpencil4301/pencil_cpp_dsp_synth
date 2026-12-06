#pragma once

#include <cstdint>

enum class EngineState : std::uint8_t
{
    Unprepared,
    Ready,
    Playing,
    Paused,
    Stopped,
    Finished,
    Error
};
