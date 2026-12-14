#include "command/WriteCommander.h"
#include "pack/CmdProtocolPack.h"

namespace gzs
{
    namespace app
    {
        WriteCommander::WriteCommander(CommanderManager* manager)
            : CommanderBase(manager)
        {
        }

        bool WriteCommander::detect(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            auto cmd = dynamic_cast<Device::CmdProtocolPack*>(pack.get());

            if(cmd != nullptr)
            {
                return cmd->msgType() == Device::cGetValue;
            }
            return false;
        }

        std::shared_ptr<gzs::dev::ProtocolPack>
        WriteCommander::actions(std::shared_ptr<gzs::dev::ProtocolPack> pack)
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