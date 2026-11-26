#pragma once
#include "CommanderBase.h"

namespace gzs::app
{
    class ReadCommander : public CommanderBase
    {
    public:
        ReadCommander(std::shared_ptr<CommanderManager> manager);
        ~ReadCommander();

        bool detect(const std::vector<uint8_t>& msg) override;

    protected:
        std::shared_ptr<gzs::dev::ProtocolPack> actions(std::shared_ptr<gzs::dev::ProtocolPack> pack) override;
    };
}