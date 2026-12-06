#include "midi_input_winmm.h"

#include "midi_event_decoder.h"

#include <exception>
#include <stdexcept>

namespace
{
    HRESULT midiResultToHresult(MMRESULT result) noexcept
    {
        return result == MMSYSERR_NOERROR
                   ? S_OK
                   : HRESULT_FROM_WIN32(static_cast<DWORD>(result));
    }
}

MidiInputWinMM::MidiInputWinMM(
    MidiEventQueue<> &queue) noexcept
    : eventQueue(&queue)
{
}

MidiInputWinMM::MidiInputWinMM(
    EventSink sink,
    void *userData) noexcept
    : eventSink(sink),
      sinkUserData(userData)
{
}

MidiInputWinMM::~MidiInputWinMM()
{
    if (FAILED(close()))
        std::terminate();
}

std::vector<MidiInputDeviceInfo> MidiInputWinMM::enumerate()
{
    const UINT deviceCount = midiInGetNumDevs();
    std::vector<MidiInputDeviceInfo> devices;
    devices.reserve(deviceCount);

    for (UINT deviceIndex = 0; deviceIndex < deviceCount; ++deviceIndex)
    {
        MIDIINCAPSW capabilities{};
        const MMRESULT result = midiInGetDevCapsW(
            deviceIndex,
            &capabilities,
            sizeof(capabilities));

        if (result != MMSYSERR_NOERROR)
            throw std::runtime_error(
                "Failed to query a Windows MIDI input device");

        devices.push_back({
            deviceIndex,
            capabilities.szPname});
    }

    return devices;
}

HRESULT MidiInputWinMM::open(UINT deviceIndex) noexcept
{
    if (handle)
        return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);

    const MMRESULT result = midiInOpen(
        &handle,
        deviceIndex,
        reinterpret_cast<DWORD_PTR>(&MidiInputWinMM::midiInputCallback),
        reinterpret_cast<DWORD_PTR>(this),
        CALLBACK_FUNCTION);

    if (result != MMSYSERR_NOERROR)
        handle = nullptr;

    return midiResultToHresult(result);
}

HRESULT MidiInputWinMM::start() noexcept
{
    if (!handle)
        return E_HANDLE;

    return midiResultToHresult(midiInStart(handle));
}

HRESULT MidiInputWinMM::stop() noexcept
{
    if (!handle)
        return S_OK;

    const MMRESULT stopResult = midiInStop(handle);
    const MMRESULT resetResult = midiInReset(handle);

    if (stopResult != MMSYSERR_NOERROR)
        return midiResultToHresult(stopResult);

    return midiResultToHresult(resetResult);
}

HRESULT MidiInputWinMM::close() noexcept
{
    if (!handle)
        return S_OK;

    const HRESULT stopResult = stop();
    const MMRESULT closeResult = midiInClose(handle);
    if (closeResult == MMSYSERR_NOERROR)
        handle = nullptr;

    if (FAILED(stopResult))
        return stopResult;

    return midiResultToHresult(closeResult);
}

std::uint32_t MidiInputWinMM::unsupportedMessageCount() const noexcept
{
    return unsupportedMessages.load(std::memory_order_relaxed);
}

std::uint32_t MidiInputWinMM::invalidMessageCount() const noexcept
{
    return invalidMessages.load(std::memory_order_relaxed);
}

void CALLBACK MidiInputWinMM::midiInputCallback(
    HMIDIIN,
    UINT message,
    DWORD_PTR instance,
    DWORD_PTR parameter1,
    DWORD_PTR) noexcept
{
    if (message != MIM_DATA || instance == 0)
        return;

    auto *self = reinterpret_cast<MidiInputWinMM *>(instance);
    self->handleShortMessage(parameter1);
}

void MidiInputWinMM::handleShortMessage(
    DWORD_PTR packedMessage) noexcept
{
    MidiEvent event;
    switch (decodeMidiShortMessage(
        static_cast<std::uint32_t>(packedMessage),
        event))
    {
    case MidiDecodeResult::Event:
        if (eventSink)
            eventSink(event, sinkUserData);
        else if (eventQueue)
            eventQueue->tryPush(event);
        break;

    case MidiDecodeResult::Unsupported:
        unsupportedMessages.fetch_add(
            1,
            std::memory_order_relaxed);
        break;

    case MidiDecodeResult::Invalid:
        invalidMessages.fetch_add(
            1,
            std::memory_order_relaxed);
        break;
    }
}
