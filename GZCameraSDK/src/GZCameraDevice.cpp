#include "include/GZCameraDevice.h"
#include "include/MvErrorDefine.h"

#include "include/internal/usb3/USBCameraDevice.h"

int SearchDevice(IN uint32_t nTLayerType, IN OUT MV_CC_DEVICE_INFO_LIST& infoList)
{
    switch (nTLayerType) 
    {
    case MV_USB_DEVICE:
    {
        USBDevice::USBCameraDevice::searchDevice(infoList);
        return MV_OK;
    }break;
    default:break;
    }
    return MV_E_UNKNOW;
}

gzs::dev::CameraDevice* CreateCameraDevice(IN uint32_t nTLayerType, IN void* info /*预留*/)
{
    gzs::dev::CameraDevice* obj = nullptr;
    switch (nTLayerType)
    {
    case MV_USB_DEVICE:
    {
        obj = new USBDevice::USBCameraDevice;
    }break;
    default:break;
    }

    return obj;
}

void ReleaseCameraDevice(IN OUT gzs::dev::CameraDevice** obj)
{
    if(obj != nullptr && *obj != nullptr)
    {
        delete *obj;
        *obj = nullptr;
    }
}
