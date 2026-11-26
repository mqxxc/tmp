#pragma once
#include <functional>

namespace gzs::app
{
    /**
     * @brief 驱动消息处理类 
     * 
     */
    class DeviceCommunication
    {
    public:
        /**
         * @brief 拥有完整一帧数据时回调函数定义
         * 
         */
        using ReceivePackBackcall = std::function<void(std::vector<uint8_t>& data , void* userData)>;

        DeviceCommunication() = default;
        ~DeviceCommunication() = default;

        /**
         * @brief 初始化通信相关内容
         * 
         */
        void initialize();

        /**
         * @brief 设置拼凑数据为完整一帧时回调函数
         * 
         * @param fun 包装的回调函数指针
         * @param userData 用于回调函数传入的最后一个参数
         */
        void setReceivePackBackcall(ReceivePackBackcall fun, void* userData);

        /**
         * @brief 发送数据到驱动层
         * 
         * @param msg 待发送的数据
         */
        void sendMsg(const std::vector<uint8_t>& msg);

    protected:
        ReceivePackBackcall m_receivePackBackcall = nullptr;
        void* m_receivePackData = nullptr;
    };
}