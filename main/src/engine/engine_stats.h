#pragma once

#include <cstdint>

struct EngineStats
{
    std::uint64_t renderedFrames = 0;
    std::uint64_t callbackCount = 0;
    std::uint32_t activeVoices = 0;
    std::uint32_t peakActiveVoices = 0;
    std::uint64_t rejectedNotes = 0;
    std::uint64_t voiceStealingCount = 0;
    std::uint32_t midiQueueOverflows = 0;
    std::uint32_t commandQueueOverflows = 0;
    std::uint64_t peakRenderTimeNanoseconds = 0;
    std::uint64_t callbackBudgetOverruns = 0;
    std::uint32_t deviceSampleRate = 0;
    std::uint32_t deviceChannels = 0;
    std::uint32_t deviceBufferFrames = 0;
};
