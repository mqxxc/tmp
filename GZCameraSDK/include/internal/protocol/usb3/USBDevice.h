#pragma once
#include "include/internal/protocol/ProtocolBase.h"

namespace Protocol
{
    struct USBDeviceConfig
    {

    };

    class USBDevice : public ProtocolBase
    {
    public:
        USBDevice(const std::map<std::string, std::any>& config = {});
        ~USBDevice() = default;

        //连接
        virtual int connect(const std::map<std::string, std::any>& config = {}) override;
        virtual int disconnect() override;

        //发送数据
        virtual int send(const char* data, size_t length) override;
        virtual int send(const uint8_t* data, size_t length) override;

        //读取数据
        virtual std::optional<std::vector<char*>> receive(size_t size) override;

        //协议能力(可忽略当前仅一种协议)
        virtual ProtocolCapabilities capabilities() const override;

        //设置配置，设置后会断开之前的连接
        virtual void setProtocolConfig(const std::map<std::string, std::any>& config) override;

    private:
        class USBDeviceImpl;
        USBDeviceImpl* d;

        USBDeviceConfig m_config;
    };
}