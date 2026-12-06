#include "midi_event_dispatch.h"

#include "synth/realtime_synth.h"

bool dispatchMidiEvent(
    RealtimeSynth &synth,
    const MidiEvent &event) noexcept
{
    switch (event.type)
    {
    case MidiEventType::NoteOn:
        return synth.noteOn(
            event.note,
            event.velocity,
            event.channel);

    case MidiEventType::NoteOff:
        synth.noteOff(event.note, event.channel);
        return true;

    case MidiEventType::AllNotesOff:
        if (event.channel == 0xFFU)
            synth.allNotesOff();
        else
            synth.allNotesOff(event.channel);
        return true;

    case MidiEventType::AllSoundOff:
        if (event.channel == 0xFFU)
            synth.allSoundOff();
        else
            synth.allSoundOff(event.channel);
        return true;

    case MidiEventType::ControlChange:
        return event.note == 74 &&
               synth.setFilterCutoffFromMidiCC(
                   event.channel,
                   event.velocity);
    }

    return false;
}
