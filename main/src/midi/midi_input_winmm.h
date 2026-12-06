#pragma once

#include "midi_event_queue.h"

#include <windows.h>
#include <mmsystem.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

struct MidiInputDeviceInfo
{
    UINT deviceIndex = 0;
    std::wstring name;
};

class MidiInputWinMM
{
public:
    using EventSink = bool (*)(const MidiEvent &, void *) noexcept;

    explicit MidiInputWinMM(MidiEventQueue<> &eventQueue) noexcept;
    MidiInputWinMM(EventSink sink, void *userData) noexcept;
    ~MidiInputWinMM();

    MidiInputWinMM(const MidiInputWinMM &) = delete;
    MidiInputWinMM &operator=(const MidiInputWinMM &) = delete;
    MidiInputWinMM(MidiInputWinMM &&) = delete;
    MidiInputWinMM &operator=(MidiInputWinMM &&) = delete;

    static std::vector<MidiInputDeviceInfo> enumerate();

    HRESULT open(UINT deviceIndex) noexcept;
    HRESULT start() noexcept;
    HRESULT stop() noexcept;
    HRESULT close() noexcept;

    std::uint32_t unsupportedMessageCount() const noexcept;
    std::uint32_t invalidMessageCount() const noexcept;

private:
    static void CALLBACK midiInputCallback(
        HMIDIIN input,
        UINT message,
        DWORD_PTR instance,
        DWORD_PTR parameter1,
        DWORD_PTR parameter2) noexcept;

    void handleShortMessage(DWORD_PTR packedMessage) noexcept;

    MidiEventQueue<> *eventQueue = nullptr;
    EventSink eventSink = nullptr;
    void *sinkUserData = nullptr;
    HMIDIIN handle = nullptr;
    std::atomic<std::uint32_t> unsupportedMessages{0};
    std::atomic<std::uint32_t> invalidMessages{0};
};
