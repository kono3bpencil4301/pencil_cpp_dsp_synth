#include "dsp/parameter_smoother.h"

#include <cmath>
#include <limits>

namespace
{
    bool near(float actual, float expected)
    {
        return std::abs(actual - expected) < 0.000001f;
    }

    bool testRampAndRetarget()
    {
        ParameterSmoother smoother;
        smoother.prepare(4.0, 1.0);
        smoother.reset(0.0f);
        smoother.setTarget(1.0f);

        if (!near(smoother.process(), 0.25f) ||
            !near(smoother.process(), 0.5f))
        {
            return false;
        }

        smoother.setTarget(0.0f);
        if (!near(smoother.process(), 0.375f) ||
            !near(smoother.process(), 0.25f) ||
            !near(smoother.process(), 0.125f) ||
            !near(smoother.process(), 0.0f) ||
            smoother.isSmoothing())
        {
            return false;
        }

        smoother.prepare(4.0, 0.0);
        smoother.setTarget(1.5f);
        return near(smoother.process(), 1.5f) &&
               near(smoother.currentValue(), 1.5f);
    }

    bool testBlockSizeIndependence()
    {
        ParameterSmoother whole;
        ParameterSmoother split;
        whole.prepare(8.0, 0.5);
        split.prepare(8.0, 0.5);
        whole.reset(1.0f);
        split.reset(1.0f);
        whole.setTarget(0.0f);
        split.setTarget(0.0f);

        float wholeValues[4]{};
        for (auto &value : wholeValues)
            value = whole.process();
        const float splitFirst[2]{
            split.process(),
            split.process()};
        const float splitSecond[2]{
            split.process(),
            split.process()};

        return near(wholeValues[0], splitFirst[0]) &&
               near(wholeValues[1], splitFirst[1]) &&
               near(wholeValues[2], splitSecond[0]) &&
               near(wholeValues[3], splitSecond[1]) &&
               near(wholeValues[3], 0.0f);
    }

    bool testRejectsInvalidValues()
    {
        ParameterSmoother smoother;
        smoother.prepare(48000.0, 0.01);
        smoother.reset(0.25f);
        smoother.setTarget(std::numeric_limits<float>::infinity());
        return near(smoother.currentValue(), 0.25f);
    }
}

int main()
{
    return testRampAndRetarget() &&
                   testBlockSizeIndependence() &&
                   testRejectsInvalidValues()
               ? 0
               : 1;
}
