#include "include/command/BehaviorCommander.h"

namespace gzs::app
{
    BehaviorCommander::BehaviorCommander(std::shared_ptr<CommanderManager> manager)
        : CommanderBase(manager)
    {
    }

    BehaviorCommander::~BehaviorCommander()
    {
    }

    bool BehaviorCommander::detect(const std::vector<uint8_t>& msg)
    {
        // TODO 实际实现探测
        return false;
    }

    std::shared_ptr<gzs::dev::ProtocolPack> BehaviorCommander::actions(std::shared_ptr<gzs::dev::ProtocolPack> pack)
    {
        //TODO 实际实现行为
        return {};
    }
}