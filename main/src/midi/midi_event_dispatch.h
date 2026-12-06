#pragma once

#include "midi_event.h"

class RealtimeSynth;

bool dispatchMidiEvent(
    RealtimeSynth &synth,
    const MidiEvent &event) noexcept;
