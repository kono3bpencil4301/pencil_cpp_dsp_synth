#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

class ParameterSmoother
{
public:
    void prepare(double sampleRate, double smoothingTime)
    {
        if (!std::isfinite(sampleRate) || sampleRate <= 0.0 ||
            !std::isfinite(smoothingTime) || smoothingTime < 0.0)
        {
            throw std::invalid_argument(
                "Smoother sample rate and time must be finite and valid");
        }

        const long double requestedSamples =
            std::ceil(
                static_cast<long double>(sampleRate) *
                static_cast<long double>(smoothingTime));
        if (requestedSamples >=
            static_cast<long double>(
                std::numeric_limits<std::uint64_t>::max()))
        {
            throw std::overflow_error(
                "Smoother duration exceeds its sample counter");
        }

        smoothingSamples =
            static_cast<std::uint64_t>(requestedSamples);
        remainingSamples = 0;
        increment = 0.0;
    }

    void reset(float value) noexcept
    {
        if (!std::isfinite(value))
            return;

        current = value;
        target = value;
        remainingSamples = 0;
        increment = 0.0;
    }

    void setTarget(float value) noexcept
    {
        if (!std::isfinite(value))
            return;

        target = value;
        if (smoothingSamples == 0 || current == target)
        {
            current = target;
            remainingSamples = 0;
            increment = 0.0;
            return;
        }

        remainingSamples = smoothingSamples;
        increment =
            (static_cast<double>(target) - current) /
            static_cast<double>(remainingSamples);
    }

    float process() noexcept
    {
        if (remainingSamples == 1)
        {
            current = target;
            remainingSamples = 0;
            increment = 0.0;
        }
        else if (remainingSamples > 1)
        {
            current += increment;
            --remainingSamples;
        }

        return static_cast<float>(current);
    }

    float currentValue() const noexcept
    {
        return static_cast<float>(current);
    }

    bool isSmoothing() const noexcept
    {
        return remainingSamples != 0;
    }

private:
    std::uint64_t smoothingSamples = 0;
    std::uint64_t remainingSamples = 0;
    double current = 0.0;
    double target = 0.0;
    double increment = 0.0;
};
