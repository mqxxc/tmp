#ifndef _PROTOCOL_PACK_H_
#define _PROTOCOL_PACK_H_
#include <vector>

constexpr uint32_t cSyncCode = 0xAA995566;

// 帧头中数据包类型定义
constexpr uint32_t cRegisterReporting = 0x00;
constexpr uint32_t cWriteRegister = 0x01;
constexpr uint32_t cReadRegister = 0x02;
constexpr uint32_t cImageFrameA = 0x03;
constexpr uint32_t cImageFrameB = 0x04;
constexpr uint32_t cResultFeedback = 0x05;

struct ProtocolPackHead
{
    union
    {
        struct
        {
            uint32_t syncCode;          // 同步码
            uint32_t type;              // 数据包类型
            uint32_t sendingSequence;   // 发送序
            uint32_t address;           // 地址
            uint32_t bodyLength;        // 包体大小
            uint32_t imgIndex;          // 图像序号
            uint64_t triggerTime;       // 触发时间
            uint32_t exposureValue;     // 曝光值
            uint16_t roiLeft;           // roi矩形左上角x值
            uint16_t roiWidth;          // roi矩形宽度
            uint16_t roiTop;            // roi矩形左上角y值
            uint16_t roiHeight;         // roi矩形高度
            uint8_t reserved[80];       // 预留
            uint32_t checksum;          // 校验和
        };
        char raw[128];
    };
};

struct ProtocolPack
{
    ProtocolPackHead head;          //帧头
    std::vector<uint8_t> body;      //载荷(4字节对齐)
    uint32_t crcValue;              //crc(预留)
};

constexpr size_t cProtocolPackHeadSize = sizeof(ProtocolPackHead);
constexpr size_t cTailCRCSize = sizeof(uint32_t);
constexpr size_t cPackOtherSize = cProtocolPackHeadSize + cTailCRCSize;

#endif