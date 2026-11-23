#pragma once
#include <vector>
#include <map>
#include <string>
#include <any>
#include <functional>

namespace Protocol
{
    struct ProtocolStatus
    {
    };

    struct ProtocolCapabilities
    {
    };

    // 异步读取数据回调函数，
    // state:本次读取操作的状态值
    // data:数据指针，仅在本次回调中有效，出回调函数生命周期结束(后续可以使用内存池+引用计数的方式进行优化)
    // length:data的可读长度
    // userData:用户自定义数据
    using ReceiveBackCall = std::function<void(int state, const uint8_t* data, size_t length, void* userData)>;

    class ProtocolBase
    {
    public:
        ProtocolBase() = default;
        virtual ~ProtocolBase() = default;

        //连接
        virtual int connect(const std::map<std::string, std::any>& config = {}) = 0;
        virtual int disconnect() = 0;
        virtual int reConnect() { if(isConnect()){ disconnect(); } return connect(); };
        inline bool isConnect() const { return m_bConnected; }

        //发送数据

        //异步发送数据
        //data:待发送的数据
        //尝试提交数据超时时间:timeOutMs, 0:不超时
        virtual int send(const char* data, size_t length, uint32_t timeOutMs = 0) = 0;
        virtual int send(const uint8_t* data, size_t length, uint32_t timeOutMs = 0) = 0;
        virtual int send(const std::vector<char>& data, uint32_t timeOutMs = 0) = 0;
        virtual int send(const std::vector<uint8_t>& data, uint32_t timeOutMs = 0) = 0;

        //同步发送数据
        //函数阻塞提交数据，提交完成/超时退出
        //data:待发送的数据
        //timeOutMs:超时时间
        virtual int sendSync(const char* data, size_t length, uint32_t timeOutMs = 0) = 0;
        virtual int sendSync(const uint8_t* data, size_t length, uint32_t timeOutMs = 0) = 0;
        virtual int sendSync(const std::vector<char>& data, uint32_t timeOutMs = 0) = 0;
        virtual int sendSync(const std::vector<uint8_t>& data, uint32_t timeOutMs = 0) = 0;


        //读取数据
        //以同步的方式尝试读取expectationSize字节的数据,数据存放在data中
        //等待最大时间timeOutMs ms, 0:无限等待
        //返回对应错误码
        virtual int receive(std::vector<uint8_t>& data, size_t expectationSize, uint32_t timeOutMs = 0) = 0;

        //设置异步读取数据回调
        virtual int setReceiveBackCall(ReceiveBackCall fun, void* userData) = 0;

        //协议能力
        virtual ProtocolCapabilities capabilities() const = 0;

        //当前状态
        inline const ProtocolStatus curStatus() const { return m_curStatus; }

        //设置配置，设置后会断开之前的连接
        virtual void setProtocolConfig(const std::map<std::string, std::any>& config) { if(isConnect()){ disconnect(); }};

    protected:
        bool m_bConnected = false;
        ProtocolStatus m_curStatus;
        void* m_pUserData = nullptr;
        ReceiveBackCall m_receiveBackCall = nullptr;
    };
}