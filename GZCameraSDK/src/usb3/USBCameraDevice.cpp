#include "usb3/USBCameraDevice.h"

#include "protocol/usb3/USBTransportLayer.h"
#include "protocol/usb3/libusbDriv.h"
#include "pack/CmdProtocolPack.h"
#include "usb3/WindowsVideoCapture.h"
#include "tool/SyncEvent.hpp"
#include "tool/FrameBuffer.h"
#include "tool/EventDistrib.h"
#include "tool/PacketAssembler.h"

#include "include/MvErrorDefine.h"


namespace USBDevice
{
    // 通用请求超时时间
    constexpr int c_requestOutTime = 3000;

    // 默认图像缓存节点数
    constexpr uint16_t c_DefaultFrameNode = 16;

    enum EEventType
    {
        eNullEvent,
        eUploadImage,           // 调用上层应用回调函数取图
        eConsolidatedCtr,       // 拼装控制命令包
    };

    enum SyncState
    {
        eTimeout = -1,          // 等待超时
        eNone = 0,              // 默认状态
        eSuccess,               // 命令回复成功
        eDisconnected,          // USB 设备断开
        DeviceRejected          // 设备拒绝执行命令
    };

    void fillSendProtocolPack(Device::CmdProtocolPack& pack, uint8_t msgType, uint32_t cmdID, 
        const std::list<Device::TlvSegment>& parameters)
    {
        static uint16_t seq = 0;

        pack.initHead();
        pack.msgType(msgType);
        pack.cmdCode(cmdID);
        pack.packSeq(seq++);

        std::list<Device::TlvSegment> values;
        pack.values(values);
    }

    int syncStateToMVError(int state)
    {
        int rst = MV_E_UNKNOW;
        switch (state) 
        {        
        case eTimeout:
        {
            rst = MV_E_NORESPONSE;
        }break;
        case eSuccess:
        {
            rst = MV_OK;
        }break;
        case DeviceRejected:
        {
            rst = MV_E_SUPPORT;
        }break;
        default:break;
        }

        return rst;
    }

    // -------------------- USBCameraDevice --------------------------
    USBCameraDevice::USBCameraDevice()
        : gzs::dev::CameraDevice()
    {
        m_eventDistribution = new Tool::EventDistrib;
        m_eventDistribution->start(std::bind(&USBCameraDevice::eventDistributionThread,
             this, std::placeholders::_1));

        m_apcketAssembler = new Device::PacketAssembler([this](const Device::CmdProtocolPack& pack){
            // pack 仅在该回调中有效

            if(!pack.checkSyncCode() || !pack.checkSyncCode() || !pack.checkCRC())
            {
                return;
            }

            // TODO 校验整个包的尾部CRC
            
            auto it = m_request.find(pack.packSeq());
            if(it != m_request.end())
            {
                std::any data = pack.values();
                it->second->setUserData(std::move(data));
                it->second->setEvent(eSuccess);
            }
        });
    }

    USBCameraDevice::~USBCameraDevice()
    {
        if(m_pUSBDevice != nullptr)
        {
            delete m_pUSBDevice;
        }

        if(m_videoCap != nullptr)
        {
            delete m_videoCap;
        }

        delete m_apcketAssembler;

        m_eventDistribution->stop();
        delete m_eventDistribution;
    }

    int USBCameraDevice::connectDevice(const MV_CC_DEVICE_INFO& info)
    {
        // 创建缓冲区节点
        if(m_frameBuffer == nullptr)
        {
            // TODO 设置图像大小的原因是可以方便内存池针对性优化
            m_frameBuffer = new Tool::FrameBuffer();
        }
        m_frameBuffer->setMaxImageNodeCount(c_DefaultFrameNode);

        if(info.nDevTypeInfo != MV_USB_DEVICE)
        {
            return MV_E_PARAMETER;
        }

        // 打开设备控制接口
        if(m_pUSBDevice == nullptr)
        {
            m_pUSBDevice = new Protocol::USBTransportLayer;
        }

        if(!m_pUSBDevice->isConnect())
        {
            std::map<std::string, std::any> config;
            //将连接usb所需要的参数转化成map
            config.emplace("VID", info.SpecialInfo.stUsb3VInfo.idVendor);
            config.emplace("PID", info.SpecialInfo.stUsb3VInfo.idProduct);
            config.emplace("nDeviceAddress", info.SpecialInfo.stUsb3VInfo.nDeviceAddress);
            int ret = m_pUSBDevice->connect(config);
            if(ret != MV_OK)
            {
                return ret;
            }

            // 注册设备热插拔事件回调
            m_pUSBDevice->setPullOutCallback(std::bind(&USBCameraDevice::deviceStateChanged, this));
        }

        // 打开设备视频流
        if(m_videoCap == nullptr)
        {
            m_videoCap = new USBDevice::WindowsVideoCapture;
        }
        
        if(!m_videoCap->isOpen())
        {
            if(m_videoCap->open(info.SpecialInfo.stUsb3VInfo.idVendor, info.SpecialInfo.stUsb3VInfo.idProduct, ""))
            {
                // 开启控制输入端点流
                return m_pUSBDevice->setReceiveCrtInfoBackCall(
                    std::bind(&USBCameraDevice::captureCtrInData,
                        this, std::placeholders::_1,std::placeholders::_2,
                        std::placeholders::_3,std::placeholders::_4), nullptr);
            }

            // 系统驱动打开视频流失败
            return MV_E_USB_UNKNOW;
        }
        return MV_E_USB_UNKNOW;
    }

    void USBCameraDevice::disconnectDevice()
    {
        if(m_pUSBDevice != nullptr)
        {
            m_pUSBDevice->disconnect();
        }

        if(m_videoCap != nullptr)
        {
            m_videoCap->close();
        }
    }

    bool USBCameraDevice::isConnected() const
    {
        if(m_pUSBDevice == nullptr || m_videoCap == nullptr)
        {
            return false;
        }

        return m_pUSBDevice->isConnect() && m_videoCap->isOpen();

        return false;
    }

    int USBCameraDevice::send(const gzs::dev::ProtocolPack& pack, uint32_t timeoutMs)
    {
        if(m_pUSBDevice == nullptr)
        {
            return MV_E_CALLORDER;
        }

        std::vector<uint8_t> tmp = pack.toData();
        return m_pUSBDevice->send(tmp.data(), tmp.size(), timeoutMs);
    }

    int USBCameraDevice::startStreaming()
    {   
        if(m_pUSBDevice == nullptr || m_videoCap == nullptr)
        {
            return MV_E_CALLORDER;
        }

        // 开启视频获取流
        if(!m_videoCap->start(std::bind(&USBCameraDevice::captureImage, this, std::placeholders::_1)))
        {
            return MV_E_UNKNOW;
        }

        //下发连续触发指令
        Device::CmdProtocolPack pack;
        fillSendProtocolPack(pack, Device::cRequest, Device::cBehavior, {
             { Device::cOpenDataStream, {} }
            });

        const uint16_t seq = pack.packSeq();
        m_request.emplace(seq, std::make_shared<Tool::SyncEvent>());

        int res = send(pack);
        if(res != MV_OK)
        {
            m_request.erase(seq);
            return res;
        }

        // 接收回应ACK
        int state = m_request[seq]->wait(c_requestOutTime);
        m_request.erase(seq);
        return syncStateToMVError(state);
    }

    int USBCameraDevice::stopStreaming()
    {
        if(m_pUSBDevice == nullptr || m_videoCap == nullptr)
        {
            return MV_E_CALLORDER;
        }

        // 关闭视频获取流
        m_videoCap->stop();

        //关闭连续触发指令
        Device::CmdProtocolPack pack;
        fillSendProtocolPack(pack, Device::cRequest, Device::cBehavior, {
             {Device::cStopDataStream, {} }
            });

        const uint16_t seq = pack.packSeq();
        m_request.emplace(seq, std::make_shared<Tool::SyncEvent>());

        int res = send(pack);
        if(res != MV_OK)
        {
            m_request.erase(seq);
            return res;
        }

        // 接收回应ACK
        int state = m_request[seq]->wait(c_requestOutTime);
        m_request.erase(seq);
        return syncStateToMVError(state);
    }

    int USBCameraDevice::checkProperty(IN uint32_t key)
    {
        return MV_OK;
        // TODO 后续可模仿GenICam做解析
        // 1.在打开设备之后静默初始化属性清单,需考虑初始化清单未完成的情况
        // 2.打开设备就初始化清单,需考虑设备打开成功，初始化失败的问题;打开设备函数执行时间过长
    }

    int USBCameraDevice::setProperty(IN uint32_t key, IN OUT const std::any& value)
    {
        if(m_pUSBDevice == nullptr)
        {
            return MV_E_CALLORDER;
        }

        if(checkProperty(key) != MV_OK)
        {
            MV_E_SUPPORT;
        }

        // 构建修改请求包 解析参数
        std::vector<uint8_t> tvlValue;
        auto type = value.type().hash_code();
        if(typeid(int64_t).hash_code() == type)
        {// 整型属性
            auto valuePtr = std::any_cast<int64_t>(&value);
            if(valuePtr != nullptr)
            {
                tvlValue.resize(sizeof(int64_t));
                memcpy(tvlValue.data(), valuePtr, sizeof(int64_t));
            }
        }
        else if(typeid(uint32_t).hash_code() == type)
        {// 32位整数类型
            auto valuePtr = std::any_cast<uint32_t>(&value);
            if(valuePtr != nullptr)
            {
                tvlValue.resize(sizeof(uint32_t));
                memcpy(tvlValue.data(), valuePtr, sizeof(uint32_t));
            }
        }
        else if(typeid(float).hash_code() == type)
        {// 浮点属性
            auto valuePtr = std::any_cast<float>(&value);
            if(valuePtr != nullptr)
            {
                tvlValue.resize(sizeof(float));
                memcpy(tvlValue.data(), valuePtr, sizeof(float));
            }
        }
        else if(typeid(uint32_t).hash_code() == type)
        {// 枚举属性
            auto valuePtr = std::any_cast<uint32_t>(&value);
            if(valuePtr != nullptr)
            {
                tvlValue.resize(sizeof(uint32_t));
                memcpy(tvlValue.data(), valuePtr, sizeof(uint32_t));
            }
        }
        else if(typeid(bool).hash_code() == type)
        {// 布尔属性
            auto valuePtr = std::any_cast<bool>(&value);
            if(valuePtr != nullptr)
            {
                tvlValue.resize(sizeof(bool));
                memcpy(tvlValue.data(), valuePtr, sizeof(bool));
            }
        }
        else if(typeid(std::string).hash_code() == type)
        {// 字符串
            auto valuePtr = std::any_cast<std::string>(&value);
            if(valuePtr != nullptr)
            {
                tvlValue.resize(valuePtr->size());
                memcpy(tvlValue.data(), valuePtr->data(), valuePtr->size());
            }
        }
        
        if(tvlValue.empty())
        {
            return MV_E_PARAMETER;
        }

        // 构建请求包
        Device::CmdProtocolPack pack;
        fillSendProtocolPack(pack, Device::cRequest, Device::cSetValue, {
            { key, tvlValue }
            });
        
        // 同步事件
        const uint16_t seq = pack.packSeq();
        m_request.emplace(seq, std::make_shared<Tool::SyncEvent>());

        int rst = send(pack);
        if(MV_OK != rst)
        {
            m_request.erase(seq);
            return rst;
        }

        auto state = m_request[seq]->wait(c_requestOutTime);
        m_request.erase(seq);
        return syncStateToMVError(state);
    }

    std::any USBCameraDevice::getPropertySimple(IN uint32_t key, IN const std::any& defValue)
    {
        std::any value;
        int rst = getProperty(key, value);

        if(rst == MV_OK)
        {
            return value;
        }

        return defValue;
    }

    int USBCameraDevice::getProperty(IN uint32_t key, IN OUT std::any& outValue)
    {
        if(m_pUSBDevice == nullptr)
        {
            return MV_E_CALLORDER;
        }

        if(checkProperty(key) != MV_OK)
        {
            return MV_E_SUPPORT;
        }

        // 发送读取值请求
        Device::CmdProtocolPack pack;
        fillSendProtocolPack(pack, Device::cRequest, Device::cGetValue, {
            { key, {} }
            });
        
        const uint16_t seq = pack.packSeq();
        m_request.emplace(seq, std::make_shared<Tool::SyncEvent>());

        int rst = send(pack);
        if(rst != MV_OK)
        {
            m_request.erase(seq);
            return rst;
        }
        // tlv数据
        int state = m_request[seq]->wait(c_requestOutTime);
        rst = syncStateToMVError(state);
        if(rst == MV_OK)
        {
            auto values = m_request[seq]->getUserData<std::vector<Device::TlvSegment>>();
            if(values == nullptr)
            {
                m_request.erase(seq);
                return MV_E_NODATA;
            }

            for(auto& it : *values)
            {
                if(it.tag == key)
                {
                    switch(Device::checkPropertyType(it.tag))
                    {
                    case Device::EPropertyType::eBool:
                    {
                        bool tmp;
                        memcpy(&tmp, it.value.data(), sizeof(bool));
                        outValue.emplace<bool>(tmp);
                    };
                    case Device::EPropertyType::eInteger:
                    {
                        uint64_t tmp;
                        memcpy(&tmp, it.value.data(), sizeof(uint64_t));
                        outValue.emplace<uint64_t>(tmp);
                    };
                    case Device::EPropertyType::eFloat:
                    {
                        float tmp;
                        memcpy(&tmp, it.value.data(), sizeof(float));
                        outValue.emplace<float>(tmp);
                    };
                    case Device::EPropertyType::eEnum:
                    {
                        uint32_t tmp;
                        memcpy(&tmp, it.value.data(), sizeof(uint32_t));
                        outValue.emplace<uint32_t>(tmp);
                    };
                    case Device::EPropertyType::eString:
                    {
                        std::string tmp;
                        tmp.assign(it.value.begin(), it.value.end());
                        outValue.emplace<std::string>(tmp);
                    };
                    default:break;
                    }
                }
            }
        }

        m_request.erase(seq);
        return rst;
    }

    int USBCameraDevice::searchDevice(MV_CC_DEVICE_INFO_LIST& infos)
    {
        //先释放结构体中设备信息
        for(int i = 0; i < static_cast<int>(infos.nDeviceNum); ++i)
        {
            delete infos.pDeviceInfo[i];
        }

        Protocol::libusbDriv obj;
        auto infoList = obj.searchDevice();
        infos.nDeviceNum = static_cast<uint32_t>(std::min(infoList.size(), (size_t)MV_MAX_DEVICE_NUM));

        int index = 0;
        for(auto it : infoList)
        {
            if(index >= MV_MAX_DEVICE_NUM) 
            {
                break;
            }
            //TODO设备信息填充
            MV_CC_DEVICE_INFO* info = new MV_CC_DEVICE_INFO;
            info->nTLayerType = MV_USB_DEVICE;
            info->SpecialInfo.stUsb3VInfo = it;
            infos.pDeviceInfo[index] = info;
            ++index;
        }
        infos.nDeviceNum = index;

        return MV_OK;
    }

    int USBCameraDevice::isDeviceAccessible(IN uint32_t accessMode)
    {
        return MV_E_SUPPORT;
    }

    int USBCameraDevice::setTriggerMode(IN uint32_t mode)
    {
        return setProperty(Device::cTriggerMode, mode);
    }

    void USBCameraDevice::setTriggerCallBackFun(IN gzs::dev::OutputImageCallBack fun, IN void* userData)
    {
        // TODO 在采集的过程中切换函数会怎样，是否要加锁？
        m_outputImageCallBack = fun;
        m_pOutputImageData = userData;
    }

    int USBCameraDevice::setCurTriggerSource(IN uint32_t value)
    {
        return setProperty(Device::cTriggerSource, value);
    }

    void USBCameraDevice::captureImage(const MV_FRAME_OUT& frameInfo)
    {
        const auto imageDatalen = frameInfo.stFrameInfo.nFrameLenEx;

        if(imageDatalen == 0 || m_frameBuffer == nullptr)
        {
            return;
        }

        m_frameBuffer->push(const_cast<MV_FRAME_OUT&>(frameInfo));

        Tool::EventPack pack(EEventType::eUploadImage);
        m_eventDistribution->posEvent(std::move(pack));
    }

    void USBCameraDevice::captureCtrInData(int state, const uint8_t* data, size_t length, void* userData)
    {
        (void)userData;

        if(state != MV_OK || m_apcketAssembler == nullptr)
        {
            return;
        }

        // 拼包
        m_apcketAssembler->append(data, length);

        Tool::EventPack pack(EEventType::eConsolidatedCtr);
        m_eventDistribution->posEvent(std::move(pack));
    }

    void USBCameraDevice::eventDistributionThread(Tool::EventPack* ev)
    {
        // ev的生命周期由事件分发类管理
        switch ((EEventType)ev->eventType())
        {
        case EEventType::eUploadImage:
        {
            if(m_outputImageCallBack != nullptr
                && m_frameBuffer != nullptr)
            {
                MV_FRAME_OUT frame;
                frame.pBufAddr = nullptr;
                m_frameBuffer->pop(frame);     // 函数结束后帧数据生命周期由这里负责

                if(frame.pBufAddr != nullptr)
                {
                    m_outputImageCallBack(frame.pBufAddr, &frame.stFrameInfo, m_pOutputImageData);
                }
                m_frameBuffer->releaseFrame(frame);
            }
        }break;
        case eConsolidatedCtr:
        {
            m_apcketAssembler->parse();
        }break;
        default:break;
        }
    }

    void USBCameraDevice::deviceStateChanged()
    {
        disconnectDevice();
    }

    int USBCameraDevice::softTriggerOnce()
    {
        //下发手动触发一次指令
        Device::CmdProtocolPack pack;
        fillSendProtocolPack(pack, Device::cRequest, Device::cBehavior, {
             { Device::cSoftTriggerOnce, {} }
            });

        const uint16_t seq = pack.packSeq();
        m_request.emplace(seq, std::make_shared<Tool::SyncEvent>());

        int res = send(pack);
        if(res != MV_OK)
        {
            return res;
            m_request.erase(seq);
        }

        // 接收回应ACK
        int state = m_request[seq]->wait(c_requestOutTime);
        return syncStateToMVError(state);
    }
}