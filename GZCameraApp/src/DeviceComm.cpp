#include "include/DeviceComm.h"

namespace gzs::app
{
    void DeviceCommunication::initialize()
    {
        //TODO 初始化相关内容
    }

    void DeviceCommunication::setReceivePackBackcall(ReceivePackBackcall fun, void* userData)
    {
        //TODO 视情况而定，如有多线程需加锁操作
        m_receivePackBackcall = fun;
        m_receivePackData = userData;
    }

    void DeviceCommunication::sendMsg(const std::vector<uint8_t>& msg)
    {
        // TOOD 实际发送消息操作
    }
}