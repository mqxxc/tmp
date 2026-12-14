#include "command/CommanderBase.h"

namespace gzs
{
    namespace app
    {
        CommanderBase::CommanderBase(CommanderManager* manager)
        {
            m_manager = manager;
        }

        std::vector<uint8_t>
        CommanderBase::execute(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            auto ackPack = actions(pack);

            return packaging(ackPack);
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