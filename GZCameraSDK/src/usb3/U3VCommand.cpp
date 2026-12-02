#include "include/internal/usb3/U3VCommand.h"

namespace device
{
    U3VCommand::U3VCommand()
        : gzs::dev::ProtocolPack()
    {
        m_ref = std::make_shared<uint8_t>(0x00);
    }

    U3VCommand::U3VCommand(uint8_t* data, size_t length, std::function<void(uint8_t*)> destruct)
        : gzs::dev::ProtocolPack(data, length, destruct)
    {
        fromData(data, length,destruct);
    }

    U3VCommand::U3VCommand(const U3VCommand& other)
    {
        m_rawData = other.m_rawData;
        m_length = other.m_length;
        m_destruct = other.m_destruct;

        m_ref = other.m_ref;
    }

    U3VCommand::U3VCommand(U3VCommand&& other)
    {
        m_rawData = other.m_rawData;
        m_length = other.m_length;
        m_destruct = other.m_destruct;

        other.m_ref.swap(m_ref);

        other.m_rawData = nullptr;
        other.m_length = 0;
        m_destruct = nullptr;
    }

    U3VCommand::~U3VCommand()
    {
        clear();
    }

    void U3VCommand::fromData(const std::vector<uint8_t>& data)
    {
        clear();
        m_ref = std::make_shared<uint8_t>(0x00);

        m_length = data.size();
        m_rawData = new uint8_t[m_length];
        memcpy(m_rawData, data.data(), m_length);
    }

    void U3VCommand::fromData(uint8_t* data, size_t length, std::function<void(uint8_t*)> destruct)
    {
        clear();
        m_ref = std::make_shared<uint8_t>(0x00);

        m_length = length;
        m_rawData = new uint8_t[m_length];
        memcpy(m_rawData, data, m_length);

        m_destruct = destruct;
    }

    void U3VCommand::clear()
    {
        if(m_ref != nullptr)
        {// 数据被委托ref计数清零
            bool needDestruct = m_ref.use_count() == 1;

            if(needDestruct)
            {
                if(m_destruct != nullptr)
                    m_destruct(m_rawData);
                else if(m_rawData != nullptr)
                    delete[] m_rawData;
            }
        }

        m_rawData = nullptr;
        m_length = 0;
    }

    std::vector<uint8_t> U3VCommand::toData() const
    {
        std::vector<uint8_t> res;
        res.resize(m_length, 0x00);

        memcpy(res.data(), m_rawData, m_length);
        return res;
    }

    uint8_t* U3VCommand::data()
    {
        return m_rawData;
    }

    const uint8_t* U3VCommand::data() const
    {
        return m_rawData;
    }

    size_t U3VCommand::dataLength() const
    {
        return m_length;
    }

    void U3VCommand::operator=(const U3VCommand& other)
    {
        m_rawData = other.m_rawData;
        m_length = other.m_length;
        m_destruct = other.m_destruct;
        m_ref = other.m_ref;
    }
}