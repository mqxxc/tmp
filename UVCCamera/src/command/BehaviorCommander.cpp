#include "command/BehaviorCommander.h"

#include "CommanderManager.h"
#include "pack/CmdProtocolPack.h"
#include "platform/MmapRegisterBackend.h"

namespace gzs
{
    namespace app
    {
        BehaviorCommander::BehaviorCommander(CommanderManager* manager)
            : CommanderBase(manager)
        {
        }

        bool
        BehaviorCommander::detect(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            // 根据命令类型判断是否能处理包
            auto cmd = dynamic_cast<Device::CmdProtocolPack*>(pack.get());
            if (cmd != nullptr)
            {
                return cmd->msgType() == Device::cBehavior;
            }
            return false;
        }

        std::shared_ptr<gzs::dev::ProtocolPack>
        BehaviorCommander::actions(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            auto cmdPack = dynamic_cast<Device::CmdProtocolPack*>(pack.get());
            auto regHander = m_manager->regHandle();
            if (regHander == nullptr || cmdPack == nullptr ||
                !cmdPack->checkSyncCode() || !cmdPack->checkPackVersion())
            {
                return {};
            }

            // TODO 地址现在是硬编码 以后看看要不要配置清单
            // 当某个寄存器写失败的时候没有复位其他已经修改过的寄存器

            int res = -1;

            for (auto& it : cmdPack->values())
            {
                switch (it.tag)
                {
                case Device::cOpenDataStream:
                { // 打开数据流
                    res = startContinuousTriggering(regHander);
                }
                break;
                case Device::cStopDataStream:
                { // 关闭数据流
                    res = stopContinuous(regHander);
                }
                break;
                case Device::cSoftTriggerOnce:
                { // 软触发一次
                    res = triggeronce(regHander);
                }
                break;
                default:
                    break;
                }
            }

            if (cmdPack->flags() == Device::cNeedACK)
            { // 回包
                auto replyPack = std::make_shared<Device::CmdProtocolPack>();
                replyPack->initHead();
                replyPack->msgType(Device::cResponse);
                replyPack->packSeq(cmdPack->packSeq());
                replyPack->statusCode(res == 0 ? Device::cSuccess : Device::cGeneralError);
                replyPack->flags(Device::cNoNeedACK);

                // 无负载
                return replyPack;
            }
            return {};
        }

        int BehaviorCommander::startContinuousTriggering(
            std::shared_ptr<sys::MmapRegisterBackend> regHander) const
        {
            uint8_t value = 1;
            int res = -1;
            // A
            if (regHander->writeBytes(256 * 8 + 7, &value, 1))
            { // 连续触发使能
                res = 0;
            }

            // B
            if (res == 0)
            {
                res = -1;
                if (regHander->writeBytes(512 * 8 + 7, &value, 1))
                { // 连续触发使能
                    res = 0;
                }
            }

            if (res == 0)
            {
                return triggeronce(regHander);
            }
            return res;
        }

        int BehaviorCommander::stopContinuous(
            std::shared_ptr<sys::MmapRegisterBackend> regHander) const
        {
            uint8_t value = 0x01;
            int res = -1;

            // A
            if (regHander->writeBytes(256 * 8 + 7, &value, sizeof(value)))
            { // 连续触发使能
                res = 0;
            }

            // B
            if (res == 0)
            {
                res = -1;
                if (regHander->writeBytes(512 * 8 + 7, &value, sizeof(value)))
                { // 连续触发使能

                    res = 0;
                }
            }

            return res;
        }

        int BehaviorCommander::triggeronce(
            std::shared_ptr<sys::MmapRegisterBackend> regHander) const
        {
            // A
            uint8_t value = 0x01;
            int res = -1;
            if (regHander->writeBytes(256 * 8 + 4, &value, sizeof(value)))
            { // 软触发一次
                res = 0;
            }

            // B
            if (res == 0)
            {
                res = -1;
                if (regHander->writeBytes(512 * 8 + 4, &value, sizeof(value)))
                { // 软触发一次
                    res = 0;
                }
            }
            return res;
        }
    } // namespace app
} // namespace gzs