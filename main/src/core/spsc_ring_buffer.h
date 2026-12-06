#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

template <typename T, std::size_t Capacity>
class SpscRingBuffer
{
    static_assert(Capacity >= 2);

    // Capacity 必须为 2 的整数次幂
    static_assert(
        (Capacity & (Capacity - 1)) == 0);

    static_assert(
        std::is_trivially_copyable_v<T>);

    static_assert(
        std::is_nothrow_copy_assignable_v<T>);

    static_assert(
        std::atomic<std::size_t>::is_always_lock_free);

private:
    std::array<T, Capacity> buffer{};

    alignas(64)
        std::atomic<std::size_t> writeIndex{0};

    alignas(64)
        std::atomic<std::size_t> readIndex{0};

    static constexpr std::size_t mask =
        Capacity - 1;

public:
    SpscRingBuffer() = default;

    SpscRingBuffer(
        const SpscRingBuffer &) = delete;

    SpscRingBuffer &operator=(
        const SpscRingBuffer &) = delete;

    bool tryPush(const T &value) noexcept;

    bool tryPop(T &value) noexcept;
};

template <typename T, std::size_t Capacity>
bool SpscRingBuffer<T, Capacity>::tryPush(
    const T &value) noexcept
{
    const std::size_t currentWrite =
        writeIndex.load(
            std::memory_order_relaxed);

    const std::size_t nextWrite =
        (currentWrite + 1) & mask;

    if (nextWrite == readIndex.load(
                         std::memory_order_acquire))
    {
        return false;
    }

    buffer[currentWrite] = value;

    writeIndex.store(
        nextWrite,
        std::memory_order_release);

    return true;
}

template <typename T, std::size_t Capacity>
bool SpscRingBuffer<T, Capacity>::tryPop(
    T &value) noexcept
{
    const std::size_t currentRead = readIndex.load(std::memory_order_relaxed);

    if (currentRead == writeIndex.load(std::memory_order_acquire))
    {
        return false;
    }

    value = buffer[currentRead];

    const std::size_t nextRead = (currentRead + 1) & mask;

    readIndex.store(nextRead, std::memory_order_release);

    return true;
}