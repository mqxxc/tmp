#include "include/internal/protocol/usb3/USBDevice.h"
#include "include/MvErrorDefine.h"

#include "libusb/libusb.h"

namespace Protocol
{
    class USBDevice::USBDeviceImpl
    {
    public:
        USBDeviceImpl(USBDevice* q) { this->q = q; }

    public:
        libusb_context *ctx = nullptr;      //上下文
        

    private:
        USBDevice* q;
    };


    USBDevice::USBDevice(const std::map<std::string, std::any>& config)
        : ProtocolBase(config)
        , d(new USBDeviceImpl(this))
    {
    }

    int USBDevice::connect(const std::map<std::string, std::any>& config)
    {
        setProtocolConfig(config);

        return MV_OK;
    }

    int USBDevice::disconnect()
    {
        
        return MV_OK;
    }

    void USBDevice::setProtocolConfig(const std::map<std::string, std::any>& config)
    {
        ProtocolBase::setProtocolConfig(config);

        //将map转化成USBDeviceConfig结构体


    }
}