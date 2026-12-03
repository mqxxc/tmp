#pragma once
#include "U3VCommand.h"

namespace device
{
    class U3VReadCommand : public U3VPackBase
    {
    public:
        U3VReadCommand();
        U3VReadCommand(uint8_t* data, size_t length, std::function<void(uint8_t*)> destruct);
        
        virtual ~U3VReadCommand();

    public:
        // ------------属性访问------------
        /**
         * @brief 检查当前包头魔数是否有效
         * 
         * @return true 有效
         * @return false 无效
         */
        bool checkPrefix() const;

        /**
         * @brief 执行状态
         * 
         * @return uint16_t 0:表示成功
         */
        uint16_t status() const;

        /**
         * @brief ACK命令类型
         * 
         * @return uint16_t 
         * 0x0800: 读取命令
         * 0x0801: 读取回复ACK
         * 0x0802: 写命令
         * 0x0803: 写回复ACK
         */
        uint16_t commandID() const;

        /**
         * @brief 后续数据长度
         * 
         * @return uint16_t 
         */
        uint16_t length() const;

        /**
         * @brief 对应请求的Request ID
         * 
         * @return uint16_t 
         */
        uint16_t ACKID() const;

        /**
         * @brief 寄存器返回的数据
         * 
         * @return std::vector<uint8_t*> 
         */
        std::vector<uint8_t> payload() const;
    };
}