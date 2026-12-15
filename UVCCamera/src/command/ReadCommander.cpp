#include "command/ReadCommander.h"

#include "CommanderManager.h"
#include "pack/CmdProtocolPack.h"
#include "platform/MmapRegisterBackend.h"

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
            if (cmd != nullptr)
            {
                return cmd->msgType() == Device::cGetValue;
            }

            return false;
        }

        std::shared_ptr<gzs::dev::ProtocolPack>
        ReadCommander::actions(std::shared_ptr<gzs::dev::ProtocolPack> pack)
        {
            auto cmdPack = dynamic_cast<Device::CmdProtocolPack*>(pack.get());
            if (cmdPack == nullptr || !cmdPack->checkSyncCode() ||
                !cmdPack->checkPackVersion())
            {
                return {};
            }

            std::vector<Device::TlvSegment> load;
            for (auto& it : cmdPack->values())
            {
                uint32_t offset = 0;
                uint32_t len = 0;

                switch (it.tag)
                {
                case Device::cTriggerSource:
                {
                }
                break;
                case Device::cExposureTime:
                {
                    offset = 268 * 8;
                    len = 32;
                }
                break;
                case Device::cFrameRate:
                {
                    offset = 276 * 8;
                    len = 32;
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
                if (len != 0)
                {
                    auto value = readValue(offset, len);
                    if (!value.empty())
                    {

                        load.emplace_back(
                            Device::TlvSegment{ it.tag, std::move(value) });
                    }
                }
            }

            // 回包
            auto replyPack = std::make_shared<Device::CmdProtocolPack>();
            replyPack->initHead();
            replyPack->msgType(Device::cResponse);
            replyPack->packSeq(cmdPack->packSeq());
            replyPack->statusCode(load.empty() ? Device::cGeneralError
                                               : Device::cSuccess);
            replyPack->flags(Device::cNoNeedACK);

            return replyPack;
        }

        std::vector<uint8_t> ReadCommander::readValue(uint32_t offset,
                                                      uint32_t len)
        {
            auto regHander = m_manager->regHandle();
            if (regHander == nullptr)
            {
                return {};
            }

            std::vector<uint8_t> res;
            res.reserve(len);

            regHander->readBytes(offset, res.data(), len, 4);
            
            return res;
        }
    } // namespace app
} // namespace gzs