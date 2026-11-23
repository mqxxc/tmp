#pragma once
#include <cstdint>
#include <map>
#include <any>
#include <string>

namespace Protocol
{
    // 流式读参数 
    // 总缓冲 = transferSize * transferCount，建议 >= 带宽 * 最坏调度延迟, 
    // 例如 400MB/s、20ms 抖动 => 8MB。默认 1MB * 8 = 8MB 
    struct StreamConfig
    {
        uint8_t  endpoint      = 0;         // 批量 IN 端点(_MV_USB3_DEVICE_INFO_::StreamEndPoint) 
        size_t   transferSize  = 1u << 20; // 单个 URB 缓冲区大小(4KB ~ 4MB) 当前设置为1M
        size_t   transferCount = 8;         // 同时在飞的 URB 数量(1 ~ 64) 
        uint32_t timeoutMs     = 1000;      // 单个 URB 超时(毫秒)，0 = 无限等待(不建议) 
    };

    struct USBDeviceConfig
    {
        // 连接要设备需要的参数

        // 异步读取流参数
        StreamConfig stream;
    };

    // 流状态 
    struct StreamStats
    {
        uint64_t bytesReceived = 0;   // 累计收到的字节数 
        uint64_t transfersDone = 0;   // 完成的 URB 数(含超时/取消) 
        uint64_t resubmitted   = 0;   // 重新提交的次数 
        uint64_t timeouts      = 0;   // 超时次数(空闲时属于正常现象) 
        uint64_t shortPackets  = 0;   // 短包次数(actual_length < 缓冲区大小) 
        uint64_t errors        = 0;   // 错误次数 
        uint32_t inFlight      = 0;   // 当前在飞的 URB 数 
    };


    USBDeviceConfig mapToUSBDeviceConfig(std::map<std::string, std::any> config);
}