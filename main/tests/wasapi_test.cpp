#include "wasapi_device.h"

#include <cmath>
#include <iostream>
#include <chrono>
#include <thread>

struct SineState
{
    double phase = 0.0;
    double frequency = 440.0;
    double amplitude = 0.1;
};

void renderSine(
    float *output,
    uint32_t frames,
    uint32_t channels,
    uint32_t sampleRate,
    void *userData) noexcept
{
    auto *state =
        static_cast<SineState *>(userData);

    constexpr double PI = 3.141592653589793;

    const double phaseStep =
        2.0 * PI * state->frequency / sampleRate;

    for (uint32_t i = 0; i < frames; ++i)
    {
        float sample = static_cast<float>(
            state->amplitude * std::sin(state->phase));

        state->phase += phaseStep;

        if (state->phase >= 2.0 * PI)
            state->phase -= 2.0 * PI;

        for (uint32_t ch = 0; ch < channels; ++ch)
        {
            output[i * channels + ch] = sample;
        }
    }
}

int main()
{
    SineState sine;
    WASAPIDevice device;

    HRESULT hr = device.start(renderSine, &sine);

    if (FAILED(hr))
    {
        std::cerr << "WASAPI initialization failed: 0x"
                  << std::hex << hr << '\n';

        return 1;
    }

    std::cout << "Playing 440Hz sine wave...\n";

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