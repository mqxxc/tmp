#pragma once
#include "Config.h"

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <atomic>

namespace Device
{
    class PacketAssembler;
}

namespace gzs
{
    namespace sys
    {
        class Interruption;
    }
    namespace dev 
    {
        class ProtocolPack;
    }

    namespace app
    {
        class CommanderManager;
        class CommanderBase;

        class Application
        {
        public:
            Application();
            ~Application();

            Application(const Application&) = delete;
            Application(Application&&) = delete;
            Application& operator=(const Application&) = delete;

        public:
            /**
             * @brief 初始化应用配置
             * 
             * @param configPath 配置文件爱你路径
             * @return true 初始化应用成功
             * @return false 初始化应用失败
             */
            bool initApp(const std::string& configPath);

            bool initRegister();
            
            int run(const std::function<bool()>& shouldStop);

        private:
            void replyAnswer(const std::vector<uint8_t>& pack);

            void onInterruption();              // 中断触发回调

            void readCmdDataThread();           // 中断之后读取数据线程函数
            void cmdWorkThread();               // 处理队列中的命令线程函数

        private:
            Config m_appConfig;

            // ----------- 读取包数据
            std::mutex m_readMuxtex;
            std::condition_variable m_readCV;
            std::atomic<bool> m_readRun;

            // ----------- 处理命令
            std::list<std::shared_ptr<dev::ProtocolPack>> m_cmdList;        // 待处理命令队列
            std::mutex m_workMuxtex;
            std::condition_variable m_workCV;
            std::atomic<bool> m_workRun;

            std::unique_ptr<CommanderManager> m_commManager =
                nullptr; // 命令管理
            std::unique_ptr<sys::Interruption> m_interruption =
                nullptr; // 设备中断
            std::unique_ptr<Device::PacketAssembler> m_packAssembler =
                nullptr; // 收包管理
        };

    } // namespace app
} // namespace gzs