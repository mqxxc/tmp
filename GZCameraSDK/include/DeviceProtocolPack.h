#ifndef _PROTOCOL_PACK_H_
#define _PROTOCOL_PACK_H_

#include <cstdint>
#include <cstring>
#include <list>
#include <vector>

// 取消编译器自动内存对齐，确保结构体紧凑（1字节对齐）
#pragma pack(push, 1)

namespace gzs::dev
{
    constexpr uint8_t cFrameVersion = 0x01;      //帧协议版本
    constexpr uint16_t cSyncCode = 0xAA66;       // 同步码
    // ================= 帧头定义 (固定 128 字节) =================
    struct FrameHeader 
    {
        union
        {
            struct
            {
                uint16_t sync_code;      // 同步码  - 2字节
                uint8_t  version;        // 协议版本 - 1字节
                uint8_t  msg_type;       // 报文类型 - 1字节
                uint32_t cmd;            // 命令码 CMD - 4字节
                uint32_t payload_len;    // 包体长度 - 4字节
                uint16_t seq;            // 序列号 SEQ - 2字节
                uint8_t  status;         // 状态码 - 1字节
                uint8_t  flags;          // 标志位 - 1字节
                uint8_t  reserved[112];  // 预留 - 112字节
            };
            char raw[128];
        };
        
        FrameHeader();
        ~FrameHeader() = default;
        FrameHeader(const FrameHeader& other);
        FrameHeader(FrameHeader&& other) = delete;
    };

    // ================= TLV 结构定义 =================
    struct TlvSegment
    {
        uint32_t tag = 0x0000;              // 2字节 
        uint16_t length = 0x00;             // 2字节 
        std::vector<uint8_t> value = {};    // 长度由length提供 

        TlvSegment() = default;
        ~TlvSegment() = default;
        TlvSegment(const TlvSegment& other);
        TlvSegment(TlvSegment&& other);
    };

    // ================= 数据包定义 =================
    struct ProtocolPack
    {
        FrameHeader header = {};            // 帧头 
        std::list<TlvSegment> values = {};  // 包体数据 
        uint16_t crc16 = 0x00;              // 尾部校验 

        ProtocolPack() = default;
        ProtocolPack(const std::vector<uint8_t>& data); 
        ~ProtocolPack() = default;
        ProtocolPack(const ProtocolPack& other); 
        ProtocolPack(ProtocolPack&& other);

        std::vector<uint8_t> toData() const;
        void fromData(const std::vector<uint8_t>& data);
    };

    constexpr size_t cProtocolPackHeadSize = sizeof(FrameHeader);
    constexpr size_t cTailCRCSize = sizeof(uint16_t);
    constexpr size_t cPackOtherSize = cProtocolPackHeadSize + cTailCRCSize;

    // ================= 报文类型 =================
    constexpr uint8_t cRequest = 0x01;              // 请求 
    constexpr uint8_t cResponse = 0x02;             // 响应


    // ================= 标志位 =================
    //预留


    // ================= 命令码 =================
    constexpr uint32_t cSetValue = 0x0001;         // 写参数(包体需要传入需要读取的参数ID,value部分填实际值)
    constexpr uint32_t cGetValue = 0x0002;         // 读参数(包体需要传入需要读取的参数ID,value部分填0)
    constexpr uint32_t cBehavior = 0x0003;         // 下发行为动作(包体需要传入行为ID,value部分填0)


    // ================= 状态码 =================
    constexpr uint8_t cSuccess = 0x0;               // 成功
    constexpr uint8_t cGeneralError = 0x1;          // 通用错误码
    constexpr uint8_t cUnsupportedErrors = 0x2;     // 不支持的命令
    constexpr uint8_t cParameterError = 0x3;        // 参数错误
    constexpr uint8_t cExecutionFailed = 0x4;       // 执行失败


    // ================= 参数ID =================

    // 设置参数ID
    constexpr uint32_t cTriggerSource = 0x0001;     // 触发源 
    constexpr uint32_t cExposureTime = 0x0002;      // 曝光时间 
    constexpr uint32_t cFrameRate = 0x0003;         // 帧率 
    constexpr uint32_t cFrameFormat = 0x0004;       // 帧图像格式(诸如RGB等)
    constexpr uint32_t cGamma = 0x0005;             // gamma值
    constexpr uint32_t cRotateImage = 0x0006;       // 图像旋转角度 
    constexpr uint32_t cTriggerMode = 0x0007;       // 触发模式 

    // 下发行为ID 
    constexpr uint32_t cDataStream = 0x0001;          // 数据流(0:off, 1:on)下位机开启连续触发模式
    constexpr uint32_t cSoftTriggerOnce = 0x0002;     // 软触发一次
    //constexpr uint16_t c
}

#pragma pack(pop) // 恢复默认内存对齐
#endif