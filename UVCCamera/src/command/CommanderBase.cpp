#include "include/command/CommanderBase.h"
#include "pack/CmdProtocolPack.h"

namespace gzs
{
    namespace app
    {
        CommanderBase::CommanderBase(CommanderManager* manager)
        {
            m_manager = manager;
        }

        std::vector<uint8_t>
        CommanderBase::execute(const std::vector<uint8_t>& msg)
        {
            auto pack = unpack(msg);

            auto ackPack = actions(pack);

            return packaging(ackPack);
        }

        std::shared_ptr<gzs::dev::ProtocolPack>
        CommanderBase::unpack(const std::vector<uint8_t>& msg)
        {
            auto pack = std::make_shared<Device::CmdProtocolPack>();
            pack->fromData(msg);

            return pack;
        }

        std::vector<uint8_t>
        CommanderBase::packaging(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            if (pack != nullptr && pack->isValid())
            {
                return pack->toData();
            }
            return {};
        }
    } // namespace app
} // namespace gzs