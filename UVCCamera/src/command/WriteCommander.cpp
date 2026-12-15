#include "command/WriteCommander.h"

#include "CommanderManager.h"
#include "pack/CmdProtocolPack.h"
#include "platform/MmapRegisterBackend.h"

namespace gzs
{
    namespace app
    {
        WriteCommander::WriteCommander(CommanderManager* manager)
            : CommanderBase(manager)
        {
        }

        bool
        WriteCommander::detect(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            auto cmd = dynamic_cast<Device::CmdProtocolPack*>(pack.get());

            if (cmd != nullptr)
            {
                return cmd->msgType() == Device::cGetValue;
            }
            return false;
        }

        std::shared_ptr<gzs::dev::ProtocolPack>
        WriteCommander::actions(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            auto cmdPack = dynamic_cast<Device::CmdProtocolPack*>(pack.get());
            if (cmdPack == nullptr || !cmdPack->checkSyncCode() ||
                !cmdPack->checkPackVersion())
            {
                return {};
            }

            std::vector<Device::TlvSegment> load;
            bool success = false;
            for (auto& it : cmdPack->values())
            {
                uint32_t offset = 0;
                bool isValid = false;

                switch (it.tag)
                {
                case Device::cTriggerSource:
                {
                }
                break;
                case Device::cExposureTime:
                {
                    offset = 268 * 8;
                    isValid = true;
                }
                break;
                case Device::cFrameRate:
                {
                    offset = 276 * 8;
                    isValid = true;
                }
                break;
                case Device::cFrameFormat:
                {
                }
                break;
                case Device::cGamma:
                {
                }
                break;
                case Device::cRotateImage:
                {
                }
                break;
                case Device::cTriggerMode:
                {
                }
                break;
                default:
                    break;
                }
                if (isValid)
                {
                    auto value = writeValue(offset, it.value);
                    success |= value == 0;
                    load.emplace_back(Device::TlvSegment{
                        it.tag, { uint8_t(value == 0 ? 1 : 0) } });
                }
            }

            // 回包
            auto replyPack = std::make_shared<Device::CmdProtocolPack>();
            replyPack->initHead();
            replyPack->msgType(Device::cResponse);
            replyPack->packSeq(cmdPack->packSeq());
            replyPack->statusCode(success ? Device::cSuccess
                                          : Device::cGeneralError);
            replyPack->flags(Device::cNoNeedACK);

            return replyPack;
        }

        int WriteCommander::writeValue(uint32_t offset,
                                       const std::vector<uint8_t>& value)
        {
            auto regHander = m_manager->regHandle();
            if (regHander == nullptr)
            {
                return {};
            }

            return regHander->writeBytes(offset, value.data(), 4);
        }
    } // namespace app
} // namespace gzs