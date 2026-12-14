#include "command/ReadCommander.h"
#include "pack/CmdProtocolPack.h"

namespace gzs
{
    namespace app
    {
        ReadCommander::ReadCommander(CommanderManager* manager)
            : CommanderBase(manager)
        {
        }

        bool ReadCommander::detect(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            auto cmd = dynamic_cast<Device::CmdProtocolPack*>(pack.get());
            if(cmd != nullptr)
            {
                return cmd->msgType() == Device::cGetValue;
            }

            return false;
        }

        std::shared_ptr<gzs::dev::ProtocolPack>
        ReadCommander::actions(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            // TODO 实际实现行为
            auto cmdPack = dynamic_cast<Device::CmdProtocolPack*>(pack.get());
            if (cmdPack == nullptr || !cmdPack->checkSyncCode() ||
                !cmdPack->checkPackVersion())
            {
                return {};
            }

            return {};
        }
    } // namespace app
} // namespace gzs