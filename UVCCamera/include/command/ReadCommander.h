#pragma once
#include "CommanderBase.h"

namespace gzs
{
    namespace app
    {
        /**
         * @brief 实际读取属性值命令
         *
         */
        class ReadCommander : public CommanderBase
        {
        public:
            ReadCommander(CommanderManager* manager);
            ~ReadCommander() = default;

            bool detect(std::shared_ptr<gzs::dev::ProtocolPack> pack) override;

        protected:
            std::shared_ptr<gzs::dev::ProtocolPack>
            actions(std::shared_ptr<gzs::dev::ProtocolPack> pack) override;

            std::vector<uint8_t> readValue(uint32_t offset, uint32_t len);
        };
    } // namespace app
} // namespace gzs