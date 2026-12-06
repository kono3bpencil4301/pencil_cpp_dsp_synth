#include "engine/transport.h"

namespace
{
    bool testLegalTransitions()
    {
        Transport transport;
        if (transport.state() != EngineState::Unprepared ||
            !transport.markReady() ||
            transport.state() != EngineState::Ready ||
            !transport.play() ||
            !transport.pause() ||
            transport.play() ||
            !transport.resume() ||
            !transport.finish() ||
            transport.state() != EngineState::Finished ||
            !transport.play() ||
            !transport.stop() ||
            transport.state() != EngineState::Stopped)
        {
            return false;
        }
        return transport.markReady() &&
               transport.state() == EngineState::Ready;
    }

    bool testErrorState()
    {
        Transport transport;
        transport.fail();
        return transport.state() == EngineState::Error &&
               !transport.play() &&
               transport.markReady() &&
               transport.state() == EngineState::Ready;
    }
}

int main()
{
    return testLegalTransitions() && testErrorState() ? 0 : 1;
}
