#include "engine/engine_command_queue.h"

namespace
{
    bool testFifoAndOverflowRecovery()
    {
        EngineCommandQueue<8> queue;
        std::uint32_t consumerGeneration = queue.currentGeneration();
        const EngineCommand gain{
            EngineCommandType::SetMasterGain,
            0.2f,
            0xFFU};
        const EngineCommand cutoff{
            EngineCommandType::SetFilterCutoff,
            1200.0f,
            0xFFU};

        if (!queue.tryPush(gain) ||
            !queue.tryPush(cutoff) ||
            !queue.tryPush(gain) ||
            !queue.tryPush(cutoff) ||
            !queue.tryPush(gain) ||
            !queue.tryPush(cutoff) ||
            !queue.tryPush(gain) ||
            queue.tryPush(gain))
        {
            return false;
        }
        queue.invalidatePendingFromProducer();
        consumerGeneration = queue.currentGeneration();

        QueuedEngineCommand queued;
        while (queue.tryPop(queued))
        {
            if (queue.isCurrent(queued, consumerGeneration))
                return false;
        }

        if (queue.getOverflowCount() != 1 ||
            !queue.tryPush(gain) ||
            !queue.tryPop(queued) ||
            !queue.isCurrent(queued, consumerGeneration))
        {
            return false;
        }
        return queued.command.type == EngineCommandType::SetMasterGain &&
               queued.command.value == 0.2f;
    }
}

int main()
{
    return testFifoAndOverflowRecovery() ? 0 : 1;
}
