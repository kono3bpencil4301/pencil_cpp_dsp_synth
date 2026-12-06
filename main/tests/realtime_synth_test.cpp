#include "synth/realtime_synth.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

namespace
{
    bool testBlockContinuity()
    {
        constexpr uint32_t sampleRate = 48000;
        constexpr uint32_t channels = 2;
        constexpr uint32_t frameCount = 257;
        constexpr uint32_t firstBlockSize = 93;

        RealtimeSynth wholeBlock(4);
        RealtimeSynth splitBlocks(4);
        wholeBlock.prepare(sampleRate, channels);
        splitBlocks.prepare(sampleRate, channels);

        if (!wholeBlock.noteOn(69, 0.75f) ||
            !splitBlocks.noteOn(69, 0.75f))
        {
            return false;
        }

        std::vector<float> expected(frameCount * channels);
        std::vector<float> actual(frameCount * channels);

        wholeBlock.renderBlock(expected.data(), frameCount);
        splitBlocks.renderBlock(actual.data(), firstBlockSize);
        splitBlocks.renderBlock(
            actual.data() + firstBlockSize * channels,
            frameCount - firstBlockSize);

        for (std::size_t i = 0; i < expected.size(); ++i)
        {
            if (std::abs(expected[i] - actual[i]) > 0.000001f)
                return false;
        }

        return true;
    }

    bool testVoicePoolAndNyquistRejection()
    {
        RealtimeSynth oneVoice(1);
        oneVoice.prepare(44100, 1);
        if (!oneVoice.noteOn(60, 1.0f) ||
            oneVoice.noteOn(64, 1.0f))
        {
            return false;
        }

        RealtimeSynth lowRateSynth(4);
        lowRateSynth.prepare(22050, 1);
        if (lowRateSynth.noteOn(127, 1.0f))
            return false;

        return lowRateSynth.noteOn(60, 1.0f);
    }

    bool testCc74CutoffMapping()
    {
        auto preset = SynthPreset::defaults();
        preset.voiceFilterEnabled = true;
        preset.smoothingTime = 0.0f;

        RealtimeSynth lowCutoff(2);
        RealtimeSynth highCutoff(2);
        lowCutoff.prepare(48000, 1, preset);
        highCutoff.prepare(48000, 1, preset);
        lowCutoff.setFilterControllerChannel(2);
        highCutoff.setFilterControllerChannel(2);

        if (lowCutoff.setFilterCutoffFromMidiCC(1, 0.5f) ||
            !lowCutoff.setFilterCutoffFromMidiCC(2, 0.0f) ||
            !highCutoff.setFilterCutoffFromMidiCC(2, 1.0f) ||
            lowCutoff.setFilterCutoffFromMidiCC(
                2,
                std::numeric_limits<float>::quiet_NaN()) ||
            !lowCutoff.noteOn(60, 1.0f) ||
            !highCutoff.noteOn(60, 1.0f))
        {
            return false;
        }

        std::vector<float> low(512);
        std::vector<float> high(512);
        lowCutoff.renderBlock(low.data(), 512);
        highCutoff.renderBlock(high.data(), 512);

        double lowEnergy = 0.0;
        double highEnergy = 0.0;
        for (std::size_t i = 0; i < low.size(); ++i)
        {
            lowEnergy += std::abs(low[i]);
            highEnergy += std::abs(high[i]);
        }

        return highEnergy > lowEnergy * 5.0;
    }
}

int main()
{
    if (!testBlockContinuity())
    {
        std::cerr << "Realtime block continuity test failed\n";
        return 1;
    }
    if (!testVoicePoolAndNyquistRejection())
    {
        std::cerr << "Realtime voice pool test failed\n";
        return 1;
    }
    if (!testCc74CutoffMapping())
    {
        std::cerr << "CC74 filter cutoff mapping test failed\n";
        return 1;
    }

    return 0;
}
