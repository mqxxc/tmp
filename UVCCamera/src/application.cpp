#include "application.h"

#include "RegInternalization.h"
#include "command/CommanderBase.h"
#include "platform/MmapRegisterBackend.h"

#include <climits>
#include <thread>

namespace gzs
{
    namespace app
    {
        constexpr char c_uioPath[] = "/dev/uio0";
        constexpr char c_mmapPath[] = "/dev/mem";

        Application::Application()
        {
            m_workRun = false;

            m_commManager = std::make_unique<CommanderManager>();

            m_interruption = std::make_unique<sys::Interruption>();

            m_regHand = std::make_unique<sys::MmapRegisterBackend>();

            m_packAssembler = std::make_unique<Device::PacketAssembler>(
                [this](const Device::CmdProtocolPack& pack)
                {
                    // 将包数据拷并加入到队列中
                    auto tmp = std::make_shared<Device::CmdProtocolPack>(pack);

                    m_workMuxtex.lock();
                    m_cmdList.emplace_back(std::move(tmp));
                    m_workMuxtex.unlock();
                });

            m_commManager->setRegHand(m_regHand);
        }

        Application::~Application()
        {
            m_workRun = false;
            m_workCV.notify_all();
            if (m_workThread.joinable())
            {
                m_workThread.join();
            }
        }

        bool Application::initApp(const std::string& configPath)
        {
            // 读取软件配置初始化参数
            m_appConfig = std::make_unique<cmf::ModernIni>(configPath);
            if (m_appConfig->isLoaded())
            {
                return false;
            }

            // 开启寄存器地址映射
            return m_regHand->open(
                c_mmapPath,
                m_appConfig->getValueOrDefault("mmap", "base", 0x43C00000),
                m_appConfig->getValueOrDefault("mmap", "size", 0x00100010));
        }

        bool Application::initRegister(const std::string& regDirPath)
        {
            // 读取寄存器缓存配置并初始化对应寄存器值
            m_regConfigDirPath = regDirPath;

            if (m_appConfig == nullptr)
            {
                return false;
            }

            auto sensorLen = m_appConfig->getValue<int>("mmap", "sensor_Len");
            auto sensorSPILen =
                m_appConfig->getValue<int>("mmap", "sensor_spi_Len");
            auto sensorAOffset = m_appConfig->getValue<int>("mmap", "sensor_a");
            auto sensorSPIAPffset =
                m_appConfig->getValue<int>("mmap", "sensor_spi_a");
            auto sensorBOffset = m_appConfig->getValue<int>("mmap", "sensor_b");
            auto sensorSPIBPffset =
                m_appConfig->getValue<int>("mmap", "sensor_spi_b");

            if (!sensorLen.isValid() || !sensorSPILen.isValid() ||
                !sensorAOffset.isValid() || !sensorSPIAPffset.isValid() ||
                !sensorBOffset.isValid() || !sensorSPIBPffset.isValid())
            {
                return false;
            }

            RegInternalization config(m_commManager->regHandle());
            config.setRegParagraph(
                { static_cast<uint32_t>(sensorAOffset.value()),
                  static_cast<uint32_t>(sensorBOffset.value()),
                  static_cast<uint32_t>(sensorSPIAPffset.value()),
                  static_cast<uint32_t>(sensorSPIBPffset.value()),
                  static_cast<uint32_t>(sensorLen.value()),
                  static_cast<uint32_t>(sensorSPILen.value()) });
            return config.initRegFromFile(regDirPath);
        }

        int Application::run(const std::function<bool()>& shouldStop)
        {
            int res = 0;
            // 开启处理命令线程
            m_workThread = std::thread(&Application::cmdWorkThread, this);

            // 开启中断监听线程
            m_interruption->registerUIO(
                c_uioPath, true, std::bind(&Application::onInterruption, this));
            m_interruption->startListen();

            readCmdDataThread(shouldStop);

            return res;
        }

        void Application::onInterruption() { m_readCV.notify_all(); }

        void Application::replyAnswer(const std::vector<uint8_t>& pack)
        {
            const uint32_t len = pack.size();
            uint32_t regOffsetWC = m_appConfig->getValueOrDefault(
                "mmap", "usb_w_count",
                0x100000); // 可写数据量寄存器地址偏移
            uint32_t regOffsetW = m_appConfig->getValueOrDefault(
                "mmap", "usb_w",
                0x10000C); // usb写寄存器地址偏移
            const uint8_t width = m_appConfig->getValueOrDefault(
                "app", "reg_unit_width",
                4);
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

        void
        Application::readCmdDataThread(const std::function<bool()>& shouldStop)
        {
            constexpr uint8_t width = sizeof(uint32_t);
            const uint32_t maxInterval = m_appConfig->getValueOrDefault(
                "app", "max_read_interval",
                500); // 最大允许读取usb无数据时间间隔单位ms
            uint32_t regOffsetRC = m_appConfig->getValueOrDefault(
                "mmap", "usb_r_count",
                0x100004); // 可读数据量寄存器地址偏移
            uint32_t regOffsetR = m_appConfig->getValueOrDefault(
                "mmap", "usb_r",
                0x100008); // usb读取寄存器地址偏移

            auto mmap = m_commManager->regHandle();

            uint32_t canReadCount = 0;
            auto start = std::chrono::steady_clock::now();
            std::vector<uint8_t> buffer;

            while (shouldStop())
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
                        std::this_thread::sleep_for(
                            std::chrono::milliseconds(10));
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
                    if (!mmap->read(regOffsetR,
                                    *(uint32_t*)(buffer.data() + position)))
                    {
                        break;
                    }
                    position += width;
                }

                // 拼包
                m_packAssembler->append(buffer.data(), canReadCount);
                m_packAssembler->parse();

                // 在回调中将包数据添加到包队列中
            }
        }

        void Application::cmdWorkThread()
        {
            const uint32_t maxInterval = m_appConfig->getValueOrDefault(
                "app", "max_read_interval", 500); // 最大时间间隔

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
                        std::this_thread::sleep_for(
                            std::chrono::milliseconds(10));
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
                    if (ackPacl.empty())
                    {
                        replyAnswer(ackPacl);
                    }
                }
            }
        }
    } // namespace app
} // namespace gzs
