#pragma once
#include <vector>
#include <map>
#include <string>
#include <any>
#include <functional>

namespace Protocol
{
    /**
     * @brief 协议状态
     * 
     */
    struct ProtocolStatus
    {
        // TODO 结构内容待定
    };

    /**
     * @brief 协议能力
     * 
     */
    struct ProtocolCapabilities
    {
        // TODO 结构体内容待定
    };

    /**
     * @brief 异步读取数据回调函数，
     * 
     * @state 本次读取操作的状态值
     * @data 数据指针，仅在本次回调中有效，出回调函数生命周期结束(后续可以使用内存池+引用计数的方式进行优化)
     * @length data的可读长度
     * @userData 用户自定义数据
     */
    using ReceiveBackCall = std::function<void(int state, const uint8_t* data, size_t length, void* userData)>;

    /**
     * @brief 通信断开回调函数
     * 
     */
    using DevicePullOutCallback = std::function<void()>;

    /**
     * @brief 通讯协议基类负责通讯层封装
     * 
     */
    class ProtocolBase
    {
    public:
        ProtocolBase() = default;
        virtual ~ProtocolBase() = default;

        /**
         * @brief 根据给定配置信息连接设备
         * 
         * @param config 配置信息键值对
         * @return int 0:成功,其他:错误码
         */
        virtual int connect(const std::map<std::string, std::any>& config = {}) = 0;

        /**
         * @brief 断开连接设备并释放系统资源
         * 
         * @return int 0:成功,其他:错误码
         */
        virtual int disconnect() = 0;

        /**
         * @brief 重新连接设备
         * 
         * @return int 连接设备返回值
         */
        virtual int reConnect() { if(isConnect()){ disconnect(); } return connect(); };

        /**
         * @brief 检查当前连接状态
         * 
         * @return true 当前处于连接状态
         * @return false 当前处于非连接状态
         */
        virtual bool isConnect() const { return m_connected; }


        /**
         * @brief 异步发送数据
         * 
         * @param data 待发送的数据
         * @param length 待发送数据长度
         * @param timeOutMs 尝试提交数据超时时间:timeOutMs 0:永不超时
         * @return int 0:成功提交至待发送区域,其他:错误码
         */
        virtual int send(const char* data, size_t length, uint32_t timeOutMs = 0) = 0;
        virtual int send(const uint8_t* data, size_t length, uint32_t timeOutMs = 0) = 0;
        virtual int send(const std::vector<char>& data, uint32_t timeOutMs = 0) = 0;
        virtual int send(const std::vector<uint8_t>& data, uint32_t timeOutMs = 0) = 0;

        /**
         * @brief 同步发送数据 函数阻塞提交数据,提交完成/超时退出
         * 
         * @param data 待发送的数据
         * @param length 待发送数据长度
         * @param timeOutMs 超时时间 0:永不超时
         * @return int 0:成功, 其他错误码
         */
        virtual int sendSync(const char* data, size_t length, uint32_t timeOutMs = 0) = 0;
        virtual int sendSync(const uint8_t* data, size_t length, uint32_t timeOutMs = 0) = 0;
        virtual int sendSync(const std::vector<char>& data, uint32_t timeOutMs = 0) = 0;
        virtual int sendSync(const std::vector<uint8_t>& data, uint32_t timeOutMs = 0) = 0;

        /**
         * @brief 以同步的方式尝试读取数据,数据存放在data中
         * 
         * @param data 存放读取的数据的缓冲区
         * @param length 传入欲读取数据的长度 输出实际读取数据的长度
         * @param timeOutMs 超时时间 0:永不超时
         * @return int 0:成功, 其他错误码
         */
        virtual int receive(std::vector<uint8_t>& data, size_t& length, uint32_t timeOutMs = 0) = 0;

        /**
         * @brief 以同步的方式尝试读取控制数据,数据存放在data中
         * 
         * @param data 存放读取的数据的缓冲区
         * @param timeOutMs 超时事件 0:永不超时
         * @return int  0:成功, 其他错误码
         */
        virtual int receiveCrtInfo(std::vector<uint8_t>& data, uint32_t timeOutMs = 0) = 0;

        /**
         * @brief 设置异步读取数据回调
         * 
         * @param fun 回调函数指针包装对象
         * @param userData 回调函数调用时传入的最后一个参数
         * @return int 0:成功, 其他错误码
         */
        virtual int setReceiveBackCall(ReceiveBackCall fun, void* userData) = 0;

        /**
         * @brief 设置异步读取控制信息数据回调
         * 
         * @param fun 回调函数指针包装对象
         * @param userData 回调函数调用时传入的最后一个参数
         * @return int 0:成功, 其他错误码
         */
        virtual int setReceiveCrtInfoBackCall(ReceiveBackCall fun, void* userData) = 0;

        /**
         * @brief 获取当前传输协议的协议能力信息
         * 
         * @return ProtocolCapabilities 
         */
        virtual ProtocolCapabilities capabilities() const = 0;

        /**
         * @brief 获取当前状态
         * 
         * @return const ProtocolStatus 
         */
        inline const ProtocolStatus curStatus() const { return m_curStatus; }

        /**
         * @brief 设置传输协议配置
         * 
         * @param config 
         */
        virtual void setProtocolConfig(const std::map<std::string, std::any>& config) = 0;

        /**
         * @brief 设备设备断开回调函数
         * 
         * @param fun 
         */
        virtual void setPullOutCallback(DevicePullOutCallback fun) = 0; 

    protected:
        bool m_connected = false;

        ProtocolStatus m_curStatus;
    };
}