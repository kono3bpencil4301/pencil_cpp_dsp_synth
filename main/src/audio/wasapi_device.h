#pragma once

#include <windows.h>
#include <cstdint>
#include <thread>
#include <atomic>
#include <future>

class WASAPIDevice
{
public:
    using RenderCallback = void (*)(float *output, uint32_t frames, uint32_t channels, uint32_t sampleRate, void *userData) noexcept;
    // Called after format and buffer discovery, before the audio stream starts.
    using PrepareCallback = HRESULT (*)(
        uint32_t sampleRate,
        uint32_t channels,
        uint32_t bufferFrames,
        void *userData);
    WASAPIDevice() = default;
    ~WASAPIDevice();
    WASAPIDevice(const WASAPIDevice &) = delete;
    WASAPIDevice &operator=(const WASAPIDevice &) = delete;

    HRESULT start(
        RenderCallback callback,
        void *userData,
        PrepareCallback prepareCallback = nullptr);
    void stop();
    HRESULT lastError() const noexcept;
    bool isRunning() const noexcept;

private:
    void audioLoop(
        RenderCallback,
        PrepareCallback,
        void *userData,
        std::promise<HRESULT> ready);
    std::thread audioThread;
    std::atomic<HRESULT> error{S_OK};
    std::atomic<bool> threadExited{true};
    HANDLE stopEvent = nullptr;
};