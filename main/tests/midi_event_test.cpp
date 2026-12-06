#include "midi/midi_event_decoder.h"
#include "midi/midi_event_queue.h"

#include <cassert>

namespace
{
    std::uint32_t shortMessage(
        std::uint8_t status,
        std::uint8_t data1,
        std::uint8_t data2)
    {
        return static_cast<std::uint32_t>(status) |
               (static_cast<std::uint32_t>(data1) << 8) |
               (static_cast<std::uint32_t>(data2) << 16);
    }
}

int main()
{
    MidiEvent event;
    assert(decodeMidiShortMessage(
               shortMessage(0x92, 60, 127),
               event) == MidiDecodeResult::Event);
    assert(event.type == MidiEventType::NoteOn);
    assert(event.note == 60);
    assert(event.channel == 2);
    assert(event.velocity == 1.0f);

    assert(decodeMidiShortMessage(
               shortMessage(0x92, 60, 0),
               event) == MidiDecodeResult::Event);
    assert(event.type == MidiEventType::NoteOff);

    assert(decodeMidiShortMessage(
               shortMessage(0xB4, 120, 0),
               event) == MidiDecodeResult::Event);
    assert(event.type == MidiEventType::AllSoundOff);
    assert(event.channel == 4);

    assert(decodeMidiShortMessage(
               shortMessage(0xB4, 123, 0),
               event) == MidiDecodeResult::Event);
    assert(event.type == MidiEventType::AllNotesOff);

    assert(decodeMidiShortMessage(
               shortMessage(0xB4, 74, 96),
               event) == MidiDecodeResult::Event);
    assert(event.type == MidiEventType::ControlChange);
    assert(event.note == 74);
    assert(event.channel == 4);
    assert(event.velocity == 96.0f / 127.0f);

    assert(decodeMidiShortMessage(
               shortMessage(0xE0, 0, 64),
               event) == MidiDecodeResult::Unsupported);
    assert(decodeMidiShortMessage(
               shortMessage(0x90, 0x80, 1),
               event) == MidiDecodeResult::Invalid);

    MidiEventQueue<4> queue;
    std::uint32_t consumerGeneration = 0;
    const MidiEvent noteOn{
        MidiEventType::NoteOn,
        60,
        0,
        0.75f};

    assert(queue.tryPush(noteOn));
    assert(queue.tryPush(noteOn));
    assert(queue.tryPush(noteOn));
    assert(!queue.tryPush(noteOn));
    assert(!queue.tryPush(noteOn));
    assert(queue.getOverflowCount() == 2);
    assert(queue.synchronizeAfterOverflow(consumerGeneration));
    assert(consumerGeneration == 2);

    QueuedMidiEvent queued;
    while (queue.tryPop(queued))
        assert(!queue.isCurrent(queued, consumerGeneration));

    assert(queue.tryPush(noteOn));
    assert(queue.tryPop(queued));
    assert(queue.isCurrent(queued, consumerGeneration));
}
