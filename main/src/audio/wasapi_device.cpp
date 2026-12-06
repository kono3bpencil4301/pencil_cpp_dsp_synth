#include "wasapi_device.h"

#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>

#include <memory>
#include <utility>

namespace
{
    struct ComDeleter
    {
        template <typename T>
        void operator()(T *ptr) const noexcept
        {
            if (ptr)
                ptr->Release();
        }
    };
    template <typename T>
    using ComPtr = std::unique_ptr<T, ComDeleter>; // ComPtr 是一个智能指针，用于管理 COM 对象的生命周期
    struct FormatDeleter
    {
        void operator()(WAVEFORMATEX *ptr) const noexcept
        {
            CoTaskMemFree(ptr);
        }
    };
    struct HandleDeleter
    {
        void operator()(void *h) const noexcept
        {
            if (h)
                CloseHandle(h);
        }
    };
    struct ComScope
    {
        ~ComScope() noexcept
        {
            CoUninitialize();
        }
    };

    void check(HRESULT hr)
    {
        if (FAILED(hr))
            throw hr;
    }
}
WASAPIDevice::~WASAPIDevice()
{
    stop();
}

HRESULT WASAPIDevice::start(
    RenderCallback callback,
    void *userData,
    PrepareCallback prepareCallback)
{
    if (!callback)
        return E_INVALIDARG;

    if (audioThread.joinable())
        return E_UNEXPECTED;

    error.store(S_OK);
    threadExited.store(false, std::memory_order_release);

    stopEvent = CreateEvent(
        nullptr, TRUE, FALSE, nullptr);

    if (!stopEvent)
    {
        threadExited.store(true, std::memory_order_release);
        return HRESULT_FROM_WIN32(GetLastError());
    }

    std::promise<HRESULT> ready;
    auto result = ready.get_future();

    try
    {
        audioThread = std::thread(
            &WASAPIDevice::audioLoop,
            this,
            callback,
            prepareCallback,
            userData,
            std::move(ready));
    }
    catch (...)
    {
        CloseHandle(stopEvent);
        stopEvent = nullptr;
        threadExited.store(true, std::memory_order_release);
        return E_FAIL;
    }

    HRESULT hr = result.get();

    if (FAILED(hr))
        stop();

    return hr;
}

void WASAPIDevice::stop()
{
    if (stopEvent)
        SetEvent(stopEvent);

    if (audioThread.joinable())
        audioThread.join();

    if (stopEvent)
    {
        CloseHandle(stopEvent);
        stopEvent = nullptr;
    }
}

HRESULT WASAPIDevice::lastError() const noexcept
{
    return error.load();
}

bool WASAPIDevice::isRunning() const noexcept
{
    return !threadExited.load(std::memory_order_acquire);
}

void WASAPIDevice::audioLoop(
    RenderCallback callback,
    PrepareCallback prepareCallback,
    void *userData,
    std::promise<HRESULT> ready)
{
    HRESULT hr = S_OK;
    bool initialized = false;

    try
    {
        // 1. 初始化 COM
        check(CoInitializeEx(
            nullptr,
            COINIT_MULTITHREADED));

        ComScope comScope;

        // 2. 创建音频事件
        std::unique_ptr<void, HandleDeleter> audioEvent(
            CreateEvent(nullptr, FALSE, FALSE, nullptr));

        if (!audioEvent)
            throw HRESULT_FROM_WIN32(GetLastError());

        // 3. 创建设备枚举器
        IMMDeviceEnumerator *rawEnumerator = nullptr;

        check(CoCreateInstance(
            CLSID_MMDeviceEnumerator,
            nullptr,
            CLSCTX_ALL,
            IID_IMMDeviceEnumerator,
            reinterpret_cast<void **>(&rawEnumerator)));

        ComPtr<IMMDeviceEnumerator> enumerator(
            rawEnumerator);

        // 4. 获取默认播放设备
        IMMDevice *rawDevice = nullptr;

        check(enumerator->GetDefaultAudioEndpoint(
            eRender,
            eConsole,
            &rawDevice));

        ComPtr<IMMDevice> device(rawDevice);

        // 5. 激活 AudioClient
        IAudioClient *rawClient = nullptr;

        check(device->Activate(
            IID_IAudioClient,
            CLSCTX_ALL,
            nullptr,
            reinterpret_cast<void **>(&rawClient)));

        ComPtr<IAudioClient> audioClient(rawClient);

        // 6. 获取设备混音格式
        WAVEFORMATEX *rawFormat = nullptr;

        check(audioClient->GetMixFormat(&rawFormat));

        std::unique_ptr<WAVEFORMATEX, FormatDeleter>
            format(rawFormat);

        const uint32_t sampleRate = format->nSamplesPerSec;
        const uint32_t channels = format->nChannels;

        // IEEE Float 格式的 SubFormat GUID
        constexpr GUID floatSubtype = {
            0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};

        bool isFloat =
            format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;

        if (format->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
            format->cbSize >= 22)
        {
            auto *ext =
                reinterpret_cast<WAVEFORMATEXTENSIBLE *>(
                    format.get());

            isFloat = IsEqualGUID(
                ext->SubFormat,
                floatSubtype);
        }

        if (!isFloat ||
            format->wBitsPerSample != 32 ||
            channels == 0 ||
            sampleRate == 0 ||
            format->nBlockAlign != channels * sizeof(float))
        {
            throw AUDCLNT_E_UNSUPPORTED_FORMAT;
        }

        // 7. 初始化共享模式音频流
        check(audioClient->Initialize(
            AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
            0,
            0,
            format.get(),
            nullptr));

        check(audioClient->SetEventHandle(
            audioEvent.get()));

        // 8. 获取缓冲区容量
        UINT32 bufferFrames = 0;

        check(audioClient->GetBufferSize(
            &bufferFrames));

        if (prepareCallback)
        {
            check(prepareCallback(
                sampleRate,
                channels,
                bufferFrames,
                userData));
        }

        // 9. 获取 RenderClient
        IAudioRenderClient *rawRenderer = nullptr;

        check(audioClient->GetService(
            IID_IAudioRenderClient,
            reinterpret_cast<void **>(&rawRenderer)));

        ComPtr<IAudioRenderClient> renderClient(
            rawRenderer);

        // 10. 预填充静音缓冲区
        BYTE *data = nullptr;

        check(renderClient->GetBuffer(
            bufferFrames,
            &data));

        check(renderClient->ReleaseBuffer(
            bufferFrames,
            AUDCLNT_BUFFERFLAGS_SILENT));

        // 11. 开始播放
        check(audioClient->Start());

        struct StreamGuard
        {
            IAudioClient *client;

            ~StreamGuard()
            {
                client->Stop();
            }
        };

        StreamGuard streamGuard{audioClient.get()};

        ready.set_value(S_OK);
        initialized = true;

        HANDLE events[] = {
            stopEvent,
            audioEvent.get()};

        // 12. 实时音频循环
        while (true)
        {
            DWORD result = WaitForMultipleObjects(
                2, events, FALSE, INFINITE);

            // 收到停止事件
            if (result == WAIT_OBJECT_0)
                break;

            if (result == WAIT_FAILED)
                throw HRESULT_FROM_WIN32(GetLastError());

            if (result != WAIT_OBJECT_0 + 1)
                throw E_FAIL;

            // 获取尚未播放的帧数
            UINT32 padding = 0;

            check(audioClient->GetCurrentPadding(
                &padding));

            if (padding > bufferFrames)
                throw E_FAIL;

            UINT32 availableFrames =
                bufferFrames - padding;

            if (availableFrames == 0)
                continue;

            BYTE *buffer = nullptr;

            check(renderClient->GetBuffer(
                availableFrames,
                &buffer));

            float *output =
                reinterpret_cast<float *>(buffer);

            // 调用外部音频生成函数
            callback(
                output,
                availableFrames,
                channels,
                sampleRate,
                userData);

            // 提交音频数据
            check(renderClient->ReleaseBuffer(
                availableFrames,
                0));
        }
    }
    catch (HRESULT failure)
    {
        hr = failure;
    }
    catch (...)
    {
        hr = E_FAIL;
    }

    error.store(hr);
    threadExited.store(true, std::memory_order_release);

    if (!initialized)
        ready.set_value(hr);
}