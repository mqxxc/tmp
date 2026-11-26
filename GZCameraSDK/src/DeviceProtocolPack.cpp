#include "include/DeviceProtocolPack.h"

namespace gzs::dev
{
    // ================= FrameHeader =================
    FrameHeader::FrameHeader()
    {
        std::memset(raw, 0x0, sizeof(FrameHeader));

        sync_code = cSyncCode;
        version = cFrameVersion; 
    }

    FrameHeader::FrameHeader(const FrameHeader& other)
    {
        std::memcpy(this->raw, other.raw, sizeof(FrameHeader));
    }

    // ================= TLV 结构定义 =================
    TlvSegment::TlvSegment(const TlvSegment& other)
    {
        tag = other.tag;
        length = other.length;
        value.assign(other.value.begin(), other.value.end());
    }
    
    TlvSegment::TlvSegment(TlvSegment&& other)
    {
        tag = std::move(other.tag);
        length = other.length;
        value = std::move(other.value);

        other.tag = 0x0000;
        other.length = 0x00;
        other.value.reserve(0);
    }

    // ================= ProtocolPack =================
    ProtocolPack::ProtocolPack(const std::vector<uint8_t>& data)
    {
        fromData(data);
    }

    ProtocolPack::ProtocolPack(const ProtocolPack& other)
    {
        memcpy(header.raw, other.header.raw, gzs::dev::cProtocolPackHeadSize);
        values.assign(other.values.begin(), other.values.end());
        crc16 = other.crc16;
    }

    ProtocolPack::ProtocolPack(ProtocolPack&& other)
    {
        memcpy(header.raw, other.header.raw, gzs::dev::cProtocolPackHeadSize);
        values = std::move(other.values);
        crc16 = other.crc16;

        std::memset(other.header.raw, 0x0, sizeof(FrameHeader));
        values.resize(0);
        crc16 = 0x00;
    }

    std::vector<uint8_t> ProtocolPack::toData() const
    {
        std::vector<uint8_t> res;

        res.resize(gzs::dev::cPackOtherSize + header.payload_len);
        //帧头
        memcpy(res.data(), header.raw, gzs::dev::cProtocolPackHeadSize);

        auto curIndex = res.data() + gzs::dev::cProtocolPackHeadSize;

        //包体
        for(auto& it : values)
        {
            memcpy(curIndex, &it.tag, sizeof(it.tag));
            curIndex += sizeof(it.tag);
            memcpy(curIndex, &it.length, sizeof(it.length));
            curIndex += sizeof(it.length);

            if(!it.value.empty())
            {
                int size = sizeof(uint8_t) * it.value.size();
                memcpy(curIndex, it.value.data(), size);
                curIndex += size;
            }
        }

        //crc16
        memset(curIndex, 0x0, sizeof(uint16_t));
        
        return res;
    }

    void ProtocolPack::fromData(const std::vector<uint8_t>& data)
    {
        //crc16
        memcpy(&crc16, data.data() + data.size() - sizeof(crc16) , sizeof(crc16));
        //TODO校验

        //帧头
        auto curIndex = data.data();
        memcpy(header.raw, curIndex, cProtocolPackHeadSize);
        curIndex += cProtocolPackHeadSize;

        //数据包
        for(int i = 0; i < header.payload_len; ++i)
        {
            TlvSegment tmp;

            memcpy(&tmp.tag, curIndex, sizeof(tmp.tag));
            i += sizeof(tmp.tag);
            curIndex += sizeof(tmp.tag);

            memcpy(&tmp.length, curIndex, sizeof(tmp.length));
            i += sizeof(tmp.length);
            curIndex += sizeof(tmp.length);

            memcpy(tmp.value.data(), curIndex, tmp.length);
            i += tmp.length;
            curIndex += tmp.length;
        }
    }
}