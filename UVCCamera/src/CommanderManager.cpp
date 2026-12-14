#include "CommanderManager.h"
#include "command/BehaviorCommander.h"
#include "command/ReadCommander.h"
#include "command/WriteCommander.h"

namespace gzs
{
    namespace app
    {
        CommanderManager::CommanderManager() { initRegisterAll(); }

        std::shared_ptr<CommanderBase>
        CommanderManager::dispatch(std::shared_ptr<dev::ProtocolPack> pack)
        {
            for (auto& it : m_commanders)
            {
                if (it->detect(pack))
                {
                    return it;
                }
            }

            return {};
        }

        void CommanderManager::setRegHand(std::shared_ptr<sys::MmapRegisterBackend> regHand)
        {
            m_regHand = regHand;
        }

        void CommanderManager::initRegisterAll()
        {
            m_commanders.reserve(3);

            m_commanders.emplace_back(std::make_shared<ReadCommander>(this));
            m_commanders.emplace_back(std::make_shared<WriteCommander>(this));
            m_commanders.emplace_back(
                std::make_shared<BehaviorCommander>(this));
        }
    } // namespace app
} // namespace gzs