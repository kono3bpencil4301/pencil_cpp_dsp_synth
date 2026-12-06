#pragma once

#include "dsp/parameter_smoother.h"
#include "voice.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

enum class VoiceAllocationPolicy : std::uint8_t
{
    RejectNew,
    StealOldest,
    PreferReleased
};

class voice_manager
{
private:
    static constexpr std::size_t kMidiChannels = 16;
    static constexpr std::size_t kMidiNotes = 128;
    static constexpr std::size_t kNoteKeys = kMidiChannels * kMidiNotes;
    static constexpr std::size_t kNoteTicketCapacity = 4096;
    static constexpr std::uint32_t kNoTicket =
        std::numeric_limits<std::uint32_t>::max();
    static constexpr int kMaxVoices = 64;

    struct NoteTicket
    {
        std::uint64_t noteInstanceId = 0;
        std::uint32_t next = kNoTicket;
    };

    struct NoteKeyState
    {
        std::uint32_t head = kNoTicket;
        std::uint32_t tail = kNoTicket;
        std::uint32_t overflowCount = 0;
    };

    WavetableBank wavetableBank;
    std::vector<Voice> voices;
    const float sampleRate;
    float masterGain = 1.0f;
    OscillatorType wavetableType = OscillatorType::Sine;
    VoiceAllocationPolicy allocationPolicy =
        VoiceAllocationPolicy::RejectNew;
    ParameterSmoother filterCutoffSmoother;
    std::array<NoteTicket, kNoteTicketCapacity> noteTickets{};
    std::array<NoteKeyState, kNoteKeys> noteKeys{};
    std::uint32_t freeTicketHead = 0;
    std::uint64_t nextNoteInstanceId = 1;
    std::uint64_t voiceStealingCount = 0;

public:
    explicit voice_manager(
        int numVoices = 8,
        float sampleRate = 44100.0f,
        VoiceAllocationPolicy allocationPolicy =
            VoiceAllocationPolicy::RejectNew,
        float smoothingTimeSeconds = 0.01f)
        : wavetableBank(sampleRate),
          sampleRate(sampleRate),
          allocationPolicy(allocationPolicy)
    {
        filterCutoffSmoother.prepare(sampleRate, smoothingTimeSeconds);
        filterCutoffSmoother.reset(2000.0f);
        initializeNoteTickets();
        initVoices(numVoices);
    }

    voice_manager(const voice_manager &) = delete;
    voice_manager &operator=(const voice_manager &) = delete;
    voice_manager(voice_manager &&) = delete;
    voice_manager &operator=(voice_manager &&) = delete;

    void setADSRAll(
        float attackTime,
        float decayTime,
        float sustainLevel,
        float releaseTime)
    {
        for (auto &voice : voices)
            voice.setADSRAll(
                attackTime, decayTime, sustainLevel, releaseTime);
    }

    void setCurveTypeAll(CurveType type)
    {
        for (auto &voice : voices)
            voice.setCurveType(type);
    }

    void setWavetable(OscillatorType type)
    {
        wavetableType = type;
        for (auto &voice : voices)
            voice.setWavetable(type);
    }

    void setVoiceFilter(
        bool enabled,
        float amount,
        float cutoff,
        float resonance,
        IIRDesigner::BiquadType type,
        CurveType curveType,
        float attack,
        float decay,
        float sustain,
        float release)
    {
        for (auto &voice : voices)
        {
            voice.setVoiceFilter(
                enabled,
                amount,
                cutoff,
                resonance,
                type,
                curveType,
                attack,
                decay,
                sustain,
                release);
        }
        filterCutoffSmoother.reset(cutoff);
    }

    bool setFilterCutoffTarget(float cutoff) noexcept
    {
        if (!std::isfinite(cutoff) ||
            cutoff < 20.0f ||
            cutoff >= sampleRate * 0.49f)
        {
            return false;
        }
        filterCutoffSmoother.setTarget(cutoff);
        return true;
    }

    void setAllocationPolicy(VoiceAllocationPolicy policy)
    {
        switch (policy)
        {
        case VoiceAllocationPolicy::RejectNew:
        case VoiceAllocationPolicy::StealOldest:
        case VoiceAllocationPolicy::PreferReleased:
            allocationPolicy = policy;
            return;
        }
        throw std::invalid_argument("Invalid voice allocation policy");
    }

    VoiceAllocationPolicy getAllocationPolicy() const noexcept
    {
        return allocationPolicy;
    }

    void setMasterGain(float gain)
    {
        if (!std::isfinite(gain) || gain < 0.0f)
            throw std::invalid_argument(
                "masterGain must be non-negative and finite");

        masterGain = gain;
    }

    std::size_t getVoiceCount() const noexcept
    {
        return voices.size();
    }

    std::uint64_t getVoiceStealingCount() const noexcept
    {
        return voiceStealingCount;
    }

    bool noteOn(int note, float velocity, std::uint8_t channel)
    {
        if (note < 0 || note >= static_cast<int>(kMidiNotes) ||
            channel >= kMidiChannels ||
            !std::isfinite(velocity))
        {
            return false;
        }

        std::uint32_t ticketIndex = kNoTicket;
        const std::size_t keyIndex =
            static_cast<std::size_t>(channel) * kMidiNotes +
            static_cast<std::size_t>(note);
        if (!reserveNoteTicket(keyIndex, ticketIndex))
            return false;

        if (!wavetableBank.tryGet(wavetableType, note))
            return false;

        Voice *target = findInactiveVoice();
        if (!target)
            target = findStealCandidate();
        if (!target)
            return false;

        if (target->isActive())
        {
            target->allSoundOff();
            ++voiceStealingCount;
        }

        std::uint64_t noteInstanceId = nextNoteInstanceId++;
        if (noteInstanceId == 0)
            noteInstanceId = nextNoteInstanceId++;

        if (!target->noteOn(
                note,
                velocity,
                channel,
                noteInstanceId))
        {
            return false;
        }
        noteTickets[ticketIndex].noteInstanceId = noteInstanceId;
        return true;
    }

    void noteOff(int note, std::uint8_t channel) noexcept
    {
        if (note < 0 || note >= static_cast<int>(kMidiNotes) ||
            channel >= kMidiChannels)
        {
            return;
        }

        const std::size_t keyIndex =
            static_cast<std::size_t>(channel) * kMidiNotes +
            static_cast<std::size_t>(note);
        auto &key = noteKeys[keyIndex];
        if (key.head == kNoTicket)
        {
            if (key.overflowCount > 0)
                --key.overflowCount;
            return;
        }

        const std::uint32_t ticketIndex = key.head;
        auto &ticket = noteTickets[ticketIndex];
        key.head = ticket.next;
        if (key.head == kNoTicket)
            key.tail = kNoTicket;

        const std::uint64_t noteInstanceId = ticket.noteInstanceId;
        ticket.noteInstanceId = 0;
        ticket.next = freeTicketHead;
        freeTicketHead = ticketIndex;

        if (noteInstanceId == 0)
            return;

        for (auto &voice : voices)
        {
            if (voice.isActive() &&
                voice.getNoteInstanceId() == noteInstanceId)
            {
                voice.noteOff();
                return;
            }
        }
    }

    void allNotesOff() noexcept
    {
        for (auto &voice : voices)
            voice.noteOff();
    }

    void allNotesOff(std::uint8_t channel) noexcept
    {
        for (auto &voice : voices)
        {
            if (voice.matchesChannel(channel))
                voice.noteOff();
        }
    }

    void allSoundOff() noexcept
    {
        for (auto &voice : voices)
            voice.allSoundOff();
    }

    void allSoundOff(std::uint8_t channel) noexcept
    {
        for (auto &voice : voices)
        {
            if (voice.matchesChannel(channel))
                voice.allSoundOff();
        }
    }

    void resetNoteTracking() noexcept
    {
        for (auto &key : noteKeys)
            key = NoteKeyState{};
        initializeNoteTickets();
    }

    std::size_t getActiveVoiceCount() const noexcept
    {
        return static_cast<std::size_t>(
            std::count_if(
                voices.begin(),
                voices.end(),
                [](const Voice &voice)
                {
                    return voice.isActive();
                }));
    }

    double processUnclipped() noexcept
    {
        const float cutoff = filterCutoffSmoother.process();
        double output = 0.0;
        for (auto &voice : voices)
        {
            voice.setFilterCutoff(cutoff);
            output += voice.process();
        }
        return output;
    }

    double process() noexcept
    {
        return std::clamp(
            processUnclipped() * static_cast<double>(masterGain),
            -1.0,
            1.0);
    }

private:
    void initializeNoteTickets() noexcept
    {
        for (std::size_t i = 0; i < noteTickets.size(); ++i)
        {
            noteTickets[i].noteInstanceId = 0;
            noteTickets[i].next =
                i + 1 < noteTickets.size()
                    ? static_cast<std::uint32_t>(i + 1)
                    : kNoTicket;
        }
        freeTicketHead = noteTickets.empty()
                             ? kNoTicket
                             : 0;
    }

    bool reserveNoteTicket(
        std::size_t keyIndex,
        std::uint32_t &ticketIndex) noexcept
    {
        auto &key = noteKeys[keyIndex];
        if (key.overflowCount > 0 || freeTicketHead == kNoTicket)
        {
            if (key.overflowCount < std::numeric_limits<std::uint32_t>::max())
                ++key.overflowCount;
            return false;
        }

        ticketIndex = freeTicketHead;
        auto &ticket = noteTickets[ticketIndex];
        freeTicketHead = ticket.next;
        ticket.next = kNoTicket;
        ticket.noteInstanceId = 0;

        if (key.tail == kNoTicket)
            key.head = ticketIndex;
        else
            noteTickets[key.tail].next = ticketIndex;
        key.tail = ticketIndex;
        return true;
    }

    Voice *findInactiveVoice() noexcept
    {
        for (auto &voice : voices)
        {
            if (!voice.isActive())
                return &voice;
        }
        return nullptr;
    }

    Voice *findStealCandidate() noexcept
    {
        if (allocationPolicy == VoiceAllocationPolicy::RejectNew)
            return nullptr;

        Voice *oldestReleased = nullptr;
        Voice *oldestAny = nullptr;
        for (auto &voice : voices)
        {
            if (!voice.isActive())
                continue;

            if (!oldestAny ||
                voice.getNoteInstanceId() <
                    oldestAny->getNoteInstanceId())
            {
                oldestAny = &voice;
            }
            if (voice.getStage() == EnvelopeADSR::Stage::Release &&
                (!oldestReleased ||
                 voice.getNoteInstanceId() <
                     oldestReleased->getNoteInstanceId()))
            {
                oldestReleased = &voice;
            }
        }

        if (allocationPolicy == VoiceAllocationPolicy::PreferReleased &&
            oldestReleased)
        {
            return oldestReleased;
        }
        return oldestAny;
    }

    void initVoices(int numVoices)
    {
        if (numVoices < 0 || numVoices > kMaxVoices)
            throw std::invalid_argument(
                "numVoices must be between 0 and 64");

        voices.reserve(static_cast<std::size_t>(numVoices));
        for (int i = 0; i < numVoices; ++i)
        {
            voices.emplace_back();
            voices.back().setSampleRate(sampleRate);
            voices.back().setWavetableBank(wavetableBank);
            voices.back().setWavetable(wavetableType);
        }
    }
};
