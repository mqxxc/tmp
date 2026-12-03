#include "include/internal/usb3/U3VWriteCommand.h"

namespace device
{
    const size_t c_PackLength = 24;

    U3VWriteCommand::U3VWriteCommand()
        : U3VPackBase()
    {
    }

    void U3VWriteCommand::initPackHead()
    {
        if(m_rawData.capacity() != c_PackLength)
        {
            m_rawData.resize(c_PackLength, 0x0);
        }

        memcpy(m_rawData.data(), (char*)&c_Prefix, sizeof(c_Prefix));
    }

    void U3VWriteCommand::flags(const uint16_t flags)
    {
        if(!m_rawData.empty())
        {
            memcpy(m_rawData.data() + 4, (char*)&flags, sizeof(flags));
        }
    }

    void U3VWriteCommand::commandId(const uint16_t ID)
    {
        if(!m_rawData.empty())
        {
            memcpy(m_rawData.data() + 6, (char*)&ID, sizeof(ID));
        }
    }

    void U3VWriteCommand::length(const uint16_t length)
    {
        if(!m_rawData.empty())
        {
            memcpy(m_rawData.data() + 8, (char*)&length, sizeof(length));
        }
    }

    void U3VWriteCommand::requestId(const uint16_t requestId)
    {
        if(!m_rawData.empty())
        {
            memcpy(m_rawData.data() + 10, (char*)&requestId, sizeof(requestId));
        }
    }

    void U3VWriteCommand::specificData(const uint64_t RegisterAddress, 
        const uint16_t length, const uint16_t Reserved)
    {
        if(!m_rawData.empty())
        {
            memcpy(m_rawData.data() + 12, (char*)&RegisterAddress, sizeof(RegisterAddress));
            memcpy(m_rawData.data() + 20, (char*)&Reserved, sizeof(Reserved));
            memcpy(m_rawData.data() + 22, (char*)&length, sizeof(length));
        }
    }
}