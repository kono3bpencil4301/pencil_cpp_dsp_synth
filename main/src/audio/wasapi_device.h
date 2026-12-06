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
    WASAPIDevice() = default;
    ~WASAPIDevice();
    WASAPIDevice(const WASAPIDevice &) = delete;
    WASAPIDevice &operator=(const WASAPIDevice &) = delete;

    HRESULT start(RenderCallback callback, void *userData);
    void stop();
    HRESULT lastError() const noexcept;

private:
    void audioLoop(RenderCallback, void *userData, std::promise<HRESULT> ready);
    std::thread audioThread;
    std::atomic<HRESULT> error{S_OK};
    HANDLE stopEvent = nullptr;
};