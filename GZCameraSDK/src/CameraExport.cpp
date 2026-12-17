#include "include/CameraExport.h"

#include "include/GZCameraDevice.h"
#include "include/MvErrorDefine.h"
#include "src/pack/CmdProtocolPack.h"

#include <map>
#include <sstream>
#include <string>
#include <vector>

static MV_CC_DEVICE_INFO_LIST* s_deviceInfos = nullptr;

static std::map<std::uintptr_t, int> s_deviceInfoIndex;

static std::map<std::uintptr_t, std::shared_ptr<gzs::dev::CameraDevice>>
    s_devices;

static std::map<std::string, uint32_t> s_propertyMmap = {
    { "exposureTime", Device::cExposureTime },
    { "gain", Device::cFrameRate },
    { "gamma", Device::cGamma },
};

int getDevice(MV_CC_HANDLE handle, std::shared_ptr<gzs::dev::CameraDevice>& dev)
{
    if (s_deviceInfos == nullptr)
    {
        return MV_E_CALLORDER;
    }

    const std::uintptr_t HANDLE = reinterpret_cast<std::uintptr_t>(handle);

    auto it = s_devices.find(HANDLE);
    if (it == s_devices.end())
    {
        return MV_E_HANDLE;
    }

    dev = it->second;

    return MV_OK;
}

unsigned int __stdcall MV_CC_GetSDKVersion()
{
    const std::string version(PRODUCT_VERSION);

    std::vector<std::string> tmp;
    tmp.reserve(4);
    {
        std::istringstream iss(version);
        std::string token;
        while (std::getline(iss, token, '.'))
        {
            tmp.push_back(token);
        }
    }

    unsigned int res = 0;
    int index = 0;
    for (auto it = tmp.begin(); it != tmp.end() && index < 4; ++it, ++index)
    {
        res <<= 8;
        res += std::stoi(*it);
    }

    return res;
}

int __stdcall MV_CC_SetLog(IN bool open, IN const char* path)
{
    return MV_E_SUPPORT;
}

int __stdcall MV_CC_Initialize() { return MV_OK; }

int __stdcall MV_CC_Finalize() { return MV_OK; }

int __stdcall MV_CC_EnumDevices(IN unsigned int nTLayerType,
                                IN OUT MV_CC_DEVICE_INFO_LIST* pstDevList)
{
    if (s_deviceInfos != nullptr)
    {
        delete s_deviceInfos;
    }
    s_deviceInfos = new MV_CC_DEVICE_INFO_LIST;

    int rst = SearchDevice(nTLayerType, *s_deviceInfos);

    if (rst != MV_OK)
    {
        delete s_deviceInfos;
        s_deviceInfos = nullptr;
    }

    pstDevList = s_deviceInfos;
    return rst;
}

int __stdcall MV_CC_IsDeviceAccessible(IN MV_CC_HANDLE handle,
                                       IN unsigned int nAccessMode)
{
    // TODO 实现方式，打开设备读取指定位置数据(标准中是寄存器地址)
    // 返回相机当前处于的状态返回
    return MV_OK;
}

int __stdcall
MV_CC_CreateHandleWithoutLog(IN OUT MV_CC_HANDLE* handle,
                             IN const MV_CC_DEVICE_INFO* pstDevInfo)
{
    if (handle == nullptr || pstDevInfo == nullptr)
    {
        return MV_E_PARAMETER;
    }

    int index = -1;
    for (unsigned int i = 0; i < s_deviceInfos->nDeviceNum; ++i)
    {
        auto& info = s_deviceInfos->pDeviceInfo[i];

        if (info->nDevTypeInfo != pstDevInfo->nDevTypeInfo)
        {
            continue;
        }

        bool find = false;
        switch (info->nDevTypeInfo)
        {
        case MV_USB_DEVICE:
        {
            find =
                (std::memcmp(info->SpecialInfo.stUsb3VInfo.chDeviceGUID,
                             pstDevInfo->SpecialInfo.stUsb3VInfo.chDeviceGUID,
                             INFO_MAX_BUFFER_SIZE) == 0 &&
                 info->SpecialInfo.stUsb3VInfo.idVendor ==
                     pstDevInfo->SpecialInfo.stUsb3VInfo.idVendor &&
                 info->SpecialInfo.stUsb3VInfo.idProduct ==
                     pstDevInfo->SpecialInfo.stUsb3VInfo.idProduct);
        }
        break;
        default:
            break;
        }

        if (find)
        {
            break;
        }
    }

    if (index != -1 && index != s_deviceInfos->nDeviceNum)
    { // 从设备列表中找到传入的设备信息
        *handle = new int;
        s_deviceInfoIndex[reinterpret_cast<std::uintptr_t>(*handle)] = index;

        return MV_OK;
    }

    return MV_E_PRECONDITION;
}

int __stdcall MV_CC_OpenDevice(IN MV_CC_HANDLE handle)
{
    if (s_deviceInfos == nullptr)
    {
        return MV_E_CALLORDER;
    }

    const std::uintptr_t HANDLE = reinterpret_cast<std::uintptr_t>(handle);

    auto indexIt = s_deviceInfoIndex.find(HANDLE);
    if (indexIt == s_deviceInfoIndex.end())
    {
        return MV_E_HANDLE;
    }

    if (indexIt->second < 0 ||
        indexIt->second > static_cast<int>(s_deviceInfos->nDeviceNum))
    {
        return MV_E_PRECONDITION;
    }

    auto device(CreateCameraDevice(
        s_deviceInfos->pDeviceInfo[indexIt->second]->nDevTypeInfo, nullptr));

    int rst =
        device->connectDevice(*s_deviceInfos->pDeviceInfo[indexIt->second]);

    if (rst == MV_OK)
    {
        s_devices[HANDLE] = std::shared_ptr<gzs::dev::CameraDevice>(device);
    }
    else
    {
        ReleaseCameraDevice(&device);
    }

    return rst;
}

int __stdcall MV_CC_SetTriggerMode(IN MV_CC_HANDLE handle,
                                   IN unsigned int nMode)
{
    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        return dev->setTriggerMode(nMode);
    }

    return rst;
}

int __stdcall MV_CC_RegisterImageCallBack(IN void* handle,
                                          MvImageCallbackEx cbOutput,
                                          IN void* pUser)
{
    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        dev->setTriggerCallBackFun(cbOutput, pUser);
    }

    return rst;
}

int __stdcall MV_CC_SetTriggerSource(IN MV_CC_HANDLE handle,
                                     const unsigned int nValue)
{
    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        return dev->setCurTriggerSource(nValue);
    }

    return rst;
}

int __stdcall MV_CC_StartGrabbing(IN MV_CC_HANDLE handle)
{
    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        return dev->startStreaming();
    }

    return rst;
}

int __stdcall MV_CC_StopGrabbing(IN MV_CC_HANDLE handle)
{
    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        return dev->stopStreaming();
    }

    return rst;
}

int __stdcall MV_CC_TriggerSoftwareExecute(IN MV_CC_HANDLE handle)
{
    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        return dev->softTriggerOnce();
    }

    return rst;
}

int __stdcall MV_CC_CloseDevice(IN MV_CC_HANDLE handle)
{
    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        dev->disconnectDevice();
    }

    return rst;
}

int __stdcall MV_CC_DestroyHandle(IN MV_CC_HANDLE* handle)
{
    if (handle == nullptr)
    {
        return MV_E_PARAMETER;
    }

    const std::uintptr_t HANDLE = reinterpret_cast<std::uintptr_t>(handle);

    s_deviceInfoIndex.erase(HANDLE);
    s_devices.erase(HANDLE);

    delete (int*)*handle;
    *handle = nullptr;

    return MV_OK;
}

int __stdcall MV_CC_SetExposureTime(IN MV_CC_HANDLE handle,
                                    IN const float fValue)
{
    // TODO strKey映射
    /*
     * 1.首先创建一个头文件有一些字符串常量代表一些功能
     * 2.一个节点的信息结构体 可以有一个名字(字符串key) 同时的拥有一个整数ID
     * 3.解析节点信息的封装类,可能还需要一个管理所有节点的类
     * 4.看着像是打开的时候进行解析这个设备信息结构体
     */
    return MV_CC_SetFloatValue(handle, "exposureTime", fValue);
}

int __stdcall MV_CC_SetGain(IN MV_CC_HANDLE handle, IN const float fValue)
{
    return MV_CC_SetFloatValue(handle, "gain", fValue);
}

int __stdcall MV_CC_SetGamma(IN MV_CC_HANDLE handle, IN const float fValue)
{
    return MV_CC_SetFloatValue(handle, "gamma", fValue);
}

int __stdcall MV_CC_RotateImage(IN MV_CC_HANDLE handle,
                                IN OUT MV_CC_ROTATE_IMAGE_PARAM* pstRotateParam)
{
    // TODO 旋转

    return MV_E_SUPPORT;
}

int __stdcall MV_CC_GetIntValueEx(IN MV_CC_HANDLE handle, IN const char* strKey,
                                  OUT MVCC_INTVALUE_EX* pstIntValue)
{
    auto key = s_propertyMmap.find(strKey);
    if (key == s_propertyMmap.end())
    {
        return MV_E_PARAMETER;
    }

    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        std::any tmp;
        rst = dev->getProperty(key->second, tmp);
        if (rst == MV_OK)
        {
            pstIntValue->nCurValue = std::any_cast<uint32_t>(tmp);
        }

        return rst;
    }

    return rst;
}

int __stdcall MV_CC_GetFloatValue(IN MV_CC_HANDLE handle, IN const char* strKey,
                                  OUT MVCC_FLOATVALUE* pstFloatValue)
{
    auto key = s_propertyMmap.find(strKey);
    if (key == s_propertyMmap.end())
    {
        return MV_E_PARAMETER;
    }

    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        std::any tmp;
        rst = dev->getProperty(key->second, tmp);
        if (rst == MV_OK)
        {
            pstFloatValue->fCurValue = std::any_cast<float>(tmp);
        }

        return rst;
    }

    return rst;
}

int __stdcall MV_CC_GetEnumValue(IN MV_CC_HANDLE handle, IN const char* strKey,
                                 OUT MVCC_ENUMVALUE* pstEnumValue)
{
    auto key = s_propertyMmap.find(strKey);
    if (key == s_propertyMmap.end())
    {
        return MV_E_PARAMETER;
    }

    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        std::any tmp;
        rst = dev->getProperty(key->second, tmp);
        if (rst == MV_OK)
        {
            pstEnumValue->nCurValue = std::any_cast<uint32_t>(tmp);
        }

        return rst;
    }

    return rst;
}

int __stdcall MV_CC_GetBoolValue(IN MV_CC_HANDLE handle, IN const char* strKey,
                                 OUT bool* pbValue)
{
    auto key = s_propertyMmap.find(strKey);
    if (key == s_propertyMmap.end())
    {
        return MV_E_PARAMETER;
    }

    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        std::any tmp;
        rst = dev->getProperty(key->second, tmp);
        if (rst == MV_OK)
        {
            *pbValue = std::any_cast<bool>(tmp);
        }

        return rst;
    }

    return rst;
}

int __stdcall MV_CC_GetStringValue(IN MV_CC_HANDLE handle,
                                   IN const char* strKey,
                                   OUT MVCC_STRINGVALUE* pstStringValue)
{
    auto key = s_propertyMmap.find(strKey);
    if (key == s_propertyMmap.end())
    {
        return MV_E_PARAMETER;
    }

    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        std::any tmp;
        rst = dev->getProperty(key->second, tmp);
        if (rst == MV_OK)
        {
            auto value = std::any_cast<std::string>(&tmp);
            if (value != nullptr)
            {
                memcpy(
                    pstStringValue->chCurValue, value->data(),
                    std::min(value->size(), sizeof(pstStringValue->chCurValue) /
                                                sizeof(char)));
                return MV_OK;
            }
            return MV_E_NODATA;
        }

        return rst;
    }

    return rst;
}

int __stdcall MV_CC_SetFloatValue(IN MV_CC_HANDLE handle, IN const char* strKey,
                                  IN float fValue)
{
    auto key = s_propertyMmap.find(strKey);
    if (key == s_propertyMmap.end())
    {
        return MV_E_PARAMETER;
    }

    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        return dev->setProperty(key->second, fValue);
    }
    return rst;
}

int __stdcall MV_CC_SetEnumValue(IN MV_CC_HANDLE handle, IN const char* strKey,
                                 IN unsigned int nValue)
{
    auto key = s_propertyMmap.find(strKey);
    if (key == s_propertyMmap.end())
    {
        return MV_E_PARAMETER;
    }

    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        return dev->setProperty(key->second, nValue);
    }
    return rst;
}

int __stdcall MV_CC_SetBoolValue(IN MV_CC_HANDLE handle, IN const char* strKey,
                                 IN bool bValue)
{
    auto key = s_propertyMmap.find(strKey);
    if (key == s_propertyMmap.end())
    {
        return MV_E_PARAMETER;
    }

    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        return dev->setProperty(key->second, bValue);
    }
    return rst;
}

int __stdcall MV_CC_SetStringValue(IN MV_CC_HANDLE handle,
                                   IN const char* strKey,
                                   IN const char* strValue)
{
    auto key = s_propertyMmap.find(strKey);
    if (key == s_propertyMmap.end())
    {
        return MV_E_PARAMETER;
    }

    std::shared_ptr<gzs::dev::CameraDevice> dev;
    int rst = getDevice(handle, dev);

    if (rst == MV_OK)
    {
        return dev->setProperty(key->second, std::string(strValue));
    }
    return rst;
}
