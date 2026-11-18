#include "include/internal/protocol/ProtocolBase.h"

namespace Protocol
{
    ProtocolBase::ProtocolBase(const std::map<std::string, std::any>& config)
    {
        setProtocolConfig(config);
    }

    ProtocolBase::~ProtocolBase()
    {
        disconnect();
    }

    int ProtocolBase::reConnect()
    {
        if(isConnect())
        {
            disconnect();
        }
        
        return connect();
    }

    void ProtocolBase::setProtocolConfig(const std::map<std::string, std::any>& config)
    {
        if(isConnect())
        {
            disconnect();
        }
    }
}
