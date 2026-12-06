#include "audio/wasapi_device.h"
#include "synth/realtime_synth.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <thread>

struct DemoState
{
    RealtimeSynth synth{8};

    uint32_t sampleRate = 0;
    uint64_t currentFrame = 0;
};

HRESULT PrepareAudio(
    uint32_t sampleRate,
    uint32_t channels,
    uint32_t bufferFrames,
    void *userData)
{
    auto &state =
        *static_cast<DemoState *>(userData);

    try
    {
        state.sampleRate = sampleRate;
        state.currentFrame = 0;

        state.synth.prepare(
            sampleRate,
            channels);

        return S_OK;
    }
    catch (...)
    {
        return E_FAIL;
    }
}

void RenderAudio(
    float *output,
    uint32_t frames,
    uint32_t channels,
    uint32_t sampleRate,
    void *userData) noexcept
{
    auto &state =
        *static_cast<DemoState *>(userData);

    auto &synth = state.synth;

    const uint64_t offFrame =
        2ULL * sampleRate;

    uint32_t rendered = 0;

    while (rendered < frames)
    {
        if (state.currentFrame == 0)
        {
            synth.noteOn(60, 0.8f);
            synth.noteOn(64, 0.8f);
            synth.noteOn(67, 0.8f);
        }

        if (state.currentFrame == offFrame)
        {
            synth.noteOff(60);
            synth.noteOff(64);
            synth.noteOff(67);
        }

        uint32_t blockSize = frames - rendered;

        // 如果 NoteOff 位于当前 Block 内部，
        // 则将 Block 分割至事件发生的位置。
        if (state.currentFrame < offFrame)
        {
            blockSize = static_cast<uint32_t>(
                std::min<uint64_t>(
                    blockSize,
                    offFrame - state.currentFrame));
        }

        synth.renderBlock(
            output + rendered * channels,
            blockSize);

        rendered += blockSize;
        state.currentFrame += blockSize;
    }
}

int main()
{
    DemoState state;
    WASAPIDevice device;

    HRESULT hr = device.start(
        RenderAudio,
        &state,
        PrepareAudio);

    if (FAILED(hr))
    {
        std::cerr << "Start failed: 0x"
                  << std::hex << hr << '\n';

        return 1;
    }

    std::cout << "Playing realtime chord...\n";

    std::this_thread::sleep_for(
        std::chrono::seconds(4));

    device.stop();

    return FAILED(device.lastError()) ? 1 : 0;
}