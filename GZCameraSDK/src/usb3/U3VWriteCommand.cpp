#include "include/internal/usb3/U3VWriteCommand.h"

namespace device
{
    const size_t c_PackLength = 24;

    U3VWriteCommand::U3VWriteCommand()
        : U3VCommand()
    {
    }

    U3VWriteCommand::U3VWriteCommand(uint8_t* data, size_t length, std::function<void(uint8_t*)> destruct)
        : U3VCommand(data, length, destruct)
    {
    }
    
    U3VWriteCommand::~U3VWriteCommand()
    {
    }


    void U3VWriteCommand::initPackHead()
    {
        if(m_rawData != nullptr)
        {
            if(m_length == c_PackLength)
            {
                return;
            }

            delete[] m_rawData;
        }

        m_length = c_PackLength;
        m_rawData = new uint8_t[m_length];

        if(m_ref == nullptr)
        {
            m_ref = std::make_shared<uint8_t>(0x00);
        }

        memcpy(m_rawData, (uint8_t*)&c_Prefix, sizeof(c_Prefix));

    }

    void U3VWriteCommand::flags(const uint16_t flags)
    {
        if(m_rawData != nullptr)
        {
            memcpy(m_rawData + 4, (char*)&flags, sizeof(flags));
        }
    }

    void U3VWriteCommand::commandId(const uint16_t ID)
    {
        if(m_rawData != nullptr)
        {
            memcpy(m_rawData + 6, (char*)&ID, sizeof(ID));
        }
    }

    void U3VWriteCommand::length(const uint16_t length)
    {
        if(m_rawData != nullptr)
        {
            memcpy(m_rawData + 8, (char*)&length, sizeof(length));
        }
    }

    void U3VWriteCommand::requestId(const uint16_t requestId)
    {
        if(m_rawData != nullptr)
        {
            memcpy(m_rawData + 10, (char*)&requestId, sizeof(requestId));
        }
    }

    void U3VWriteCommand::specificData(const uint64_t RegisterAddress, 
        const uint16_t length, const uint16_t Reserved)
    {
        if(m_rawData != nullptr)
        {
            memcpy(m_rawData + 12, (char*)&RegisterAddress, sizeof(RegisterAddress));
            memcpy(m_rawData + 20, (char*)&Reserved, sizeof(Reserved));
            memcpy(m_rawData + 22, (char*)&length, sizeof(length));
        }
    }
}