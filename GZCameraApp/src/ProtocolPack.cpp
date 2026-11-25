#include "include/ProtocolPack.h"

namespace gzs::dev
{
    FrameHeader::FrameHeader()
    {
        std::memset(raw, 0x0, sizeof(FrameHeader));

        sync_code = cSyncCode;
        version = cFrameVersion; 
    }

    FrameHeader::FrameHeader(const FrameHeader&& other)
    {
        std::memcpy(this->raw, other.raw, sizeof(FrameHeader));
    }

    std::vector<uint8_t> ProtocolPackToData(const ProtocolPack& pack)
    {
        std::vector<uint8_t> res;

        res.resize(gzs::dev::cPackOtherSize + pack.header.payload_len);
        //帧头
        memcpy(res.data(), pack.header.raw, gzs::dev::cProtocolPackHeadSize);

        auto curIndex = res.data() + gzs::dev::cProtocolPackHeadSize;

        //包体
        for(auto& it : pack.values)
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

    ProtocolPack DataToProtocolPack(const std::vector<uint8_t>& data)
    {
        ProtocolPack pack;

        //crc16
        memcpy(&pack.crc16, data.data() + data.size() - sizeof(pack.crc16) , sizeof(pack.crc16));
        //TODO校验


        //帧头
        auto curIndex = data.data();
        memcpy(pack.header.raw, curIndex, cProtocolPackHeadSize);
        curIndex += cProtocolPackHeadSize;

        //数据包
        for(int i = 0; i < pack.header.payload_len; ++i)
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
        
        return pack;
    }
}