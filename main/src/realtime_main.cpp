#include "audio/wasapi_device.h"
#include "midi/midi_event_dispatch.h"
#include "midi/midi_event_queue.h"
#include "midi/midi_file_reader.h"
#include "midi/midi_input_winmm.h"
#include "midi/midi_sequencer.h"
#include "synth/realtime_synth.h"

#include <chrono>
#include <cstdint>
#include <exception>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <thread>

namespace
{
    enum class Mode
    {
        Demo,
        File,
        Live
    };

    struct AudioState
    {
        explicit AudioState(Mode playbackMode)
            : mode(playbackMode)
        {
        }

        Mode mode;
        RealtimeSynth synth{8};
        miniaudiodsp::MidiSequence sequence;
        miniaudiodsp::MidiSequencer sequencer;
        MidiEventQueue<> liveEvents;
        std::uint32_t consumerGeneration = 0;
        std::uint32_t sampleRate = 0;
        std::uint32_t channels = 0;
        std::uint32_t bufferFrames = 0;
        std::atomic<std::uint32_t> rejectedNotes{0};
        std::atomic<bool> renderError{false};
        std::string prepareError;
    };

    void printUsage()
    {
        std::cout
            << "Usage:\n"
            << "  realtime_synth --help\n"
            << "  realtime_synth --demo\n"
            << "  realtime_synth --list-midi\n"
            << "  realtime_synth --file <path.mid>\n"
            << "  realtime_synth --live <device-index>\n";
    }

    miniaudiodsp::MidiSequence makeDemoSequence()
    {
        miniaudiodsp::MidiSequence sequence;
        sequence.format = 0;
        sequence.ticksPerQuarter = 480;
        sequence.tracks.emplace_back();

        auto &events = sequence.tracks.front().events;
        for (const std::uint8_t note : {60, 64, 67})
        {
            events.push_back({
                0,
                0,
                miniaudiodsp::MidiEventType::NoteOn,
                0,
                note,
                102});
            events.push_back({
                960,
                0,
                miniaudiodsp::MidiEventType::NoteOff,
                0,
                note,
                0});
        }
        sequence.tracks.front().endTick = 960;
        return sequence;
    }

    HRESULT prepareAudio(
        std::uint32_t sampleRate,
        std::uint32_t channels,
        std::uint32_t bufferFrames,
        void *userData)
    {
        auto &state = *static_cast<AudioState *>(userData);
        state.sampleRate = sampleRate;
        state.channels = channels;
        state.bufferFrames = bufferFrames;

        try
        {
            state.synth.prepare(sampleRate, channels);
            if (state.mode != Mode::Live)
            {
                state.sequencer.prepare(
                    state.sequence,
                    sampleRate,
                    bufferFrames);
            }
            return S_OK;
        }
        catch (const std::exception &error)
        {
            state.prepareError = error.what();
            return E_FAIL;
        }
        catch (...)
        {
            state.prepareError = "Unknown audio preparation failure";
            return E_FAIL;
        }
    }

    void renderAudio(
        float *output,
        std::uint32_t frames,
        std::uint32_t channels,
        std::uint32_t,
        void *userData) noexcept
    {
        auto &state = *static_cast<AudioState *>(userData);

        if (state.mode != Mode::Live)
        {
            state.sequencer.render(
                state.synth,
                output,
                frames,
                channels);
            if (state.sequencer.hasProcessingError())
                state.renderError.store(
                    true,
                    std::memory_order_release);
            return;
        }

        if (state.liveEvents.synchronizeAfterOverflow(
                state.consumerGeneration))
        {
            state.synth.allSoundOff();
        }

        constexpr std::size_t maxEventsPerCallback = 256;
        std::size_t processedEvents = 0;
        QueuedMidiEvent queuedEvent;
        while (processedEvents < maxEventsPerCallback &&
               state.liveEvents.tryPop(queuedEvent))
        {
            ++processedEvents;
            if (!state.liveEvents.isCurrent(
                    queuedEvent,
                    state.consumerGeneration))
            {
                continue;
            }

            if (!dispatchMidiEvent(state.synth, queuedEvent.event) &&
                queuedEvent.event.type == MidiEventType::NoteOn)
            {
                state.rejectedNotes.fetch_add(
                    1,
                    std::memory_order_relaxed);
            }
        }

        state.synth.renderBlock(output, frames);
    }

    std::uint32_t parseDeviceIndex(const std::string &text)
    {
        std::size_t consumed = 0;
        const unsigned long parsed = std::stoul(text, &consumed);
        if (consumed != text.size() ||
            parsed > std::numeric_limits<UINT>::max())
        {
            throw std::invalid_argument("Invalid MIDI device index");
        }
        return static_cast<std::uint32_t>(parsed);
    }

    bool listMidiDevices()
    {
        const auto devices = MidiInputWinMM::enumerate();
        if (devices.empty())
        {
            std::cout << "No MIDI input devices found.\n";
            return true;
        }

        for (const auto &device : devices)
        {
            std::wcout << L'[' << device.deviceIndex << L"] "
                       << device.name << L'\n';
        }
        return true;
    }

    bool waitForSequence(
        AudioState &state,
        WASAPIDevice &device)
    {
        while (!state.sequencer.isFinished() &&
               !state.renderError.load(std::memory_order_acquire))
        {
            std::this_thread::sleep_for(
                std::chrono::milliseconds(10));
        }

        if (state.renderError.load(std::memory_order_acquire))
        {
            device.stop();
            std::cerr << "MIDI playback stopped: callback exceeded its "
                         "prepared bounds.\n";
            return false;
        }

        const auto drainMilliseconds =
            static_cast<std::uint64_t>(
                (1000.0 * state.bufferFrames) / state.sampleRate) +
            20;
        std::this_thread::sleep_for(
            std::chrono::milliseconds(drainMilliseconds));
        device.stop();
        return true;
    }
}

int main(int argc, char **argv)
{
    try
    {
        if (argc == 2 && std::string(argv[1]) == "--help")
        {
            printUsage();
            return 0;
        }

        if (argc == 2 && std::string(argv[1]) == "--list-midi")
            return listMidiDevices() ? 0 : 1;

        Mode mode;
        std::uint32_t midiDeviceIndex = 0;
        if (argc == 2 && std::string(argv[1]) == "--demo")
        {
            mode = Mode::Demo;
        }
        else if (argc == 3 && std::string(argv[1]) == "--file")
        {
            mode = Mode::File;
        }
        else if (argc == 3 && std::string(argv[1]) == "--live")
        {
            mode = Mode::Live;
            midiDeviceIndex = parseDeviceIndex(argv[2]);
        }
        else
        {
            printUsage();
            return argc == 1 ? 0 : 2;
        }

        AudioState state(mode);
        if (mode == Mode::Demo)
            state.sequence = makeDemoSequence();
        else if (mode == Mode::File)
            state.sequence = miniaudiodsp::MidiFileReader::load(argv[2]);

        WASAPIDevice device;
        const HRESULT startResult = device.start(
            renderAudio,
            &state,
            prepareAudio);

        if (FAILED(startResult))
        {
            std::cerr << "Failed to start WASAPI audio: 0x"
                      << std::hex
                      << static_cast<unsigned long>(startResult)
                      << std::dec;
            if (!state.prepareError.empty())
                std::cerr << " (" << state.prepareError << ')';
            std::cerr << '\n';
            return 1;
        }

        if (mode == Mode::Live)
        {
            MidiInputWinMM midiInput(state.liveEvents);
            HRESULT result = midiInput.open(midiDeviceIndex);
            if (SUCCEEDED(result))
                result = midiInput.start();

            if (FAILED(result))
            {
                midiInput.close();
                device.stop();
                std::cerr << "Failed to start MIDI input: 0x"
                          << std::hex
                          << static_cast<unsigned long>(result)
                          << std::dec << '\n';
                return 1;
            }

            std::cout << "MIDI input active. Press Enter to stop.\n";
            std::string line;
            std::getline(std::cin, line);

            const HRESULT midiStopResult = midiInput.stop();
            const HRESULT midiCloseResult = midiInput.close();
            device.stop();

            std::cout << "Rejected notes: "
                      << state.rejectedNotes.load(
                             std::memory_order_relaxed)
                      << "\nQueue overflows: "
                      << state.liveEvents.getOverflowCount()
                      << "\nUnsupported MIDI messages: "
                      << midiInput.unsupportedMessageCount()
                      << "\nInvalid MIDI messages: "
                      << midiInput.invalidMessageCount()
                      << '\n';

            if (FAILED(midiStopResult) || FAILED(midiCloseResult) ||
                FAILED(device.lastError()))
            {
                return 1;
            }
            return 0;
        }

        const bool played = waitForSequence(state, device);
        std::cout << "Rejected notes: "
                  << state.sequencer.rejectedNotes() << '\n';
        return played && SUCCEEDED(device.lastError()) ? 0 : 1;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
