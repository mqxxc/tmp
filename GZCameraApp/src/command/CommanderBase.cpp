#include "include/command/CommanderBase.h"

namespace gzs::app
{
    CommanderBase::CommanderBase(std::shared_ptr<CommanderManager> manager)
    {
        m_manager = manager;
    }

    std::vector<uint8_t> CommanderBase::execute(const std::vector<uint8_t>& msg)
    {
        auto pack = unpack(msg);

        pack = actions(pack);

        return packaging(pack);
    }

    std::shared_ptr<gzs::dev::ProtocolPack> CommanderBase::unpack(const std::vector<uint8_t>& msg)
    {
        auto pack = std::make_shared<gzs::dev::ProtocolPack>(msg);

        return pack;
    }

    std::vector<uint8_t> CommanderBase::packaging(std::shared_ptr<gzs::dev::ProtocolPack> pack)
    {
        return pack->toData();
    }
}