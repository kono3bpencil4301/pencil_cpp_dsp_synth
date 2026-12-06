#pragma once

#include "core/engine_command.h"
#include "core/spsc_ring_buffer.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>

struct QueuedEngineCommand
{
    EngineCommand command;
    std::uint32_t generation = 0;
};

static_assert(std::is_trivially_copyable<QueuedEngineCommand>::value);

template <std::size_t Capacity = 256>
class EngineCommandQueue
{
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);

public:
    bool tryPush(const EngineCommand &command) noexcept
    {
        const auto currentGeneration =
            generation.load(std::memory_order_relaxed);
        if (queue.tryPush({command, currentGeneration}))
            return true;

        overflowCount.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    bool tryPop(QueuedEngineCommand &command) noexcept
    {
        return queue.tryPop(command);
    }

    void invalidatePendingFromProducer() noexcept
    {
        generation.fetch_add(1, std::memory_order_acq_rel);
    }

    std::uint32_t currentGeneration() const noexcept
    {
        return generation.load(std::memory_order_acquire);
    }

    bool isCurrent(
        const QueuedEngineCommand &command,
        std::uint32_t consumerGeneration) const noexcept
    {
        return command.generation == consumerGeneration &&
               generation.load(std::memory_order_acquire) ==
                   consumerGeneration;
    }

    std::uint32_t getOverflowCount() const noexcept
    {
        return overflowCount.load(std::memory_order_relaxed);
    }

private:
    SpscRingBuffer<QueuedEngineCommand, Capacity> queue;
    std::atomic<std::uint32_t> generation{0};
    std::atomic<std::uint32_t> overflowCount{0};
};
