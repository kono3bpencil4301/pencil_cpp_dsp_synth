#include "audio/wasapi_device.h"
#include "synth/realtime_synth.h"
#include "core/spsc_ring_buffer.h"
#include "midi/midi_event.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <thread>

struct DemoState
{
    RealtimeSynth synth{8};

    SpscRingBuffer<MidiEvent, 1024> eventQueue;

    uint64_t currentFrame = 0;
    uint64_t rejectedNotes = 0;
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
        return 1;

    constexpr int notes[] = {60, 64, 67};

    std::cout << "Sending NoteOn events\n";

    for (int note : notes)
    {
        if (!state.eventQueue.tryPush({MidiEventType::NoteOn,
                                       static_cast<uint8_t>(note),
                                       0,
                                       0.8f}))
        {
            device.stop();
            return 1;
        }
    }

    std::this_thread::sleep_for(
        std::chrono::seconds(2));

    std::cout << "Sending NoteOff events\n";

    for (int note : notes)
    {
        if (!state.eventQueue.tryPush({MidiEventType::NoteOff,
                                       static_cast<uint8_t>(note),
                                       0,
                                       0.0f}))
        {
            device.stop();
            return 1;
        }
    }

    std::this_thread::sleep_for(
        std::chrono::seconds(2));

    device.stop();

    std::cout << "Rejected notes: "
              << state.rejectedNotes << '\n';

    return FAILED(device.lastError()) ? 1 : 0;
}