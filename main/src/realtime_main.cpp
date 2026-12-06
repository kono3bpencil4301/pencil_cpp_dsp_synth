#include "audio/wasapi_device.h"
#include "config/config_manager.h"
#include "config/preset_loader.h"
#include "engine/audio_engine.h"
#include "midi/midi_input_winmm.h"

#include <conio.h>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace
{
    enum class Mode
    {
        Demo,
        File,
        Live,
        ListMidi
    };

    struct Options
    {
        Mode mode = Mode::Demo;
        std::string midiPath;
        std::string midiConfigPath;
        std::string presetPath;
        std::uint32_t midiDeviceIndex = 0;
        std::uint32_t polyphony = 0;
        float gain = 0.0f;
        std::uint8_t cc74Channel = 0;
        VoiceAllocationPolicy voicePolicy =
            VoiceAllocationPolicy::RejectNew;
        bool showStats = false;
        bool interactive = false;
        bool strictMidi = false;
        bool hasGain = false;
        bool hasMode = false;
    };

    struct HostState
    {
        AudioEngine engine;
        std::string prepareError;
    };

    void printUsage()
    {
        std::cout
            << "Usage:\n"
            << "  realtime_synth --help\n"
            << "  realtime_synth --demo [options]\n"
            << "  realtime_synth --list-midi\n"
            << "  realtime_synth --file <path.mid> [options]\n"
            << "  realtime_synth --midi-config <path.json> [options]\n"
            << "  realtime_synth --live <device-index> [options]\n"
            << "Options:\n"
            << "  --preset <path.json>       Load a realtime synth preset\n"
            << "  --polyphony <1..64>        Override preset polyphony\n"
            << "  --gain <0..4>              Override preset master gain\n"
            << "  --voice-policy <reject|oldest|released>\n"
            << "  --cc74-channel <0..15>     MIDI channel mapped to filter cutoff\n"
            << "  --strict-midi              Reject swapped track-count/PPQ recovery\n"
            << "  --stats                    Print realtime engine statistics\n"
            << "  --interactive              Enable live-mode console commands\n"
            << "Interactive commands: gain <value>, cutoff <Hz>, pause, resume, "
               "panic, quit\n";
    }

    std::uint32_t parseUnsigned(
        const std::string &text,
        const char *description,
        std::uint32_t maximum)
    {
        std::size_t consumed = 0;
        const unsigned long parsed = std::stoul(text, &consumed);
        if (consumed != text.size() || parsed > maximum)
            throw std::invalid_argument(
                std::string("Invalid ") + description);
        return static_cast<std::uint32_t>(parsed);
    }

    float parseFloat(const std::string &text, const char *description)
    {
        std::size_t consumed = 0;
        const float parsed = std::stof(text, &consumed);
        if (consumed != text.size() || !std::isfinite(parsed))
            throw std::invalid_argument(
                std::string("Invalid ") + description);
        return parsed;
    }

    Options parseOptions(int argc, char **argv)
    {
        Options options;
        for (int i = 1; i < argc; ++i)
        {
            const std::string argument(argv[i]);
            const auto requireValue = [&](const char *name) -> std::string
            {
                if (i + 1 >= argc)
                    throw std::invalid_argument(
                        std::string("Missing value for ") + name);
                return argv[++i];
            };

            if (argument == "--help")
            {
                printUsage();
                std::exit(0);
            }
            if (argument == "--demo")
            {
                if (options.hasMode)
                    throw std::invalid_argument("Select only one playback mode");
                options.mode = Mode::Demo;
                options.hasMode = true;
            }
            else if (argument == "--file")
            {
                if (options.hasMode)
                    throw std::invalid_argument("Select only one playback mode");
                options.mode = Mode::File;
                options.midiPath = requireValue("--file");
                options.hasMode = true;
            }
            else if (argument == "--midi-config")
            {
                if (options.hasMode)
                    throw std::invalid_argument("Select only one playback mode");
                options.mode = Mode::File;
                options.midiConfigPath = requireValue("--midi-config");
                options.hasMode = true;
            }
            else if (argument == "--live")
            {
                if (options.hasMode)
                    throw std::invalid_argument("Select only one playback mode");
                options.mode = Mode::Live;
                options.midiDeviceIndex = parseUnsigned(
                    requireValue("--live"),
                    "MIDI device index",
                    std::numeric_limits<std::uint32_t>::max());
                options.hasMode = true;
            }
            else if (argument == "--list-midi")
            {
                if (options.hasMode)
                    throw std::invalid_argument("Select only one playback mode");
                options.mode = Mode::ListMidi;
                options.hasMode = true;
            }
            else if (argument == "--preset")
                options.presetPath = requireValue("--preset");
            else if (argument == "--polyphony")
            {
                options.polyphony = parseUnsigned(
                    requireValue("--polyphony"),
                    "polyphony",
                    64);
                if (options.polyphony == 0)
                    throw std::invalid_argument(
                        "Polyphony must be between 1 and 64");
            }
            else if (argument == "--gain")
            {
                options.gain =
                    parseFloat(requireValue("--gain"), "master gain");
                options.hasGain = true;
            }
            else if (argument == "--cc74-channel")
            {
                options.cc74Channel = static_cast<std::uint8_t>(
                    parseUnsigned(
                        requireValue("--cc74-channel"),
                        "CC74 channel",
                        15));
            }
            else if (argument == "--voice-policy")
            {
                const std::string policy =
                    requireValue("--voice-policy");
                if (policy == "reject")
                    options.voicePolicy =
                        VoiceAllocationPolicy::RejectNew;
                else if (policy == "oldest")
                    options.voicePolicy =
                        VoiceAllocationPolicy::StealOldest;
                else if (policy == "released")
                    options.voicePolicy =
                        VoiceAllocationPolicy::PreferReleased;
                else
                    throw std::invalid_argument(
                        "Voice policy must be reject, oldest, or released");
            }
            else if (argument == "--stats")
                options.showStats = true;
            else if (argument == "--strict-midi")
                options.strictMidi = true;
            else if (argument == "--interactive")
                options.interactive = true;
            else
                throw std::invalid_argument(
                    "Unknown argument: " + argument);
        }
        if (!options.hasMode)
            throw std::invalid_argument("A playback mode is required");
        if (options.interactive && options.mode != Mode::Live)
            throw std::invalid_argument(
                "--interactive is only available in live mode");
        if (options.strictMidi && options.mode != Mode::File)
            throw std::invalid_argument(
                "--strict-midi is only available with --file or --midi-config");
        return options;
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
        auto &state = *static_cast<HostState *>(userData);
        try
        {
            state.engine.prepare(sampleRate, channels, bufferFrames);
            return S_OK;
        }
        catch (const std::exception &error)
        {
            state.prepareError = error.what();
            return E_FAIL;
        }
        catch (...)
        {
            state.prepareError = "Unknown engine preparation failure";
            return E_FAIL;
        }
    }

    void renderAudio(
        float *output,
        std::uint32_t frames,
        std::uint32_t,
        std::uint32_t,
        void *userData) noexcept
    {
        static_cast<HostState *>(userData)->engine.renderBlock(
            output,
            frames);
    }

    bool postMidiEvent(const MidiEvent &event, void *userData) noexcept
    {
        return static_cast<AudioEngine *>(userData)->postMidiEvent(event);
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

    void printStats(const EngineStats &stats)
    {
        std::cout
            << "Rendered frames: " << stats.renderedFrames
            << "\nCallbacks: " << stats.callbackCount
            << "\nActive voices: " << stats.activeVoices
            << "\nPeak active voices: " << stats.peakActiveVoices
            << "\nRejected notes: " << stats.rejectedNotes
            << "\nVoice steals: " << stats.voiceStealingCount
            << "\nMIDI queue overflows: " << stats.midiQueueOverflows
            << "\nCommand queue overflows: "
            << stats.commandQueueOverflows
            << "\nPeak render time: "
            << stats.peakRenderTimeNanoseconds << " ns"
            << "\nCallback budget overruns: "
            << stats.callbackBudgetOverruns
            << "\nDevice: " << stats.deviceSampleRate << " Hz, "
            << stats.deviceChannels << " channels, "
            << stats.deviceBufferFrames << " frames\n";
    }

    bool waitForSequence(
        HostState &host,
        WASAPIDevice &device)
    {
        while (host.engine.state() != EngineState::Finished)
        {
            if (host.engine.state() == EngineState::Error ||
                FAILED(device.lastError()) ||
                !device.isRunning())
            {
                device.stop();
                std::cerr
                    << "MIDI playback ended because the audio engine or "
                       "device stopped unexpectedly.\n";
                return false;
            }
            std::this_thread::sleep_for(
                std::chrono::milliseconds(10));
        }

        const auto stats = host.engine.getStats();
        if (stats.deviceSampleRate != 0)
        {
            const auto drainMilliseconds =
                static_cast<std::uint64_t>(
                    (1000.0 * stats.deviceBufferFrames) /
                    stats.deviceSampleRate) +
                20;
            std::this_thread::sleep_for(
                std::chrono::milliseconds(drainMilliseconds));
        }
        device.stop();
        return SUCCEEDED(device.lastError());
    }

    bool postConsoleCommand(
        const std::string &line,
        AudioEngine &engine,
        bool &quit)
    {
        if (line == "pause")
            return engine.postCommand(
                {EngineCommandType::Pause, 0.0f, 0xFFU});
        if (line == "resume")
            return engine.postCommand(
                {EngineCommandType::Resume, 0.0f, 0xFFU});
        if (line == "panic")
            return engine.postCommand(
                {EngineCommandType::AllSoundOff, 0.0f, 0xFFU});
        if (line == "quit")
        {
            quit = true;
            return engine.postCommand(
                {EngineCommandType::Stop, 0.0f, 0xFFU});
        }

        const auto separator = line.find(' ');
        if (separator == std::string::npos)
            return false;
        const std::string name = line.substr(0, separator);
        const float value = parseFloat(
            line.substr(separator + 1),
            "interactive value");
        if (name == "gain")
            return engine.postCommand(
                {EngineCommandType::SetMasterGain, value, 0xFFU});
        if (name == "cutoff")
            return engine.postCommand(
                {EngineCommandType::SetFilterCutoff, value, 0xFFU});
        return false;
    }

    bool runLiveMode(
        const Options &options,
        HostState &host,
        WASAPIDevice &device,
        MidiInputWinMM &midiInput)
    {
        std::cout << "MIDI input active. Press Ctrl+C to exit";
        if (options.interactive)
            std::cout << " or enter a runtime command";
        std::cout << ".\n";

        bool quit = false;
        std::string line;
        while (device.isRunning() &&
               host.engine.state() != EngineState::Error &&
               !quit)
        {
            if (options.interactive && _kbhit())
            {
                const int key = _getch();
                if (key == '\r' || key == '\n')
                {
                    std::cout << '\n';
                    try
                    {
                        if (!postConsoleCommand(line, host.engine, quit))
                            std::cerr << "Command rejected or queue full.\n";
                    }
                    catch (const std::exception &error)
                    {
                        std::cerr << error.what() << '\n';
                    }
                    line.clear();
                }
                else if (key == '\b')
                {
                    if (!line.empty())
                    {
                        line.pop_back();
                        std::cout << "\b \b";
                    }
                }
                else if (key >= 32 && key < 127)
                {
                    line.push_back(static_cast<char>(key));
                    std::cout << static_cast<char>(key);
                }
            }
            std::this_thread::sleep_for(
                std::chrono::milliseconds(10));
        }

        const bool deviceHealthy =
            SUCCEEDED(device.lastError()) &&
            host.engine.state() != EngineState::Error;
        const HRESULT midiStop = midiInput.stop();
        const HRESULT midiClose = midiInput.close();
        if (quit)
            device.stop();
        else if (!deviceHealthy)
            device.stop();
        return deviceHealthy &&
               SUCCEEDED(midiStop) &&
               SUCCEEDED(midiClose);
    }
}

int main(int argc, char **argv)
{
    try
    {
        const Options options = parseOptions(argc, argv);
        if (options.mode == Mode::ListMidi)
            return listMidiDevices() ? 0 : 1;

        SynthPreset preset = options.presetPath.empty()
                                 ? SynthPreset::defaults()
                                 : LoadSynthPreset(options.presetPath);
        if (options.hasGain)
            preset.masterGain = options.gain;
        preset.validate();

        EngineConfig config;
        config.preset = preset;
        config.voiceAllocationPolicy = options.voicePolicy;
        config.polyphonyOverride = options.polyphony;
        config.filterControllerChannel = options.cc74Channel;
        config.measureRenderTime = options.showStats;
        if (options.mode == Mode::Demo || options.mode == Mode::File)
            config.mode = EngineMode::Sequence;

        HostState host;
        host.engine.configure(config);
        if (options.mode == Mode::Demo)
            host.engine.setSequence(makeDemoSequence());
        else if (options.mode == Mode::File)
        {
            const auto midiPath = options.midiConfigPath.empty()
                                      ? std::filesystem::path(options.midiPath)
                                      : LoadConfiguredMidiPath(
                                            options.midiConfigPath);
            miniaudiodsp::MidiReadOptions readOptions;
            if (options.strictMidi)
            {
                readOptions.headerPolicy =
                    miniaudiodsp::MidiHeaderPolicy::Strict;
            }
            auto sequence =
                miniaudiodsp::MidiFileReader::load(
                    midiPath,
                    readOptions);
            if (sequence.recoveredSwappedTrackCountAndPpq)
            {
                std::cerr
                    << "Warning: recovered a MIDI header with swapped "
                       "track-count and PPQ fields.\n";
            }
            host.engine.setSequence(std::move(sequence));
        }

        WASAPIDevice device;
        const HRESULT startResult = device.start(
            renderAudio,
            &host,
            prepareAudio);
        if (FAILED(startResult))
        {
            std::cerr << "Failed to start WASAPI audio: 0x"
                      << std::hex
                      << static_cast<unsigned long>(startResult)
                      << std::dec;
            if (!host.prepareError.empty())
                std::cerr << " (" << host.prepareError << ')';
            std::cerr << '\n';
            return 1;
        }

        if (!host.engine.postCommand(
                {EngineCommandType::Play, 0.0f, 0xFFU}))
        {
            device.stop();
            std::cerr << "Failed to enqueue the Play command.\n";
            return 1;
        }

        bool success = false;
        if (options.mode == Mode::Live)
        {
            MidiInputWinMM midiInput(&postMidiEvent, &host.engine);
            HRESULT result = midiInput.open(options.midiDeviceIndex);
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
            success = runLiveMode(
                options,
                host,
                device,
                midiInput);
        }
        else
        {
            success = waitForSequence(host, device);
        }

        if (options.showStats)
            printStats(host.engine.getStats());
        return success ? 0 : 1;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
