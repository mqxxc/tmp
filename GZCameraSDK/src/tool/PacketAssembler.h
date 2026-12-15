#pragma once
#include "include/internal/CmdProtocolPack.h"

#include <cstdint>
#include <cstddef>
#include <vector>
#include <functional>


namespace Device
{
    using PacketCallback = std::function<void(const CmdProtocolPack&)>;

    class PacketAssembler
    {
    public:
        // 构造函数
        explicit PacketAssembler(PacketCallback fun);
        ~PacketAssembler() = default;

        // 输入USB接收到的数据
        void append(const uint8_t* data, size_t size);

        // 清空缓存，重置解析状态
        void reset();

        // 获取当前缓存大小
        size_t bufferedSize() const;

        // 解析缓存
        void parse();

    private:

        // 查找Magic
        size_t findMagic() const;

        // 保留可能构成Magic的尾部字节
        void keepMagicTail();

        // 读取TotalLength
        uint32_t readLength() const;

        // 读取CRC16
        uint16_t readCRC16() const;

        // 验证Header
        bool validateHeader() const;

        // CRC16计算
        static uint16_t calculateCRC16(const uint8_t* data, size_t size);

    private:
        std::vector<uint8_t> m_buffer;                       // 接收缓存
        bool m_synchronized = false;                         // 是否已经找到并验证了当前包头

        PacketCallback m_packetCallback = nullptr;
    };
}