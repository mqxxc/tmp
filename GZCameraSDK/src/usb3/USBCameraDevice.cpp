#include "include/internal/usb3/USBCameraDevice.h"
#include "include/internal/protocol/usb3/USBDevice.h"
#include "include/MvErrorDefine.h"

namespace device
{
    USBCameraDevice::USBCameraDevice()
        : gzs::dev::CameraDevice()
    {
    }

    USBCameraDevice::~USBCameraDevice()
    {
    }

    int USBCameraDevice::connectDevice(const MV_CC_DEVICE_INFO& info)
    {
        if(m_pUSBDevice == nullptr)
        {
            m_pUSBDevice = new Protocol::USBDevice;
        }

        std::map<std::string, std::any> config;
        //TODO将结构体转化成map



        return m_pUSBDevice->connect(config);
    }

    void USBCameraDevice::disconnectDevice()
    {
        if(m_pUSBDevice != nullptr)
        {
            m_pUSBDevice->disconnect();
        }
    }

    bool USBCameraDevice::isConnect() const
    {
        if(m_pUSBDevice != nullptr)
        {
            return m_pUSBDevice->isConnect();
        }
        return false;
    }

    int USBCameraDevice::send(const ProtocolPack& pack)
    {
        if(m_pUSBDevice == nullptr)
        {
            return MV_E_CALLORDER;
        }

        std::vector<uint8_t> tmp;
        tmp.resize(cPackOtherSize + pack.head.bodyLength);
        memcpy(tmp.data(), pack.head.raw, cProtocolPackHeadSize);

        if(pack.head.bodyLength > 0)
        {
            memcpy(tmp.data() + cProtocolPackHeadSize, pack.body.data(), pack.head.bodyLength);
        }
        memcpy(tmp.data() + cProtocolPackHeadSize + pack.head.bodyLength, &pack.crcValue, cTailCRCSize);


        return m_pUSBDevice->send(tmp.data(), tmp.size());
    }

    int USBCameraDevice::startStreaming()
    {
        if(m_pUSBDevice == nullptr)
        {
            return MV_E_CALLORDER;
        }
        
    }

    int USBCameraDevice::stopStreaming()
    {
        
    }
}