#pragma once
#include "CommanderBase.h"

namespace gzs
{
    namespace sys
    {
        class MmapRegisterBackend;
    }
    namespace app
    {
        /**
         * @brief 实际行为命令
         *
         */
        class BehaviorCommander : public CommanderBase
        {
        public:
            BehaviorCommander(CommanderManager* manager);
            ~BehaviorCommander() = default;

            bool detect(std::shared_ptr<gzs::dev::ProtocolPack> pack) override;

        protected:
            std::shared_ptr<gzs::dev::ProtocolPack>
            actions(std::shared_ptr<gzs::dev::ProtocolPack> pack) override;

            int startContinuousTriggering(
                std::shared_ptr<sys::MmapRegisterBackend> regHander) const;
            int stopContinuous(
                std::shared_ptr<sys::MmapRegisterBackend> regHander) const;
            int triggeronce(
                std::shared_ptr<sys::MmapRegisterBackend> regHander) const;
        };
    } // namespace app
} // namespace gzs