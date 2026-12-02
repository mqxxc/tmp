#include "include/internal/usb3/U3VReadCommand.h"

namespace device
{
    bool U3VReadCommand::checkPrefix() const
    {
        if(m_rawData == nullptr)
        {
            return false;
        }

        uint32_t prefix = 0x0;
        memcpy((char*)&prefix, m_rawData, 4);

        return prefix == c_Prefix;
    }

    uint16_t U3VReadCommand::status() const
    {
        if(m_rawData == nullptr)
        {
            return 0x0;
        }

        uint16_t status = 0x0;
        memcpy((char*)&status, m_rawData + 4, 2);

        return status;
    }

    uint16_t U3VReadCommand::commandID() const
    {
        if(m_rawData == nullptr)
        {
            return 0x0;
        }

        uint16_t commandID = 0x0;
        memcpy((char*)&commandID, m_rawData + 6, 2);

        return commandID;
    }

    uint16_t U3VReadCommand::length() const
    {
        if(m_rawData == nullptr)
        {
            return 0x0;
        }

        uint16_t length = 0x0;
        memcpy((char*)&length, m_rawData + 8, 2);

        return length;
    }
    
    uint16_t U3VReadCommand::ACKID() const
    {
        if(m_rawData == nullptr)
        {
            return 0x0;
        }

        uint32_t ACKID = 0x0;
        memcpy((char*)&ACKID, m_rawData + 10, 2);

        return ACKID;
    }

    std::vector<uint8_t> U3VReadCommand::payload() const
    {
        if(m_rawData == nullptr)
        {
            return {};
        }

        uint16_t length = this->length();
        if(length == 0)
        {
            return {};
        }

        std::vector<uint8_t> ret(length, 0x0);

        memcpy(ret.data(), m_rawData + 12, length);

        return ret;
    }
}