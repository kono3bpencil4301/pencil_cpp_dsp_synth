#pragma once

#include "engine_state.h"

#include <atomic>

class Transport
{
public:
    EngineState state() const noexcept
    {
        return currentState.load(std::memory_order_acquire);
    }

    bool markReady() noexcept
    {
        EngineState old = state();
        while (old == EngineState::Unprepared ||
               old == EngineState::Ready ||
               old == EngineState::Stopped ||
               old == EngineState::Finished ||
               old == EngineState::Error)
        {
            if (currentState.compare_exchange_weak(
                    old,
                    EngineState::Ready,
                    std::memory_order_acq_rel,
                    std::memory_order_acquire))
            {
                return true;
            }
        }
        return false;
    }

    bool play() noexcept
    {
        EngineState old = state();
        while (old == EngineState::Ready ||
               old == EngineState::Stopped ||
               old == EngineState::Finished)
        {
            if (currentState.compare_exchange_weak(
                    old,
                    EngineState::Playing,
                    std::memory_order_acq_rel,
                    std::memory_order_acquire))
            {
                return true;
            }
        }
        return false;
    }

    bool pause() noexcept
    {
        return transition(EngineState::Playing, EngineState::Paused);
    }

    bool resume() noexcept
    {
        return transition(EngineState::Paused, EngineState::Playing);
    }

    bool stop() noexcept
    {
        EngineState old = state();
        while (old != EngineState::Unprepared &&
               old != EngineState::Error &&
               old != EngineState::Stopped)
        {
            if (currentState.compare_exchange_weak(
                    old,
                    EngineState::Stopped,
                    std::memory_order_acq_rel,
                    std::memory_order_acquire))
            {
                return true;
            }
        }
        return old == EngineState::Stopped;
    }

    bool finish() noexcept
    {
        return transition(EngineState::Playing, EngineState::Finished);
    }

    void fail() noexcept
    {
        currentState.store(
            EngineState::Error,
            std::memory_order_release);
    }

private:
    bool transition(
        EngineState expected,
        EngineState desired) noexcept
    {
        return currentState.compare_exchange_strong(
            expected,
            desired,
            std::memory_order_acq_rel,
            std::memory_order_acquire);
    }

    std::atomic<EngineState> currentState{EngineState::Unprepared};
};
