#include "command/BehaviorCommander.h"
#include "pack/CmdProtocolPack.h"

namespace gzs
{
    namespace app
    {
        BehaviorCommander::BehaviorCommander(CommanderManager* manager)
            : CommanderBase(manager)
        {
        }

        bool BehaviorCommander::detect(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            // 根据命令类型判断是否能处理包
            auto cmd = dynamic_cast<Device::CmdProtocolPack*>(pack.get());
            if(cmd != nullptr)
            {
                return cmd->msgType() == Device::cBehavior;
            }
            return false;
        }

        std::shared_ptr<gzs::dev::ProtocolPack>
        BehaviorCommander::actions(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            // TODO 实际实现行为
            auto cmdPack = dynamic_cast<Device::CmdProtocolPack*>(pack.get());
            if (cmdPack == nullptr || !cmdPack->checkSyncCode() ||
                !cmdPack->checkPackVersion())
            {
                return {};
            }

            std::shared_ptr<gzs::dev::ProtocolPack> res = nullptr;
            switch (cmdPack->cmdCode())
            {
            case Device::cOpenDataStream:
            {
            }
            break;
            case Device::cStopDataStream:
            {
            }
            break;
            case Device::cSoftTriggerOnce:
            {
            }
            break;
            default:
                break;
            }
            return res;
        }
    } // namespace app
} // namespace gzs