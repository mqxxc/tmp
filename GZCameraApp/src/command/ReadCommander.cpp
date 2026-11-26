#include "include/command/ReadCommander.h"

namespace gzs::app
{
    ReadCommander::ReadCommander(std::shared_ptr<CommanderManager> manager)
        : CommanderBase(manager)
    {
    }

    ReadCommander::~ReadCommander()
    {
    }

    bool ReadCommander::detect(const std::vector<uint8_t>& msg)
    {
        // TODO 实际实现探测
        return false;
    }

    std::shared_ptr<gzs::dev::ProtocolPack> ReadCommander::actions(std::shared_ptr<gzs::dev::ProtocolPack> pack)
    {
        //TODO 实际实现行为
        return {};
    }
}