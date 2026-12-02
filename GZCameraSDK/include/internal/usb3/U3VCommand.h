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
        U3VCommand(char* data, size_t length, std::function<void(char*)> destruct);
        U3VCommand(const U3VCommand& other);
        U3VCommand(U3VCommand&& other);
        
        virtual ~U3VCommand();

    public:
        virtual void fromData(const std::vector<char>& data) override;
        virtual void fromData(char* data, size_t length, std::function<void(char*)> destruct) override;

        virtual std::vector<char> toData() const override;
        virtual char* data() override;
        virtual const char* data() const override;

        virtual size_t dataLength() const override;

    public:
        void operator=(const U3VCommand& other);

    protected:
        void clear();
    
    protected:
        // ------------原始数据------------
        char* m_rawData = nullptr;                      // 原始数据
        size_t m_length = 0;                            // 原始数据长度

        std::function<void(char*)>m_destruct = nullptr; // 释放原始数据回调

        // ------------辅助数据------------
        std::shared_ptr<char> m_ref = nullptr;          // 简单的ref实现
    };
}