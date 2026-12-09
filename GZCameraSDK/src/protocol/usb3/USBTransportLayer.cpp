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
        info.nDeviceAddress = d->m_config.deviceAddress;

        int res = d->m_driv->open(info);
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

        //TODO:发送数据失败后的处理(发送成功与否通过回调同时此处回调函数给空)
        return d->m_driv->write(d->m_config.curDeviceConfig().crtOUTEndPoint, data, timeOutMs, nullptr);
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

        int writeLen = 0;
        int ret = d->m_driv->writeSync(d->m_config.curDeviceConfig().crtOUTEndPoint, data, writeLen, timeOutMs);
        return ret != MV_OK ? ret : (writeLen == data.size() ? MV_OK : MV_E_USB_WRITE);
    }

    int USBTransportLayer::receive(std::vector<uint8_t>& data, size_t& length, uint32_t timeOutMs)
    {
        if(d == nullptr || d->m_driv == nullptr)
        {
            return MV_E_HANDLE;
        }

        if(!isConnect())
        {
            return MV_E_CALLORDER;
        }

        const auto& endpoint = d->m_config.curDeviceConfig().streamEndPoint;
        if(d->m_driv->isStreaming(endpoint))
        {
            //NOTE:
            // 设置异步读取回调之后且没有置空之前调用同步读会触发数据异常导致数据错乱
            return MV_E_CALLORDER;
        }

        return d->m_driv->read(endpoint, data, length, timeOutMs);
    }

    int USBTransportLayer::receiveCrtInfo(std::vector<uint8_t>& data, uint32_t timeOutMs)
    {
        if(d == nullptr || d->m_driv == nullptr)
        {
            return MV_E_HANDLE;
        }

        if(!isConnect())
        {
            return MV_E_CALLORDER;
        }

        const auto& endpoint = d->m_config.curDeviceConfig().crtINEndPoint;
        if(d->m_driv->isStreaming(endpoint))
        {
            //NOTE:
            // 设置异步读取回调之后且没有置空之前调用同步读会触发数据异常导致数据错乱
            return MV_E_CALLORDER;
        }

        return d->m_driv->read(endpoint, data, timeOutMs);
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

        const auto& endpoint = d->m_config.curDeviceConfig().streamEndPoint;

        if(fun == nullptr)
        {
            d->m_driv->stopStream(endpoint);
        }
        else 
        {
            return d->m_driv->startStream(endpoint, [fun, userData](int status, const uint8_t* data, size_t length){
                if(fun != nullptr)
                {
                    fun(status, data, length, userData);
                }
            });
        }

        return MV_OK;
    }

    int USBTransportLayer::setReceiveCrtInfoBackCall(ReceiveBackCall fun, void* userData)
    {
        if(d == nullptr || d->m_driv == nullptr)
        {
            return MV_E_HANDLE;
        }

        if(!isConnect())
        {
            return MV_E_CALLORDER;
        }

        const auto& endpoint = d->m_config.curDeviceConfig().crtINEndPoint;

        if(fun == nullptr)
        {
            d->m_driv->stopStream(endpoint);
        }
        else 
        {
            StreamURBConfig config;
            config.transferCount = 1;
            return d->m_driv->startStream(endpoint, [fun, userData](int status, const uint8_t* data, size_t length){
                if(fun != nullptr)
                {
                    fun(status, data, length, userData);
                }
            }, config);
        }

        return MV_OK;
    }

    void USBTransportLayer::setProtocolConfig(const std::map<std::string, std::any>& config)
    {
        ProtocolBase::setProtocolConfig(config);

        //将map转化成USBDeviceConfig结构体
        d->m_config.formMap(config);
    }

    ProtocolCapabilities USBTransportLayer::capabilities() const
    {
        return {};
    }

    void USBTransportLayer::setPullOutCallback(DevicePullOutCallback fun)
    {
        if(d!= nullptr && d->m_driv != nullptr)
        {
            d->m_driv->setPullOutCallback(fun);
        }
    }
}