#pragma once
#include "include/ProtocolPack.h"

#include <cstdint>
#include <vector>
#include <list>

namespace Device
{
    // ================= TLV 结构定义 =================
    struct TlvSegment
    {
        uint32_t tag = 0x0000;              // 2字节 
        std::vector<uint8_t> value = {};    // 长度由length提供 

        TlvSegment() = default;
        TlvSegment(uint32_t tag, const std::vector<uint8_t>& value = {});
        TlvSegment(uint32_t tag, std::vector<uint8_t>&& value);
        ~TlvSegment() = default;
        TlvSegment(const TlvSegment& other);
        TlvSegment(TlvSegment&& other);
        void operator=(const TlvSegment& other);
        void operator=(TlvSegment&& other);
    };

    // ================= 控制指令包包装类 =================
    class CmdProtocolPack : public gzs::dev::ProtocolPack
    {
    public:
        CmdProtocolPack() = default;
        ~CmdProtocolPack() = default;

    public:
        // ================= 读取帧头 =================

        /**
         * @brief 检查帧包同步码是否合法
         * 
         * @return true 
         * @return false 
         */
        bool checkSyncCode() const;

        bool checkPackVersion() const;

        uint8_t msgType() const;

        uint32_t cmdCode() const;

        uint32_t payloadLen() const;

        uint16_t packSeq() const;

        uint8_t statusCode() const;

        uint8_t flags() const;

        // ================= 读取负载 =================
        const std::vector<TlvSegment> values() const;

        // ================= 读取帧尾 =================
        bool checkCRC() const;

    public:
        // ================= 写帧头 =================
        void initHead();
        void msgType(const uint8_t type);
        void cmdCode(const uint32_t code);
        void packSeq(const uint16_t seq);
        void statusCode(const uint8_t code);
        void flags(const uint8_t flags);

        // ================= 写负载 =================
        void values(const std::list<TlvSegment>& values);

    public:
        // ================= 虚函数实现 =================
        void fromData(const std::vector<uint8_t>& data) override;
        void fromData(std::vector<uint8_t>&& data) override;
        void fromData(const uint8_t* data, size_t len) override;
        std::vector<uint8_t> toData() const override;
        uint8_t* data() override;
        const uint8_t* data() const override;
        size_t dataLength() const override;
        void clear() override;
        bool isValid() const override;

    private:
        uint32_t countPayloadLen() const;

        // 头部固定128字节
        struct FrameHeader 
        {
            union
            {
                struct
                {
                    uint16_t syncCode;       // 同步码  - 2字节
                    uint8_t  version;        // 协议版本 - 1字节
                    uint8_t  msgType;        // 报文类型 - 1字节
                    uint32_t cmd;            // 命令码 CMD - 4字节
                    uint32_t payloadLen;     // 包体长度 - 4字节
                    uint16_t seq;            // 序列号 SEQ - 2字节
                    uint8_t  status;         // 状态码 - 1字节
                    uint8_t  flags;          // 标志位 - 1字节
                    uint8_t  reserved[112];  // 预留 - 110字节
                    uint16_t headCRC;        // 头部CRC - 2字节
                };
                char raw[128];
            };
        };

        FrameHeader m_header;
        // 负载可变长
        std::vector<TlvSegment> m_payloads;

        // CRC帧尾
        uint16_t m_packCRC16 = 0x00;          // 尾部校验 
    };
    
    enum EPropertyType
    {
        eUnknown,
        eInteger,
        eFloat,
        eBool,
        eEnum,
        eString
    };

    /**
     * @brief 根据给定的key返回属性对应的数据类型枚举 目前返回的数据后续可以改成设备返回清单的写法就无需拿key找类型了
     * 
     * @param key 属性的key
     * @return EPropertyType 属性一般的对应的数据类型
     */
    EPropertyType checkPropertyType(uint32_t key);

    

    // ================= 版本号和魔数 =================
    constexpr uint8_t cFrameVersion = 0x01;         // 帧协议版本
    constexpr uint16_t cSyncCode = 0xAA66;          // 同步码

    // ================= 报文类型 =================
    constexpr uint8_t cRequest = 0x01;              // 请求 
    constexpr uint8_t cResponse = 0x02;             // 响应


    // ================= 标志位 =================
    constexpr uint8_t cNoNeedACK = 0x00;            // 该请求无需返回ACK
    constexpr uint8_t cNeedACK = 0x01;              // 该请求需要返回ACK


    // ================= 命令码 =================
    constexpr uint32_t cSetValue = 0x01;            // 写参数(包体需要传入需要读取的参数ID,value部分填实际值)
    constexpr uint32_t cGetValue = 0x02;            // 读参数(包体需要传入需要读取的参数ID,value部分填0)
    constexpr uint32_t cBehavior = 0x03;            // 下发行为动作(包体需要传入行为ID,value部分填0)


    // ================= 状态码 =================
    constexpr uint8_t cSuccess = 0x00;               // 成功
    constexpr uint8_t cGeneralError = 0x01;          // 通用错误码
    constexpr uint8_t cUnsupportedErrors = 0x02;     // 不支持的命令
    constexpr uint8_t cParameterError = 0x03;        // 参数错误
    constexpr uint8_t cExecutionFailed = 0x04;       // 执行失败

    // ================= 辅助信息 =================
    constexpr size_t c_cmdSyncCodeSize = sizeof(cSyncCode);     // 同步码(魔数)长度
    constexpr size_t c_cmdHeaderSize = 128;                     // 包文头部长度
    constexpr size_t c_headCRCOffset = 126;                     // 头部CRC16偏移位置
    constexpr size_t c_lengthOffset = 8;                        // 长度便宜位置


    // ================= 参数ID =================

    // 设置参数ID
    constexpr uint32_t cTriggerSource = 0x01;        // 触发源 
    constexpr uint32_t cExposureTime = 0x02;         // 曝光时间 
    constexpr uint32_t cFrameRate = 0x03;            // 帧率 
    constexpr uint32_t cFrameFormat = 0x04;          // 帧图像格式(诸如RGB等)
    constexpr uint32_t cGamma = 0x05;                // gamma值
    constexpr uint32_t cRotateImage = 0x06;          // 图像旋转角度 
    constexpr uint32_t cTriggerMode = 0x07;          // 触发模式 

    // 下发行为ID 
    constexpr uint32_t cOpenDataStream = 0x01;       // 开启数据流,下位机开启连续触发模式
    constexpr uint32_t cStopDataStream = 0x02;       // 关闭数据流,下位机关闭连续触发模式
    constexpr uint32_t cSoftTriggerOnce = 0x03;      // 软触发一次
    //constexpr uint16_t c
}
