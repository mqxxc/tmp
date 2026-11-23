#pragma once
#include "include/CameraParams.h"
#include "USBInfoDef.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

class libusbDriv
{
public:
    // 传输完成/数据回调
    //   status : 0 表示成功；其它为 MvErrorDefine.h 中的 MV_E_* 错误码 
    //   data   : 数据首地址；只在该回调返回前有效，返回后缓冲区会被重新提交 
    //   length : 本次有效字节数(流模式下可能小于 transferSize，即短包)  
    using TransferCallback = std::function<void(int status, const uint8_t* data, size_t length)>;

    libusbDriv();
    ~libusbDriv();

    libusbDriv(libusbDriv&& other);
    libusbDriv(const libusbDriv&) = delete;
    libusbDriv& operator=(const libusbDriv&) = delete;

    // libusb_context 是否创建成功
    bool isValid() const;

    // 设备是否已打开
    bool isOpen() const;

    // 是否处于流式读状态
    bool isStreaming() const;

    // 搜索设备
    std::vector<_MV_USB3_DEVICE_INFO_> searchDevice();

    // 打开设备
    // info：searchDevice() 返回的信息；
    // 根据结构体中的VID、PID、nDeviceAddress/chSerialNumber打开设备
    int open(const _MV_USB3_DEVICE_INFO_& info);

    // 关闭设备
    void close();

    // 执行 USB 复位并重新初始化设备
    // 复位前会自动停流；传输中的写请求会被取消
    int reset();

    // 清除端点的 STALL 状态(流出现 STALL 后使用)
    int clearHalt(uint8_t endpoint);

    

    // 同步写(命令通道用；大块数据请用异步写或流式端点)
    int writeSync(const std::vector<uint8_t>& data, uint8_t endpoint,
                  uint32_t timeoutMs = 1000);

    // 同步读
    // endpoint:端点号
    // out:读取的数据,out会被覆盖
    // length:尝试读取的数据字节数
    int read(uint8_t endpoint, std::vector<uint8_t>& out, size_t length, uint32_t timeoutMs = 1000);

    // 异步写：提交成功后立即返回，完成时在事件线程回调 callback
    // data：要发送的数据(内部会拷贝，调用方不必保活)
    // timeoutMs：0 表示一直等待，单位毫秒
    int write(const std::vector<uint8_t>& data, uint8_t endpoint,
              uint32_t timeoutMs = 0, TransferCallback callback = nullptr);

    // 开启流式读：先把 transferCount 个 URB 全部提交再返回，
    // 调用方随后给设备下发"开始传输"命令，设备一开始发数据就有 IN 请求在等
    int startStream(const Protocol::StreamConfig& config, TransferCallback callback);

    // 停止流式读：取消所有在飞 URB 并等待回调回收完毕(幂等)
    // 返回 MV_E_BUSY 表示等待回收超时
    int stopStream();

#ifdef _DEBUG
    // 运行统计(调试/监控用)
    Protocol::StreamStats streamStats() const;
#endif

private:
    class libusbDrivImpl;
    libusbDrivImpl* d;
};
