#pragma once

#include <cstdint>

enum class MidiEventType : uint8_t
{
    NoteOn,
    NoteOff,
    AllNotesOff,
    AllSoundOff,
    ControlChange
};

struct MidiEvent
{
    MidiEventType type = MidiEventType::NoteOff;

    uint8_t note = 0;
    uint8_t channel = 0;

    float velocity = 0.0f;
};