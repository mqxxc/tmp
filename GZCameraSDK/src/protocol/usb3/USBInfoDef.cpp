#include "include/internal/protocol/usb3/USBInfoDef.h"

namespace Protocol
{
    constexpr int cMaxEndPointCount = 4;

    USBDeviceConfig::USBDeviceConfig(const USBDeviceConfig& other)
    {
        VID = other.VID;
        PID = other.PID;
        deviceAddress = other.deviceAddress;

        deviceConfigList.assign(other.deviceConfigList.begin(), other.deviceConfigList.end());
        curConfigNum = other.curConfigNum;
    }

    USBDeviceConfig::USBDeviceConfig(USBDeviceConfig&& other)
    {
        VID = other.VID;
        PID = other.PID;
        deviceAddress = other.deviceAddress;

        deviceConfigList = std::move(other.deviceConfigList);
        curConfigNum = other.curConfigNum;


        other.VID = 0x00;
        other.PID = 0x00;

        other.deviceConfigList.clear();
        other.curConfigNum = -9;
    }

    /*
    void USBDeviceConfig::operator=(const USBDeviceConfig& other)
    {
        VID = other.VID;
        PID = other.PID;
        nDeviceAddress = other.nDeviceAddress;
        chSerialNumber.assign(other.chSerialNumber);

        endPointInfo = other.endPointInfo;

        streamConfig = other.streamConfig;
    }
    */

    void USBDeviceConfig::formMap(std::map<std::string, std::any> config)
    {// std::any_cast类型检测不过会抛异常
        //设备信息
        {
            auto& value = config["VID"];
            if(value.type() == typeid(uint16_t))
            {
                VID = std::any_cast<uint16_t>(value);
            }
        }

        {
            auto& value = config["PID"];
            if(value.type() == typeid(uint16_t))
            {
                PID = std::any_cast<uint16_t>(value);
            }
        }

        {
            auto& value = config["deviceAddress"];
            if(value.type() == typeid(uint32_t))
            {
                deviceAddress = std::any_cast<uint32_t>(value);
            }
        }

        {
            auto& value = config["deviceConfigList"];
            if(value.type() == typeid(std::list<DeviceConfiguration>))
            {
                deviceConfigList = std::any_cast<std::list<DeviceConfiguration>>(value);
            }
        }
    }

    std::map<std::string, std::any> USBDeviceConfig::toMap() const
    {
        std::map<std::string, std::any> config;

        // 连接设备参数
        config.emplace("VID", VID);
        config.emplace("PID", PID);
        config.emplace("deviceAddress", deviceAddress);
        config.emplace("deviceConfigList", deviceConfigList);

        return config;
    }

    const DeviceConfiguration& USBDeviceConfig::curDeviceConfig() const
    {
        auto it = std::find_if(deviceConfigList.begin(), deviceConfigList.end(), 
            [this](const DeviceConfiguration& other){
                return other.configuration == curConfigNum;
        });

        if(it != deviceConfigList.end())
        {
            return *it;
        }

        return {};
    }

    std::list<int> interfaceNumFromDeviceConfig(const DeviceConfiguration& config)
    {
        std::list<int> interfaceNums;

        auto num = config.crtINEndPoint.interfaceNumber;
        if(num != -1)
        {
            if(std::find(interfaceNums.begin(), interfaceNums.end(), num) != interfaceNums.end())
            {
                interfaceNums.push_back(num);
            }
        }

        num = config.crtOUTEndPoint.interfaceNumber;
        if(num != -1)
        {
            if(std::find(interfaceNums.begin(), interfaceNums.end(), num) != interfaceNums.end())
            {
                interfaceNums.push_back(num);
            }
        }

        return interfaceNums;
    }
}
