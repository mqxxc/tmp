#include "include/internal/protocol/usb3/USBTransportLayer.h"
#include "include/MvErrorDefine.h"
#include "include/internal/protocol/usb3/libusbDriv.h"


namespace Protocol
{
    class USBTransportLayer::USBTransportLayerImpl
    {
    public:
        USBTransportLayerImpl(USBTransportLayer* q) { this->q = q; }

    public:
        libusbDriv* m_driv = nullptr;
        USBDeviceConfig m_config;

    private:
        USBTransportLayer* q;
    };


    USBTransportLayer::USBTransportLayer(const std::map<std::string, std::any>& config)
        : ProtocolBase()
        , d(new USBTransportLayerImpl(this))
    {
        setProtocolConfig(config);
    }

    USBTransportLayer::USBTransportLayer(USBTransportLayer&& other)
    {
        this-> d = other.d;
        other.d = nullptr;
    }

    USBTransportLayer::~USBTransportLayer()
    {
        disconnect();

        if(d->m_driv != nullptr)
        {
            delete  d->m_driv;
        }

        delete d;
    }

    int USBTransportLayer::connect(const std::map<std::string, std::any>& config)
    {
        setProtocolConfig(config);

        if(d == nullptr)
        {
            return MV_E_HANDLE;
        }

        if(d->m_driv == nullptr)
        {
            d->m_driv = new libusbDriv;
        }

        MV_USB3_DEVICE_INFO info;
        info.idVendor = d->m_config.VID;
        info.idProduct = d->m_config.PID;
        info.nDeviceAddress = d->m_config.nDeviceAddress;
        memcpy(info.chSerialNumber, d->m_config.chSerialNumber.c_str(), std::min(INFO_MAX_BUFFER_SIZE - 1, static_cast<int>(d->m_config.chSerialNumber.size())));

        int res = d->m_driv->open(info);
        /* if(res == MV_OK)
        {
            res = d->m_driv->startStream(d->m_config.stream, );
        } */
        return res;
    }

    int USBTransportLayer::disconnect()
    {
        if(d == nullptr || d->m_driv == nullptr)
        {
            return MV_E_HANDLE;
        }

        d->m_driv->close();
        return MV_OK;
    }

    int USBTransportLayer::send(const char* data, size_t length, uint32_t timeOutMs)
    {
        std::vector<uint8_t> tmp;
        tmp.resize(length);
        memcpy(tmp.data(), data, length);
        return send(tmp, timeOutMs);
    }

    int USBTransportLayer::send(const uint8_t* data, size_t length, uint32_t timeOutMs)
    {
        std::vector<uint8_t> tmp;
        tmp.resize(length);
        memcpy(tmp.data(), data, length);
        return send(tmp, timeOutMs);
    }

    int USBTransportLayer::send(const std::vector<char>& data, uint32_t timeOutMs)
    {
        std::vector<uint8_t> tmp(data.begin(), data.end());
        return send(tmp, timeOutMs);
    }

    int USBTransportLayer::send(const std::vector<uint8_t>& data, uint32_t timeOutMs)
    {
        if(d == nullptr || d->m_driv == nullptr)
        {
            return MV_E_HANDLE;
        }

        if(!isConnect())
        {
            return MV_E_CALLORDER;
        }

        //TODO:发送数据失败后的处理
        return d->m_driv->write(data, d->m_config.sendEndPoint, timeOutMs, nullptr);
    }

    int USBTransportLayer::sendSync(const char* data, size_t length, uint32_t timeOutMs)
    {
        std::vector<uint8_t> tmp;
        tmp.resize(length);
        memcpy(tmp.data(), data, length);
        return sendSync(tmp, timeOutMs);
    } 

    int USBTransportLayer::sendSync(const uint8_t* data, size_t length, uint32_t timeOutMs)
    {
        std::vector<uint8_t> tmp;
        tmp.resize(length);
        memcpy(tmp.data(), data, length);
        return sendSync(tmp, timeOutMs);
    } 

    int USBTransportLayer::sendSync(const std::vector<char>& data, uint32_t timeOutMs)
    {
        std::vector<uint8_t> tmp(data.begin(), data.end());
        return sendSync(tmp, timeOutMs);
    } 

    int USBTransportLayer::sendSync(const std::vector<uint8_t>& data, uint32_t timeOutMs)
    {
        if(d == nullptr || d->m_driv == nullptr)
        {
            return MV_E_HANDLE;
        }

        if(!isConnect())
        {
            return MV_E_CALLORDER;
        }

        return d->m_driv->writeSync(data, d->m_config.sendEndPoint);
    }

    int USBTransportLayer::receive(std::vector<uint8_t>& data, size_t expectationSize, uint32_t timeOutMs)
    {
        if(d == nullptr || d->m_driv == nullptr)
        {
            return MV_E_HANDLE;
        }

        if(!isConnect())
        {
            return MV_E_CALLORDER;
        }

        if(d->m_driv->isStreaming())
        {
            //NOTE:
            // 设置异步读取回调之后且没有置空之前调用同步读会触发数据异常导致数据错乱
            return MV_E_CALLORDER;
        }

        return d->m_driv->read(d->m_config.receiveEndPoint, data, expectationSize, timeOutMs);
    }

    int USBTransportLayer::setReceiveBackCall(ReceiveBackCall fun, void* userData)
    {
        if(d == nullptr || d->m_driv == nullptr)
        {
            return MV_E_HANDLE;
        }

        if(!isConnect())
        {
            return MV_E_CALLORDER;
        }

        if(fun == nullptr)
        {
            d->m_driv->stopStream();
        }
        else 
        {
            m_receiveBackCall = std::move(fun);
            m_pUserData = userData;

            return d->m_driv->startStream(d->m_config.stream, [this](int status, const uint8_t* data, size_t length){
                if(m_receiveBackCall != nullptr)
                {
                    m_receiveBackCall(status, data, length, m_pUserData);
                }
            });
        }

        return MV_OK;
    }

    void USBTransportLayer::setProtocolConfig(const std::map<std::string, std::any>& config)
    {
        ProtocolBase::setProtocolConfig(config);

        //将map转化成USBDeviceConfig结构体
        d->m_config = Protocol::mapToUSBDeviceConfig(config);
    }

    ProtocolCapabilities USBTransportLayer::capabilities() const
    {
        return {};
    }
}