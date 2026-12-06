#pragma once

#include "core/spsc_ring_buffer.h"
#include "midi/midi_event.h"

#include <atomic>
#include <cstddef>
#include <cstdint>

struct QueuedMidiEvent
{
    MidiEvent event;
    std::uint32_t generation = 0;
};

template <std::size_t Capacity = 1024>
class MidiEventQueue
{
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);

public:
    bool tryPush(const MidiEvent &event) noexcept
    {
        const std::uint32_t currentGeneration =
            generation.load(std::memory_order_relaxed);

        if (queue.tryPush({event, currentGeneration}))
            return true;

        overflowCount.fetch_add(1, std::memory_order_relaxed);
        generation.fetch_add(1, std::memory_order_acq_rel);
        panicRequested.store(true, std::memory_order_release);
        return false;
    }

    bool tryPop(QueuedMidiEvent &event) noexcept
    {
        return queue.tryPop(event);
    }

    bool synchronizeAfterOverflow(
        std::uint32_t &consumerGeneration) noexcept
    {
        if (!panicRequested.exchange(
                false,
                std::memory_order_acq_rel))
        {
            return false;
        }

        consumerGeneration =
            generation.load(std::memory_order_acquire);
        return true;
    }

    void invalidatePending(
        std::uint32_t &consumerGeneration) noexcept
    {
        generation.fetch_add(1, std::memory_order_acq_rel);
        panicRequested.exchange(false, std::memory_order_acq_rel);
        consumerGeneration =
            generation.load(std::memory_order_acquire);
    }

    bool isCurrent(
        const QueuedMidiEvent &event,
        std::uint32_t consumerGeneration) const noexcept
    {
        return event.generation == consumerGeneration &&
               generation.load(std::memory_order_acquire) ==
                   consumerGeneration &&
               !panicRequested.load(std::memory_order_acquire);
    }

    std::uint32_t getOverflowCount() const noexcept
    {
        return overflowCount.load(std::memory_order_relaxed);
    }

private:
    SpscRingBuffer<QueuedMidiEvent, Capacity> queue;
    std::atomic<std::uint32_t> generation{0};
    std::atomic<std::uint32_t> overflowCount{0};
    std::atomic<bool> panicRequested{false};
};
