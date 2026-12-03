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
     
    class U3VPackBase : public gzs::dev::ProtocolPack
    {
    public:
        U3VPackBase();
        U3VPackBase(std::vector<uint8_t>&&);
        U3VPackBase(const U3VPackBase& other);
        U3VPackBase(U3VPackBase&& other);
        
        virtual ~U3VPackBase();

    public:
        virtual void fromData(const std::vector<uint8_t>& data) override;
        virtual void fromData(std::vector<uint8_t>&& data) override;

        virtual std::vector<uint8_t> toData() const override;
        virtual uint8_t* data() override;
        virtual const uint8_t* data() const override;

        virtual size_t dataLength() const override;

        virtual void clear() override;

        virtual void appendData(const std::vector<uint8_t>& data) override;

    public:
        void operator=(const U3VPackBase& other);

    protected:
        
    
    protected:
        // ------------原始数据------------
        std::vector<uint8_t> m_rawData;                    // 原始数据
    };
}