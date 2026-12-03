#pragma once
#include "U3VCommand.h"

namespace device
{
    /**
     * @brief 下发控制命令包装类
     * Prefix(4 Bytes + CCD(8 Bytes) + SCD(12 Bytes)) = 24Bytes
     */
    class U3VWriteCommand : public U3VCommand
    {
    public:
        U3VWriteCommand();
        U3VWriteCommand(uint8_t* data, size_t length, std::function<void(uint8_t*)> destruct);
        
        virtual ~U3VWriteCommand();

    public:
        // ------------属性访问------------

        /**
         * @brief 初始化包头
         * 
         */
        void initPackHead();

        /**
         * @brief 命令标志
         * 0x4000: 请求设备返回ACK
         * 0x0000: 不请求ACK
         */
        void flags(const uint16_t flags);

        /**
         * @brief 命令ID
         * 0x0800: 读取命令
         * 0x0801: 读取回复ACK
         * 0x0802: 写命令
         * 0x0803: 写回复ACK
         */
        void commandId(const uint16_t ID);

        /**
         * @brief 表示 SCD 的长度，不包含前面的 Prefix 和 CCD
         * 
         */
        void length(const uint16_t length);

        /**
         * @brief 用于将设备返回的 ACK 与之前发送的命令对应起来。
         * 
         */
        void requestId(const uint16_t requestId);

        /**
         * @brief 填充具体数据
         * 
         * @param RegisterAddress 寄存器地址
         * @param length 读取长度
         * @param Reserved 预留
         */
        void specificData(const uint64_t RegisterAddress, const uint16_t length, const uint16_t Reserved = 0);
    };
}