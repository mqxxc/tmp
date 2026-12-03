#include "include/internal/usb3/U3VReadCommand.h"

namespace device
{
    U3VReadCommand::U3VReadCommand()
        : U3VPackBase()
    {
    }

    bool U3VReadCommand::checkPrefix() const
    {
        if(m_rawData.empty())
        {
            return false;
        }

        uint32_t prefix = 0x0;
        memcpy((char*)&prefix, m_rawData.data(), 4);

        return prefix == c_Prefix;
    }

    uint16_t U3VReadCommand::status() const
    {
        if(m_rawData.empty())
        {
            return 0x0;
        }

        uint16_t status = 0x0;
        memcpy((char*)&status, m_rawData.data() + 4, 2);

        return status;
    }

    uint16_t U3VReadCommand::commandID() const
    {
        if(m_rawData.empty())
        {
            return 0x0;
        }

        uint16_t commandID = 0x0;
        memcpy((char*)&commandID, m_rawData.data() + 6, 2);

        return commandID;
    }

    uint16_t U3VReadCommand::length() const
    {
        if(m_rawData.empty())
        {
            return 0x0;
        }

        uint16_t length = 0x0;
        memcpy((char*)&length, m_rawData.data() + 8, 2);

        return length;
    }
    
    uint16_t U3VReadCommand::ACKID() const
    {
        if(m_rawData.empty())
        {
            return 0x0;
        }

        uint32_t ACKID = 0x0;
        memcpy((char*)&ACKID, m_rawData.data() + 10, 2);

        return ACKID;
    }

    std::vector<uint8_t> U3VReadCommand::payload() const
    {
        if(m_rawData.empty())
        {
            return {};
        }

        uint16_t length = this->length();
        if(length == 0)
        {
            return {};
        }

        std::vector<uint8_t> ret(length, 0x0);

        memcpy(ret.data(), m_rawData.data() + 12, length);

        return ret;
    }
}