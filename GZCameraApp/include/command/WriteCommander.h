#pragma once
#include "CommanderBase.h"

namespace gzs::app
{
    class WriteCommander : public CommanderBase
    {
    public:
        WriteCommander(std::shared_ptr<CommanderManager> manager);
        ~WriteCommander();

        bool detect(const std::vector<uint8_t>& msg) override;

    protected:
        std::shared_ptr<gzs::dev::ProtocolPack> actions(std::shared_ptr<gzs::dev::ProtocolPack> pack) override;
    };
}