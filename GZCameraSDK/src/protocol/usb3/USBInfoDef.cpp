#include "include/internal/protocol/usb3/USBInfoDef.h"

namespace Protocol
{
    constexpr int cMaxEndPointCount = 4;

    USBDeviceConfig::USBDeviceConfig(const USBDeviceConfig& other)
    {
        VID = other.VID;
        PID = other.PID;
        nDeviceAddress = other.nDeviceAddress;
        chSerialNumber.assign(other.chSerialNumber);

        endPointInfo = other.endPointInfo;

        streamConfig = other.streamConfig;
    }

    USBDeviceConfig::USBDeviceConfig(USBDeviceConfig&& other)
    {
        VID = other.VID;
        PID = other.PID;
        nDeviceAddress = other.nDeviceAddress;
        chSerialNumber.assign(other.chSerialNumber);

        endPointInfo = other.endPointInfo;

        streamConfig = other.streamConfig;

        other.VID = 0x00;
        other.PID = 0x00;
        other.nDeviceAddress = 0x0000;
        other.chSerialNumber.clear();
        other.endPointInfo = {};
        other.streamConfig = {};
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
            auto& value = config["nDeviceAddress"];
            if(value.type() == typeid(uint32_t))
            {
                nDeviceAddress = std::any_cast<uint32_t>(value);
            }
        }

        {
            auto& value = config["chSerialNumber"];
            if(value.type() == typeid(std::string))
            {
                chSerialNumber = std::any_cast<std::string>(value);
            }
        }

        //端点信息
        {
            auto& value = config["crtInsendEndPoint"];
            if(value.type() == typeid(uint8_t))
            {
                endPointInfo.crtIn = std::any_cast<uint8_t>(value);
            }
        }
        {
            auto& value = config["crtOutsendEndPoint"];
            if(value.type() == typeid(uint8_t))
            {
                endPointInfo.crtOut = std::any_cast<uint8_t>(value);
            }
        }
        {
            auto& value = config["streamEndPoint"];
            if(value.type() == typeid(uint8_t))
            {
                endPointInfo.stream = std::any_cast<uint8_t>(value);
            }
        }
        {
            auto& value = config["eventEndPoint"];
            if(value.type() == typeid(uint8_t))
            {
                endPointInfo.eventIn = std::any_cast<uint8_t>(value);
            }
        }
        
        //流端点配置
        {
            auto& value = config["timeoutMs"];
            if(value.type() == typeid(uint32_t))
            {
                streamConfig.urbConfig.timeoutMs = std::any_cast<uint32_t>(value);
            }
        }
        {
            auto& value = config["transferCount"];
            if(value.type() == typeid(size_t))
            {
                streamConfig.urbConfig.transferCount = std::any_cast<size_t>(value);
            }
        }
        {
            auto& value = config["transferSize"];
            if(value.type() == typeid(size_t))
            {
                streamConfig.urbConfig.transferSize = std::any_cast<size_t>(value);
            }
        }
    }

    std::map<std::string, std::any> USBDeviceConfig::ToMap()
    {
        std::map<std::string, std::any> config;

        // 连接设备参数
        config.emplace("VID", VID);
        config.emplace("PID", PID);
        config.emplace("nDeviceAddress", nDeviceAddress);
        config.emplace("chSerialNumber", chSerialNumber);

        // 可用端点
        config.emplace("crtInsendEndPoint", endPointInfo.crtIn);
        config.emplace("crtOutsendEndPoint", endPointInfo.crtOut);
        config.emplace("streamEndPoint", endPointInfo.stream);
        config.emplace("eventEndPoint", endPointInfo.eventIn);

        // 流端点配置
        config.emplace("timeoutMs", streamConfig.urbConfig.timeoutMs);
        config.emplace("transferCount", streamConfig.urbConfig.transferCount);
        config.emplace("transferSize", streamConfig.urbConfig.transferSize);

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

    std::set<int> interfaceNumFromDeviceConfig(const DeviceConfiguration& config)
    {
        
    }
}
