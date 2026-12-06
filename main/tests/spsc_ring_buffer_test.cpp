#include "core/spsc_ring_buffer.h"

#include <cstdint>
#include <iostream>
#include <thread>

bool testBasicQueue()
{
    SpscRingBuffer<int, 4> queue;

    int value = 0;

    if (queue.tryPop(value))
        return false;

    if (!queue.tryPush(10))
        return false;

    if (!queue.tryPush(20))
        return false;

    if (!queue.tryPush(30))
        return false;

    // 容量为4，可用空间为3
    if (queue.tryPush(40))
        return false;

    if (!queue.tryPop(value) || value != 10)
        return false;

    // 释放一个位置后，再写入
    if (!queue.tryPush(40))
        return false;

    for (int expected : {20, 30, 40})
    {
        if (!queue.tryPop(value) ||
            value != expected)
        {
            return false;
        }
    }

    return !queue.tryPop(value);
}

bool testConcurrentQueue()
{
    SpscRingBuffer<uint64_t, 1024> queue;

    constexpr uint64_t count = 1000000;

    bool passed = true;

    std::thread producer([&]()
                         {
        for (uint64_t i = 0; i < count; ++i)
        {
            while (!queue.tryPush(i))
                std::this_thread::yield();
        } });

    std::thread consumer([&]()
                         {
        for (uint64_t i = 0; i < count; ++i)
        {
            uint64_t value = 0;

            while (!queue.tryPop(value))
                std::this_thread::yield();

            if (value != i)
                passed = false;
        } });

    producer.join();
    consumer.join();

    return passed;
}

int main()
{
    if (!testBasicQueue())
    {
        std::cerr << "Basic queue test failed\n";
        return 1;
    }

    if (!testConcurrentQueue())
    {
        std::cerr << "Concurrent queue test failed\n";
        return 1;
    }

    std::cout << "All tests passed\n";
    return 0;
}