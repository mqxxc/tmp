#include "include/CommanderManager.h"
#include "include/command/CommanderBase.h"

namespace gzs::app
{
    CommanderManager::CommanderManager()
    {
        initRegisterAll();
    }

    std::shared_ptr<CommanderBase> CommanderManager::dispatch(const std::vector<uint8_t>& msg)
    {
        for(auto& it : m_commanders)
        {
            if(it->detect(msg))
            {
                return it;
            }
        }

        return {};
    }

    void CommanderManager::initRegisterAll()
    {
        
    }
}