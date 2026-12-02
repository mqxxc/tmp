#pragma once
#include <cstdint>
#include <map>
#include <any>
#include <string>
#include <list>
#include <set>
#include <functional>

namespace Protocol
{
    // ================= 流URB配置 =================
    struct StreamURBConfig
    {
        // 单个 URB 缓冲区大小的上下限。 
        // 上限取 4MB：WinUSB 单次传输的默认上限就是 4MB，再大 libusb 会在驱动层 
        // 拆成多个分段，一次 transfer 要等所有分段都完成才回调，延迟变大、 
        // 重新提交的粒度变粗，反而不利于连续流。 
        // 总缓冲 = transferSize * transferCount，建议 >= 带宽 * 最坏调度延迟, 
        // 例如 400MB/s、20ms 抖动 => 8MB。默认 1MB * 8 = 8MB 
        size_t kMinTransferSize = 4u * 1024;
        size_t kMaxTransferSize = 4u * 1024 * 1024;

        // 同时在飞的 URB 数量上限(正常 4~16 就够) 
        size_t kMaxTransferCount = 16;

        // 事件线程轮询周期，决定 stopStream()/close() 的最坏响应时间 
        uint32_t kEventPollMs = 100;

        // 停止时等待在飞传输全部回收的超时 
        uint32_t kDrainTimeoutMs = 5000;

        // 单个 URB 缓冲区大小(4KB ~ 4MB) 当前设置为1M
        size_t   transferSize  = 1u << 20;  

        // 同时在飞的 URB 数量(1 ~ 64) 
        size_t   transferCount = 8;         

        // 单个 URB 超时(毫秒)，0 = 无限等待(不建议) 
        uint32_t timeoutMs     = 1000;      
    };   

    // ================= 端点信息 =================
    struct EndpointInfo
    {
        uint8_t endPoint = 0;               // 端点号
        uint8_t  maxburst = 0;              // 端点的 USB3 突发长度(来自 SS 伴随描述符,可连续接收最多多少个数据包) 
        uint16_t wBytesPerInterval = 0;     // 每个服务间隔最大传输数据字节数(在等时端点中可以用于表示一个等时包的大小)
        uint16_t maxPacketSize = 0;         // 端点可发送或接收单个数据包大小 
        int interfaceNumber = -1;           // 端点所在的接口
        bool isValid = false;               // 当前端点是否可用(由于UVC协议控制端点走的是设备0端点,U3V协议使用非0端点)
    };

    // ================= 设备配置 =================
    // 一个设备可以有多套配置，但是同一时间只能激活一套配置
    struct DeviceConfiguration
    {
        int configuration = -1;                         // 配置号

        EndpointInfo crtINEndPoint;                     // 控制输入端点
        EndpointInfo crtOUTEndPoint;                    // 控制输出端点
        EndpointInfo streamEndPoint;                    // 数据流端点
        EndpointInfo eventEndPoint;                     // 事件端点(可选)
    };

    // ================= usb 配置 =================
    struct USBDeviceConfig
    {
        // 连接设备所需参数
        uint16_t VID = 0;                               // 厂商ID
        uint16_t PID = 0;                               // 产品ID
        uint32_t deviceAddress = 0;                     // 设备地址

        // 设备配置
        std::list<DeviceConfiguration> deviceConfigList;// 此设备可用配置
        int curConfigNum = -9;                          // 当前激活的设备配置编号

        // 异步读取配置
        StreamURBConfig urbConfig;                      // 流urb设置
        
        USBDeviceConfig() = default;
        ~USBDeviceConfig() = default;
        USBDeviceConfig(const USBDeviceConfig& other);
        USBDeviceConfig(USBDeviceConfig&& other);
        //void operator=(const USBDeviceConfig& other);
        
        void formMap(std::map<std::string, std::any> config);
        std::map<std::string, std::any> toMap();
        const DeviceConfiguration& curDeviceConfig() const;
    };

    // ================= 流状态 =================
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

    std::set<int> interfaceNumFromDeviceConfig(const DeviceConfiguration& config);

    using LocateCrtInEndPointFun = std::function<bool(uint8_t interfaceClass, uint8_t interfaceSubClass, bool isIN, uint8_t pointType)>;
    using LocateCrtOutEndPointFun = std::function<bool(uint8_t interfaceClass, uint8_t interfaceSubClass, bool isIN, uint8_t pointType)>;
    using LocateStreamEndPointFun = std::function<bool(uint8_t interfaceClass, uint8_t interfaceSubClass, bool isIN, uint8_t pointType)>;
    using LocateEventEndPointFun = std::function<bool(uint8_t interfaceClass, uint8_t interfaceSubClass, bool isIN, uint8_t pointType)>;

    using SearchSuccess = std::function<bool(const DeviceConfiguration& info)>;

    struct EndPointAgreement
    {
        LocateCrtInEndPointFun crtIN = nullptr;
        LocateCrtOutEndPointFun crtOut = nullptr;
        LocateStreamEndPointFun stream = nullptr;
        LocateEventEndPointFun event = nullptr;

        SearchSuccess isSuccess = nullptr;
    };
}