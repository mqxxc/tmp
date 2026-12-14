#include "application.h"
#include "CommanderManager.h"
#include "command/CommanderBase.h"
#include "platform/MmapRegisterBackend.h"
#include "platform/Interruption.h"
#include "tool/PacketAssembler.h"

#include <climits>
#include <thread>

namespace gzs
{
    namespace app
    {

        bool cfgInt(const Config& config, const std::string& section,
                    const std::string& key, long long minValue,
                    long long maxValue, long long defaultValue, long long& out,
                    std::string& err)
        {
            if (!config.has(section, key))
            {
                out = defaultValue;
                return true;
            }
            const std::string raw = config.get(section, key);
            long long value = 0;
            if (!parseInteger(raw, value))
            {
                err = "[" + section + "] " + key + ": invalid integer '" + raw +
                      "'";
                return false;
            }
            if (value < minValue || value > maxValue)
            {
                err = "[" + section + "] " + key + ": out of range (" +
                      std::to_string(value) + ")";
                return false;
            }
            out = value;
            return true;
        }

        bool cfgRequiredInt(const Config& config, const std::string& section,
                            const std::string& key, long long minValue,
                            long long maxValue, long long& out,
                            std::string& err)
        {
            if (!config.has(section, key))
            {
                err = "[" + section + "] missing required key: " + key;
                return false;
            }
            return cfgInt(config, section, key, minValue, maxValue, 0, out,
                          err);
        }

        bool cfgBool(const Config& config, const std::string& section,
                     const std::string& key, bool defaultValue, bool& out,
                     std::string& err)
        {
            if (!config.has(section, key))
            {
                out = defaultValue;
                return true;
            }
            const std::string raw = config.get(section, key);
            if (!parseBoolean(raw, out))
            {
                err = "[" + section + "] " + key + ": invalid boolean '" + raw +
                      "'";
                return false;
            }
            return true;
        }

        Application::Application()
        {
            m_readRun = false;
            m_workRun = false;


            m_commManager = std::make_unique<CommanderManager>();

            m_interruption = std::make_unique<sys::Interruption>();

            m_packAssembler = std::make_unique<Device::PacketAssembler>([this](const Device::CmdProtocolPack& pack){
                // 将包数据拷并加入到队列中
                auto tmp = std::make_shared<Device::CmdProtocolPack>(pack);

                m_workMuxtex.lock();
                m_cmdList.emplace_back(std::move(tmp));
                m_workMuxtex.unlock();
            });
        }

        Application::~Application() = default;

        bool Application::initApp(const std::string& configPath)
        {
            std::string err;
            if (!Config::parseFile(configPath, m_appConfig, err))
            {
                return false;
            }

            return true;
        }

        int Application::run(const std::function<bool()>& shouldStop)
        {
            int res = 0;
            while(shouldStop())
            {
                
            };

            return res;
        }

        void Application::onInterruption() { m_readCV.notify_all(); }

        void Application::replyAnswer(const std::vector<uint8_t>& pack)
        {
            const uint32_t len = pack.size();
            const uint32_t regOffsetWC = 0; // 可写数据量寄存器地址偏移
            const uint32_t regOffsetW = 0;  // usb写寄存器地址偏移
            const uint8_t width = 4;
            constexpr uint32_t dataUintSize = sizeof(uint32_t);
            auto mmap = m_commManager->regHandle();
            const uint8_t* dataPtr = pack.data();

            uint32_t canWriteCount = 0;
            uint32_t position = 0;

            while (position < len)
            {
                // 读取可写数量
                if (!mmap->read(regOffsetWC, canWriteCount, width))
                {
                    continue;
                }

                uint32_t writeIndex = 0;
                while (canWriteCount - writeIndex < width)
                {
                    if (!mmap->write(regOffsetW, *(dataPtr + writeIndex)))
                    {
                        break;
                    }
                    writeIndex += dataUintSize;
                }

                position += writeIndex;
            }
        }

        void Application::readCmdDataThread()
        {
            constexpr uint8_t width = sizeof(uint32_t);
            const uint32_t maxInterval = 0; // TODO 替换成配置文件中的间隔
            const uint32_t regOffsetRC = 0; // 可读数据量寄存器地址偏移
            const uint32_t regOffsetR = 0;  // usb读取寄存器地址偏移

            auto mmap = m_commManager->regHandle();

            uint32_t canReadCount = 0;
            auto start = std::chrono::steady_clock::now();
            std::vector<uint8_t> buffer;

            while (m_readRun)
            {
                // 读取可读数量
                if (!mmap->read(regOffsetRC, canReadCount))
                {
                    continue;
                }

                if (canReadCount == 0)
                { // 无可读数据

                    if (std::chrono::duration_cast<std::chrono::milliseconds>(
                            start - std::chrono::steady_clock::now())
                            .count() >= maxInterval)
                    { // 一段时间无可读数据直接睡眠
                        std::unique_lock<std::mutex> lock(m_readMuxtex);
                        m_readCV.wait(lock);
                        start = std::chrono::steady_clock::now();
                    }
                    else
                    {
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    }

                    continue;
                }
                start = std::chrono::steady_clock::now();

                // 读取指定数量数据
                if (buffer.size() < canReadCount)
                {
                    buffer.resize(canReadCount);
                }

                uint32_t position = 0;
                while (canReadCount - position > width)
                {
                    if (!mmap->read(regOffsetR, *(uint32_t*)(buffer.data() + position)))
                    {
                        break;
                    }
                    position += width;
                }

                // 拼包
                m_packAssembler->append(buffer.data(), canReadCount);
                m_packAssembler->parse();

                // TODO 在回调中将包数据添加到包队列中

            }
        }

        void Application::cmdWorkThread()
        {
            const uint32_t maxInterval = 0; // 最大时间间隔

            auto start = std::chrono::steady_clock::now();

            std::shared_ptr<dev::ProtocolPack> pack = nullptr;

            while (m_workRun)
            {
                // ?? 是否需要两把锁，一个管队列 一个管该线程的睡眠与唤醒
                std::unique_lock<std::mutex> lock(m_workMuxtex);
                if (m_cmdList.empty())
                {
                    if (std::chrono::duration_cast<std::chrono::milliseconds>(
                            start - std::chrono::steady_clock::now())
                            .count() >= maxInterval)
                    {
                        m_readCV.wait(
                            lock, [this]()
                            { return !m_cmdList.empty() || !m_workRun; });

                        start = std::chrono::steady_clock::now();
                    }
                    else
                    {
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    }

                    continue;
                }
                else
                {
                    pack = m_cmdList.front();
                    m_cmdList.pop_front();
                    lock.unlock();
                }

                // 处理包
                auto cmd = m_commManager->dispatch(pack);

                if (cmd != nullptr)
                {
                    auto ackPacl = cmd->execute(pack);
                    cmd = nullptr; // 释放接收包内存

                    // 回复ack
                    if(ackPacl.empty())
                    {
                        replyAnswer(ackPacl);
                    }
                }
            }
        }
    } // namespace app
} // namespace gzs
