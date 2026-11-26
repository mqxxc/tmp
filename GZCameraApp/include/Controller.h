#pragma once
#include <functional>
#include <memory>

namespace gzs::app 
{
    class CommanderManager;
    class DeviceComm;

    /**
     * @brief 通讯消息控制器
     * 
     */
    class Controller
    {
    public:
        Controller() = default;
        ~Controller() = default;

        /**
         * @brief 开始接收消息循环
         * 
         * @param policy 循环持续条件回调
         */
        void startLoop(std::function<bool()> policy);

    protected:
        std::shared_ptr<CommanderManager> m_commanderManager = nullptr;
        DeviceComm* m_deviceComm = nullptr;
    };
}