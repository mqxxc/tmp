#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "CommanderManager.h"
#include "platform/Interruption.h"
#include "tool/PacketAssembler.h"
#include "tool/modernIni.hpp"

namespace Device
{
    class PacketAssembler;
}

namespace gzs
{
    namespace dev
    {
        class ProtocolPack;
    }

    namespace app
    {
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

            bool initRegister(const std::string& regDirPath);

            int run(const std::function<bool()>& shouldStop);

        private:
            /**
             * @brief 发送usb回复数据
             *
             * @param pack 要回复的数据
             */
            void replyAnswer(const std::vector<uint8_t>& pack);

            void onInterruption(); // 中断触发回调

            void readCmdDataThread(
                const std::function<bool()>& shouldStop); // 中断之后读取数据
            void cmdWorkThread(); // 处理队列中的命令线程函数

        private:
            std::string m_regConfigDirPath;

            // ----------- 读取包数据
            std::mutex m_readMuxtex;
            std::condition_variable m_readCV;

            // ----------- 处理命令
            std::thread m_workThread;
            std::list<std::shared_ptr<dev::ProtocolPack>>
                m_cmdList; // 待处理命令队列
            std::mutex m_workMuxtex;
            std::condition_variable m_workCV;
            std::atomic<bool> m_workRun;

            std::unique_ptr<cmf::ModernIni> m_appConfig =
                nullptr; // 应用配置文件
            std::unique_ptr<CommanderManager> m_commManager =
                nullptr; // 命令管理
            std::unique_ptr<sys::Interruption> m_interruption =
                nullptr; // 设备中断
            std::unique_ptr<Device::PacketAssembler> m_packAssembler =
                nullptr; // 收包管理
            std::shared_ptr<sys::MmapRegisterBackend> m_regHand =
                nullptr; // 寄存器地址内存映射
        };

    } // namespace app
} // namespace gzs