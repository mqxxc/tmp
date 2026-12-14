#pragma once
#include "command/CommanderBase.h"

namespace gzs
{
    namespace app
    {
        /**
         * @brief 实际写属性命令
         *
         */
        class WriteCommander : public CommanderBase
        {
        public:
            WriteCommander(CommanderManager* manager);
            ~WriteCommander() = default;

            bool detect(std::shared_ptr<gzs::dev::ProtocolPack> pack) override;

        protected:
            std::shared_ptr<gzs::dev::ProtocolPack>
            actions(std::shared_ptr<gzs::dev::ProtocolPack> pack) override;
        };
    } // namespace app
} // namespace gzs