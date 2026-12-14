#include "RegInternalization.h"
#include "platform/MmapRegisterBackend.h"
#include <fstream>
#include <vector>

namespace gzs
{
    namespace app
    {
        constexpr char c_sensorA[] = "sensor_a.raw";
        constexpr char c_sensorB[] = "sensor_b.raw";
        constexpr char c_sensorSPIA[] = "sensor_spi_a.raw";
        constexpr char c_sensorSPIB[] = "sensor_spi_b.raw";

        RegInternalization::RegInternalization(
            std::shared_ptr<sys::MmapRegisterBackend> mmap)
        {
            m_mmap = mmap;
        }

        void RegInternalization::setRegParagraph(const RegLayoutInfo& info)
        {
            m_regInfo = info;
        }

        bool RegInternalization::toFile(const std::string& filePath)
        {
            if (filePath.empty() || m_mmap == nullptr)
            {
                return false;
            }

            // sensor A
            std::vector<uint8_t> buffer;

            std::ofstream file;
            file.open(filePath + "/" + c_sensorA, std::ios::out | std::ios::binary);
            if (file.is_open())
            {
                buffer.resize(m_regInfo.sensorLen);
                if (m_mmap->readBytes(m_regInfo.sensorAOffset, buffer.data(),
                                      m_regInfo.sensorLen, m_regInfo.regWidth))
                {
                    file.write((char*)buffer.data(), m_regInfo.sensorLen);
                }
                file.close();
            }

            // sensor B
            file.open(filePath + "/" + c_sensorB, std::ios::in | std::ios::binary);
            if (file.is_open())
            {
                buffer.resize(m_regInfo.sensorLen);
                if (m_mmap->readBytes(m_regInfo.sensorBOffset, buffer.data(),
                                      m_regInfo.sensorLen, m_regInfo.regWidth))
                {
                    file.write((char*)buffer.data(), m_regInfo.sensorLen);
                }
                file.close();
            }

            // sensor A spi
            file.open(filePath + "/" + c_sensorSPIA, std::ios::in | std::ios::binary);
            if (file.is_open())
            {
                buffer.resize(m_regInfo.sensorSPILen);
                if (m_mmap->readBytes(m_regInfo.sensorSPIAOffset, buffer.data(),
                                      m_regInfo.sensorLen, m_regInfo.regWidth))
                {
                    file.write((char*)buffer.data(), m_regInfo.sensorLen);
                }
                file.close();
            }

            // sensor B spi
            file.open(filePath + "/" + c_sensorSPIB, std::ios::in | std::ios::binary);
            if (file.is_open())
            {
                buffer.resize(m_regInfo.sensorSPILen);
                if (m_mmap->readBytes(m_regInfo.sensorSPIBOffset, buffer.data(),
                                      m_regInfo.sensorLen, m_regInfo.regWidth))
                {
                    file.write((char*)buffer.data(), m_regInfo.sensorLen);
                }
                file.close();
            }

            return true;
        }

        bool RegInternalization::initRegFromFile(const std::string& filePath)
        {
            if (filePath.empty() || m_mmap == nullptr)
            {
                return false;
            }

            // sensor A
            std::ifstream file;
            std::vector<uint8_t> buffer;

            file.open(filePath + "/" + c_sensorA, std::ios::in | std::ios::binary);
            if (file.is_open())
            {
                buffer.resize(m_regInfo.sensorLen);
                file.read((char*)buffer.data(), m_regInfo.sensorLen);
                m_mmap->writeBytes(m_regInfo.sensorAOffset, buffer.data(), m_regInfo.sensorLen);

                file.close();
            }

            // sensor B
            file.open(filePath + "/" + c_sensorB, std::ios::in | std::ios::binary);
            if (file.is_open())
            {
                buffer.resize(m_regInfo.sensorLen);
                file.read((char*)buffer.data(), m_regInfo.sensorLen);
                m_mmap->writeBytes(m_regInfo.sensorBOffset, buffer.data(), m_regInfo.sensorLen);

                file.close();
            }

            // sensor spi A
            file.open(filePath + "/" + c_sensorSPIA, std::ios::in | std::ios::binary);
            if (file.is_open())
            {
                buffer.resize(m_regInfo.sensorLen);
                file.read((char*)buffer.data(), m_regInfo.sensorLen);
                m_mmap->writeBytes(m_regInfo.sensorSPIAOffset, buffer.data(), m_regInfo.sensorLen);

                file.close();
            }

            // sensor spi B
            file.open(filePath + "/" + c_sensorSPIB, std::ios::in | std::ios::binary);
            if (file.is_open())
            {
                buffer.resize(m_regInfo.sensorLen);
                file.read((char*)buffer.data(), m_regInfo.sensorLen);
                m_mmap->writeBytes(m_regInfo.sensorSPIBOffset, buffer.data(), m_regInfo.sensorLen);

                file.close();
            }

            return true;
        }
    } // namespace app
} // namespace gzs