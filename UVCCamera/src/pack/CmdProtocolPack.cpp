#include "pack/CmdProtocolPack.h"
#include <cstring>

namespace Device
{
    bool CmdProtocolPack::checkSyncCode() const
    {
        return m_header.syncCode == cSyncCode;
    }

    bool CmdProtocolPack::checkPackVersion() const
    {
        return m_header.version == cFrameVersion;
    }

    uint8_t CmdProtocolPack::msgType() const
    {
        return m_header.msgType;
    }

    uint32_t CmdProtocolPack::cmdCode() const
    {
        return m_header.cmd;
    }

    uint32_t CmdProtocolPack::payloadLen() const
    {
        return m_header.payloadLen;
    }

    uint16_t CmdProtocolPack::packSeq() const
    {
        return m_header.seq;
    }

    uint8_t CmdProtocolPack::statusCode() const
    {
        return m_header.status;
    }

    uint8_t CmdProtocolPack::flags() const
    {
        return m_header.flags;
    }

    const std::vector<TlvSegment> CmdProtocolPack::values() const
    {
        return m_payloads;
    }

    bool CmdProtocolPack::checkCRC() const
    {
        // TODO 暂不做校验，后续可能要做整包校验
        return true;
    }

    void CmdProtocolPack::initHead()
    {
        m_header.syncCode = cSyncCode;

        m_header.version = cFrameVersion;
    }

    void CmdProtocolPack::msgType(const uint8_t type)
    {
        m_header.msgType = type;
    }

    void CmdProtocolPack::cmdCode(const uint32_t code)
    {
        m_header.cmd = code;
    }

    void CmdProtocolPack::packSeq(const uint16_t seq)
    {
        m_header.seq = seq;
    }

    void CmdProtocolPack::statusCode(const uint8_t code)
    {
        m_header.status = code;
    }

    void CmdProtocolPack::flags(const uint8_t flags)
    {
        m_header.flags = flags;
    }

    void CmdProtocolPack::values(const std::list<TlvSegment>& values)
    {
        m_payloads.assign(values.begin(), values.end());
    }

    void CmdProtocolPack::fromData(const std::vector<uint8_t>& data)
    {
        fromData(data.data(), data.size());
    }

    void CmdProtocolPack::fromData(std::vector<uint8_t>&& data)
    {
        fromData(data.data(), data.size());
    }

    void CmdProtocolPack::fromData(const uint8_t* data, size_t len)
    {
        if(len < c_cmdHeaderSize + 2)
        {   // 数据长度不足头长度 + 尾部crc校验  
            return;
        }

        memcpy(m_header.raw, data, c_cmdHeaderSize);

        // 解析tlv
        for(size_t i = c_cmdHeaderSize; i < len- 2;)
        {
            TlvSegment tlv;
            uint16_t len = 0x00;

            memcpy(&tlv.tag, data + i, sizeof(uint32_t));
            i += sizeof(uint32_t);
            memcpy(&len, data + i, sizeof(uint16_t));
            i += sizeof(uint16_t);
            if(len > 0)
            {
                tlv.value.assign(data + i, data + i + len);
                i += len;
            }
            m_payloads.emplace_back(tlv);
        }
        
        memcpy(&m_packCRC16, data + len - 3, 2);
    }

    std::vector<uint8_t> CmdProtocolPack::toData() const
    {
        std::vector<uint8_t> res;
        res.resize(c_cmdHeaderSize);
        memcpy(res.data(), m_header.raw, c_cmdHeaderSize);

        std::vector<uint8_t> tl;
        tl.resize(sizeof(uint32_t) + sizeof(uint16_t), 0x00);
        for(auto& it : m_payloads)
        {
            memcpy(tl.data(), &it.tag, sizeof(uint32_t));
            tl[sizeof(uint32_t)] = ((uint16_t)it.value.size()) & 0xF0;
            tl[sizeof(uint32_t) + 1] = ((uint16_t)it.value.size()) & 0x0F;

            res.insert(res.end(), tl.begin(), tl.end());
            res.insert(res.end(), it.value.begin(), it.value.end());
        }

        res.emplace_back(m_packCRC16 & 0xF0);
        res.emplace_back(m_packCRC16 & 0x0F);
        return res;
    }

    uint8_t* CmdProtocolPack::data()
    {
        return nullptr;
    }

    const uint8_t* CmdProtocolPack::data() const
    {
        return nullptr;
    }

    size_t CmdProtocolPack::dataLength() const
    {
        size_t len = c_cmdHeaderSize + 2;

        for(auto& it : m_payloads)
        {
            len += it.value.size();
        }

        return len;
    }

    void CmdProtocolPack::clear()
    {
        memset(m_header.raw, 0x00, c_cmdHeaderSize);

        m_payloads.clear();
        memset(&m_packCRC16, 0x00, sizeof(uint16_t));
    }

    bool CmdProtocolPack::isValid() const
    {
        return msgType() != 0x00;
    }

    // ================= TLV 结构定义 =================
    TlvSegment::TlvSegment(const TlvSegment& other)
    {
        tag = other.tag;
        value.assign(other.value.begin(), other.value.end());
    }

    TlvSegment::TlvSegment(uint32_t tag, const std::vector<uint8_t> value)
    {
        this-> tag = tag;
        this->value.assign(value.begin(), value.end());
    }
    
    TlvSegment::TlvSegment(TlvSegment&& other)
    {
        tag = other.tag;
        value = std::move(other.value);

        other.tag = 0x0000;
        other.value.reserve(0);
    }

    void TlvSegment::operator=(const TlvSegment& other)
    {
        tag = other.tag;
        value.assign(other.value.begin(), other.value.end());
    }

    void TlvSegment::operator=(TlvSegment&& other)
    {
        tag = other.tag;
        value = std::move(other.value);

        other.tag = 0x00;
    }

    EPropertyType checkPropertyType(uint32_t key)
    {
        EPropertyType type = eUnknown;
        switch(key)
        {
            case cTriggerSource:
            {

            }break;
            default:break;
        }

        return type;
    }
}