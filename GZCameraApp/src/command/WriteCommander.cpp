#include "include/command/WriteCommander.h"

namespace gzs::app
{
    WriteCommander::WriteCommander(std::shared_ptr<CommanderManager> manager)
        : CommanderBase(manager)
    {
    }

    WriteCommander::~WriteCommander()
    {
    }

    bool WriteCommander::detect(const std::vector<uint8_t>& msg)
    {
        // TODO 实际实现探测
        return false;
    }

    std::shared_ptr<gzs::dev::ProtocolPack> WriteCommander::actions(std::shared_ptr<gzs::dev::ProtocolPack> pack)
    {
        //TODO 实际实现行为
        return {};
    }
}