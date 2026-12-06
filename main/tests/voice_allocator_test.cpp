#include "synth/voice_manager.h"

namespace
{
    bool render(voice_manager &manager, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            if (!std::isfinite(manager.process()))
                return false;
        }
        return true;
    }

    bool testStaleNoteOffAfterSteal()
    {
        voice_manager manager(
            1,
            44100.0f,
            VoiceAllocationPolicy::StealOldest,
            0.0f);
        manager.setADSRAll(0.0f, 0.0f, 0.7f, 0.01f);

        if (!manager.noteOn(60, 1.0f, 0) ||
            !manager.noteOn(60, 1.0f, 0) ||
            manager.getVoiceStealingCount() != 1)
        {
            return false;
        }

        manager.noteOff(60, 0);
        if (!render(manager, 600) ||
            manager.getActiveVoiceCount() != 1)
        {
            return false;
        }

        manager.noteOff(60, 0);
        return render(manager, 600) &&
               manager.getActiveVoiceCount() == 0;
    }

    bool testPreferReleased()
    {
        voice_manager manager(
            2,
            44100.0f,
            VoiceAllocationPolicy::PreferReleased,
            0.0f);
        manager.setADSRAll(0.0f, 0.0f, 0.7f, 0.05f);

        if (!manager.noteOn(60, 1.0f, 0) ||
            !manager.noteOn(62, 1.0f, 0))
        {
            return false;
        }
        manager.noteOff(62, 0);
        if (!manager.noteOn(64, 1.0f, 0))
            return false;

        manager.noteOff(60, 0);
        if (!render(manager, 3000) ||
            manager.getActiveVoiceCount() != 1)
        {
            return false;
        }

        manager.noteOff(64, 0);
        return render(manager, 3000) &&
               manager.getActiveVoiceCount() == 0;
    }

    bool testRejectNewAndInvalidNote()
    {
        voice_manager manager(1, 44100.0f);
        return manager.noteOn(60, 1.0f, 0) &&
               !manager.noteOn(64, 1.0f, 0) &&
               !manager.noteOn(128, 1.0f, 0) &&
               manager.getVoiceStealingCount() == 0;
    }
}

int main()
{
    return testStaleNoteOffAfterSteal() &&
                   testPreferReleased() &&
                   testRejectNewAndInvalidNote()
               ? 0
               : 1;
}
