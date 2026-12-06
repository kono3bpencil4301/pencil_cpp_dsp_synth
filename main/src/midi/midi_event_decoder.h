#pragma once

#include "midi_event.h"

#include <cstdint>

enum class MidiDecodeResult : std::uint8_t
{
    Event,
    Unsupported,
    Invalid
};

inline MidiDecodeResult decodeMidiShortMessage(
    std::uint32_t packedMessage,
    MidiEvent &event) noexcept
{
    const auto status = static_cast<std::uint8_t>(
        packedMessage & 0xFFU);
    const auto data1 = static_cast<std::uint8_t>(
        (packedMessage >> 8) & 0xFFU);
    const auto data2 = static_cast<std::uint8_t>(
        (packedMessage >> 16) & 0xFFU);

    if (status < 0x80U || status >= 0xF0U)
        return MidiDecodeResult::Unsupported;

    const auto command = static_cast<std::uint8_t>(status & 0xF0U);
    const auto channel = static_cast<std::uint8_t>(status & 0x0FU);

    if (data1 > 0x7FU || data2 > 0x7FU)
        return MidiDecodeResult::Invalid;

    switch (command)
    {
    case 0x80U:
        event = {
            MidiEventType::NoteOff,
            data1,
            channel,
            static_cast<float>(data2) / 127.0f};
        return MidiDecodeResult::Event;

    case 0x90U:
        event = {
            data2 == 0 ? MidiEventType::NoteOff : MidiEventType::NoteOn,
            data1,
            channel,
            static_cast<float>(data2) / 127.0f};
        return MidiDecodeResult::Event;

    case 0xB0U:
        if (data1 == 120U || data1 == 123U)
        {
            event = {
                data1 == 120U
                    ? MidiEventType::AllSoundOff
                    : MidiEventType::AllNotesOff,
                0,
                channel,
                0.0f};
            return MidiDecodeResult::Event;
        }
        if (data1 == 74U)
        {
            event = {
                MidiEventType::ControlChange,
                data1,
                channel,
                static_cast<float>(data2) / 127.0f};
            return MidiDecodeResult::Event;
        }
        return MidiDecodeResult::Unsupported;

    default:
        return MidiDecodeResult::Unsupported;
    }
}
