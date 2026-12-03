#include "include/internal/usb3/U3VPackBase.h"

namespace device
{
    U3VPackBase::U3VPackBase()
        : gzs::dev::ProtocolPack()
    {
    }

    U3VPackBase::U3VPackBase(std::vector<uint8_t>&& data)
        : gzs::dev::ProtocolPack()
    {
        fromData(std::move(data));
    }

    U3VPackBase::U3VPackBase(const U3VPackBase& other)
        : gzs::dev::ProtocolPack()
    {
        m_rawData.assign(m_rawData.begin(), m_rawData.end());
    }

    U3VPackBase::U3VPackBase(U3VPackBase&& other)
    {
        m_rawData = std::move(other.m_rawData);
    }

    U3VPackBase::~U3VPackBase()
    {
        clear();
    }

    void U3VPackBase::fromData(const std::vector<uint8_t>& data)
    {
        clear();
        
        m_rawData.assign(m_rawData.begin(), m_rawData.end());
    }

    void U3VPackBase::fromData(std::vector<uint8_t>&& data)
    {
        clear();

        m_rawData = std::move(data);
    }

    void U3VPackBase::clear()
    {
        m_rawData.clear();
    }

    void U3VPackBase::appendData(const std::vector<uint8_t>& data)
    {
        m_rawData.insert(m_rawData.end(), data.begin(), data.end());
    }

    std::vector<uint8_t> U3VPackBase::toData() const
    {
        return m_rawData;
    }

    uint8_t* U3VPackBase::data()
    {
        return m_rawData.data();
    }

    const uint8_t* U3VPackBase::data() const
    {
        return m_rawData.data();
    }

    size_t U3VPackBase::dataLength() const
    {
        return m_rawData.size();
    }

    void U3VPackBase::operator=(const U3VPackBase& other)
    {
        m_rawData.assign(other.m_rawData.begin(), other.m_rawData.end());
    }
}