#pragma once
#include "include/ProtocolPack.h"
#include <memory>

namespace device
{
    const uint32_t c_Prefix = 0x55335643;
    /**
     * @brief 控制命令包装类基类
     * 
     */
     
    class U3VCommand : public gzs::dev::ProtocolPack
    {
    public:
        U3VCommand();
        U3VCommand(uint8_t* data, size_t length, std::function<void(uint8_t*)> destruct);
        U3VCommand(const U3VCommand& other);
        U3VCommand(U3VCommand&& other);
        
        virtual ~U3VCommand();

    public:
        virtual void fromData(const std::vector<uint8_t>& data) override;
        virtual void fromData(uint8_t* data, size_t length, 
            std::function<void(uint8_t*)> destruct) override;

        virtual std::vector<uint8_t> toData() const override;
        virtual uint8_t* data() override;
        virtual const uint8_t* data() const override;

        virtual size_t dataLength() const override;

    public:
        void operator=(const U3VCommand& other);

    protected:
        void clear();
    
    protected:
        // ------------原始数据------------
        uint8_t* m_rawData = nullptr;                      // 原始数据
        size_t m_length = 0;                            // 原始数据长度

        std::function<void(uint8_t*)>m_destruct = nullptr; // 释放原始数据回调

        // ------------辅助数据------------
        std::shared_ptr<uint8_t> m_ref = nullptr;          // 简单的ref实现
    };
}