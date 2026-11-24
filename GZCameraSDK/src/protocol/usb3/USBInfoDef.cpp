#include "include/internal/protocol/usb3/USBInfoDef.h"

namespace Protocol
{

    USBDeviceConfig mapToUSBDeviceConfig(std::map<std::string, std::any> config)
    {
        USBDeviceConfig info{};
        //设备信息
        {
            auto& value = config["VID"];
            if(value.type() == typeid(uint16_t))
            {
                info.VID = std::any_cast<uint16_t>(value);
            }
        }

        {
            auto& value = config["PID"];
            if(value.type() == typeid(uint16_t))
            {
                info.PID = std::any_cast<uint16_t>(value);
            }
        }

        {
            auto& value = config["nDeviceAddress"];
            if(value.type() == typeid(uint32_t))
            {
                info.nDeviceAddress = std::any_cast<uint32_t>(value);
            }
        }

        {
            auto& value = config["chSerialNumber"];
            if(value.type() == typeid(std::string))
            {
                info.chSerialNumber = std::any_cast<std::string>(value);
            }
        }

        //端点流信息
        info.stream.endpoint = 0;

        // std::any_cast类型检测不过会抛异常
        {
            auto& value = config["timeoutMs"];
            if(value.type() == typeid(uint32_t))
            {
                info.stream.timeoutMs = std::any_cast<uint32_t>(value);
            }
        }
        {
            auto& value = config["transferCount"];
            if(value.type() == typeid(size_t))
            {
                info.stream.transferCount = std::any_cast<size_t>(value);
            }
        }
        {
            auto& value = config["transferSize"];
            if(value.type() == typeid(size_t))
            {
                info.stream.transferSize = std::any_cast<size_t>(value);
            }
        }

        return info;
    }

    std::map<std::string, std::any> USBDeviceConfigToMap(const USBDeviceConfig& info)
    {
        std::map<std::string, std::any> config;

        // 连接设备参数
        config.emplace("VID", info.VID);
        config.emplace("PID", info.PID);
        config.emplace("nDeviceAddress", info.nDeviceAddress);
        config.emplace("chSerialNumber", info.chSerialNumber);

        // 流信息
        config.emplace("timeoutMs", info.stream.timeoutMs);
        config.emplace("transferCount", info.stream.transferCount);
        config.emplace("transferSize", info.stream.transferSize);

        return config;
    }
}
