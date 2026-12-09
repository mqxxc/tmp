#pragma once
#include "include/internal/protocol/ProtocolBase.h"

namespace Protocol
{
    class USBTransportLayer : public ProtocolBase
    {
    public:
        USBTransportLayer(const std::map<std::string, std::any>& config = {});
        USBTransportLayer(USBTransportLayer&& other);
        USBTransportLayer(const USBTransportLayer&)  = delete;
        ~USBTransportLayer();

        //连接
        virtual int connect(const std::map<std::string, std::any>& config = {}) override;
        virtual int disconnect() override;

        // ---------异步发送数据---------
        virtual int send(const char* data, size_t length, uint32_t timeOutMs = 0) override;
        virtual int send(const uint8_t* data, size_t length, uint32_t timeOutMs = 0) override;
        virtual int send(const std::vector<char>& data, uint32_t timeOutMs = 0) override;
        virtual int send(const std::vector<uint8_t>& data, uint32_t timeOutMs = 0) override;

        // ---------同步发送数据---------
        virtual int sendSync(const char* data, size_t length, uint32_t timeOutMs = 0) override;
        virtual int sendSync(const uint8_t* data, size_t length, uint32_t timeOutMs = 0) override;
        virtual int sendSync(const std::vector<char>& data, uint32_t timeOutMs = 0) override;
        virtual int sendSync(const std::vector<uint8_t>& data, uint32_t timeOutMs = 0) override;

        // ---------同步读取数据---------
        virtual int receive(std::vector<uint8_t>& data, size_t& length, uint32_t timeOutMs = 0) override;

        virtual int receiveCrtInfo(std::vector<uint8_t>& data, uint32_t timeOutMs = 0) override;

        // ---------设置异步读取数据回调函数---------
        virtual int setReceiveBackCall(ReceiveBackCall fun, void* userData) override;

        virtual int setReceiveCrtInfoBackCall(ReceiveBackCall fun, void* userData) override;

        //协议能力(可忽略当前仅一种协议,暂未实现，当前处于占位)
        virtual ProtocolCapabilities capabilities() const override;

        //设置配置，设置后会断开之前的连接
        virtual void setProtocolConfig(const std::map<std::string, std::any>& config) override;

        virtual void setPullOutCallback(DevicePullOutCallback fun) override; 

    private:
        class USBTransportLayerImpl;
        USBTransportLayerImpl* d;
    };
}