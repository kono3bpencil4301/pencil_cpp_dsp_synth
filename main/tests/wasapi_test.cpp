#include "wasapi_device.h"
#include "synth/voice_manager.h"

#include <chrono>
#include <iostream>
#include <memory>
#include <new>
#include <thread>

struct AudioState
{
    int polyphony = 8;
    std::unique_ptr<voice_manager> voices;
};

void renderAudio(
    float *output,
    uint32_t frames,
    uint32_t channels,
    uint32_t,
    void *userData) noexcept
{
    auto *state = static_cast<AudioState *>(userData);
    for (uint32_t i = 0; i < frames; ++i)
    {
        const float sample =
            static_cast<float>(state->voices->process());

        for (uint32_t ch = 0; ch < channels; ++ch)
            output[i * channels + ch] = sample;
    }
}

HRESULT prepareAudio(
    uint32_t sampleRate,
    uint32_t channels,
    uint32_t bufferFrames,
    void *userData)
{
    if (!userData || sampleRate == 0 || channels == 0 || bufferFrames == 0)
        return E_INVALIDARG;

    auto *state = static_cast<AudioState *>(userData);
    try
    {
        state->voices = std::make_unique<voice_manager>(
            state->polyphony,
            static_cast<float>(sampleRate));
    }
    catch (const std::bad_alloc &)
    {
        return E_OUTOFMEMORY;
    }

    state->voices->setWavetable(OscillatorType::Sine);
    state->voices->setADSRAll(0.01f, 0.1f, 0.7f, 0.2f);
    state->voices->setMasterGain(0.2f);

    return state->voices->noteOn(69, 1.0f, 0)
               ? S_OK
               : E_FAIL;
}

int main()
{
    AudioState audio;
    WASAPIDevice device;

    HRESULT hr = device.start(renderAudio, &audio, prepareAudio);

    if (FAILED(hr))
    {
        std::cerr << "WASAPI initialization failed: 0x"
                  << std::hex << hr << '\n';

        return 1;
    }

    std::cout << "Playing a prepared voice...\n";

    std::this_thread::sleep_for(
        std::chrono::seconds(5));

    device.stop();

    hr = device.lastError();

    if (FAILED(hr))
    {
        std::cerr << "Audio error: 0x"
                  << std::hex << hr << '\n';

        return 1;
    }

    std::cout << "Audio playback completed successfully.\n";

    return 0;
}