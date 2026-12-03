#pragma once
#include "include/CameraParams.h"
#include "include/internal/protocol/usb3/USBInfoDef.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace Protocol
{
    /**
     * @brief 对libusb的库简单封装 由于不同协议约定所以数据传输时应附带端点信息
     * TODO 由于不同的协议的端点约定不同,应将搜索设备中过滤端点的地方开放出来
     * 一般的保留控制输出端点、控制输入端点、流端点，但是允许控制流输入和输出是同一个端点
     */
    class libusbDriv
    {
    public:
        /**
        * @brief 传输完成/数据回调
        *
        * @param status 0 表示成功；其它为 MvErrorDefine.h 中的 MV_E_* 错误码 
        * @param data 数据首地址；只在该回调返回前有效，返回后缓冲区会被重新提交 
        * @param length 本次有效字节数(流模式下可能小于 transferSize，即短包)
        *
        */
        using TransferCallback = std::function<void(int status, const uint8_t* data, size_t length)>;

        libusbDriv();
        ~libusbDriv();

        libusbDriv(libusbDriv&& other);
        libusbDriv(const libusbDriv&) = delete;
        libusbDriv& operator=(const libusbDriv&) = delete;
        void operator=(libusbDriv&&) = delete;

        /**
        * @brief 当前设备上下文是否可用
        * 
        * @return true 当前设备上下文可用
        * @return false 当前设备上下文不可用
        */
        bool isValid() const;

        /**
        * @brief 设备是否已打开
        * 
        * @return true 设备已打开可以进行对应操作
        * @return false 设备尚未打开
        */
        bool isOpen() const;

        /**
        * @brief 当前流读取是否开启
        * 
        * @param endpoint 检查是否开启流
        * @return true 已开启流端点多URB
        * @return false 未开启流端点多URB
        */
        bool isStreaming(const EndpointInfo& endpoint) const;

        /**
        * @brief 搜索当前可用的的usb设备,会将搜索结果存放到类成员中以便后续打开设备时打开对应设备中找到指定设备
        * 
        * @return std::vector<_MV_USB3_DEVICE_INFO_> 设备信息信息列表
        */
        std::vector<_MV_USB3_DEVICE_INFO_> searchDevice();

        /**
        * @brief 打开设备,输出当前设备激活的配置
        * 
        * @param info 设备信息 searchDevice() 返回的设备信息 根据结构体中的VID、PID、nDeviceAddress打开设备
        * @return int 0:成功 其他:错误码
        */
        int open(const _MV_USB3_DEVICE_INFO_& info, const StreamURBConfig& config = {});

        /**
         * @brief 如果开启了流，取消还在飞的RUB，释放资源 关闭设备
         * 注意:设置流回调资源应在流关闭之后再释放 
         *
         */
        void close();

        /**
         * @brief 执行 USB 复位并重新初始化设备
         * 复位前会自动停流；传输中的写请求会被取消
         * 
         * @return int 0:成功 其他:错误码
         */
        int reset();

        /**
         * @brief 清除端点的 STALL 状态(流出现 STALL 后使用)
         * 
         * @param endpoint 要清除的端点信息
         * @return int 0:成功 其他:错误码
         */
        int clearHalt(const EndpointInfo& endpoint);

        /**
         * @brief 同步写(大块数据请用异步写，否则可能会超时)
         * 
         * @param endpoint 要写端点的信息
         * @param data 需要写的数据，长度由size()函数提供
         * @param writeLen 输出实际写入字节数
         * @param timeoutMs 超时时间 0:不会超时
         * @param entityId 仅向控制点写数据时需要传入，表示要操作哪个 UVC 功能单元
         * @param controlSelector 仅向控制点写数据时需要传入，表示要操作功能单元的哪个控制项
         * @return int 0:成功，其他错误码
         */
        int writeSync(const EndpointInfo& endpoint, const std::vector<uint8_t>& data, int& writeLen,
                    uint32_t timeoutMs = 1000, uint8_t entityId = 0x00, uint8_t controlSelector = 0x00);

        /**
         * @brief 同步读
         * 
         * @param endpoint 要读端点的信息(length过大时可能会超时)
         * @param out 读取数据存放缓冲区
         * @param length 欲读取字节长度
         * @param timeoutMs 超时时间 0:不会超时
         * @param entityId 仅向控制点写数据时需要传入，表示要操作哪个 UVC 功能单元
         * @param controlSelector 仅向控制点写数据时需要传入，表示要操作功能单元的哪个控制项
         * @return int 0:成功,其他:错误码
         */
        int read(const EndpointInfo& endpoint, std::vector<uint8_t>& out, size_t length, 
                    uint32_t timeoutMs = 1000, uint8_t entityId = 0x00, uint8_t controlSelector = 0x00);

        /**
         * @brief 异步写：提交成功后立即返回，完成时在事件线程回调 callback
         * 
         * @param endpoint 要写端点的信息
         * @param data 要发送的数据(内部会拷贝，调用方不必保活)
         * @param timeoutMs 0 表示一直等待，单位毫秒
         * @param callback 发送数据完成后的回调函数
         * @param entityId 仅向控制点写数据时需要传入，表示要操作哪个 UVC 功能单元
         * @param controlSelector 仅向控制点写数据时需要传入，表示要操作功能单元的哪个控制项
         * @return int 0:成功提交数据发送请求 其他:错误码
         */
        int write(const EndpointInfo& endpoint, const std::vector<uint8_t>& data,
                uint32_t timeoutMs = 0, TransferCallback callback = nullptr, 
                uint8_t entityId = 0x00, uint8_t controlSelector = 0x00);

        /**
         * @brief 给指定的端点开启流式读 先把 transferCount 个 URB 全部提交再返回 后续该端点数据仅异步读否则两边数据都可能有不同程度的缺* 失
         * 
         * @param endpoint 给定端点信息以指定端点开启流式读取(该端点方向一定是IN)
         * @param config 流式读取配置
         * @param callback 异步读取回调
         * @return int 0: 开起成功 其他开启失败错误码
         */
        int startStream(const EndpointInfo& endpoint, TransferCallback callback);

        /**
         * @brief 给定端点信息停止指定端点流式读取(现仅支持批量端点)
         * 
         * @param endpoint 给定端点信息以指定端点停止流式读取
         * @return int 0:关闭成功 返回 MV_E_BUSY 表示等待回收超时 其他错误码
         */
        int stopStream(const EndpointInfo& endpoint);

        // ------ 当前搜索设备的时候仅搜索当前设备激活的配置的接口
        /**
         * @brief 获取当前设备中符合端点搜索的配置列表
         * 
         * @return 配置列表
         */
        std::list<DeviceConfiguration> getDeviceConfigs() const;

        /**
         * @brief 获取当前激活的配置标号即DeviceConfiguration::configuration
         * 
         * @return int -1:无效配置标号 > 0:正确编号 其他:错误
         */
        int curActivateConfigNum() const;

        /**
         * @brief 激活指定配置编号的配置
         * 
         * @param configNum 配置编号
         * @return int 0:成功 其他:错误码
         */
        int activateConfig(int configNum);

        /**
         * @brief 获取当前激活的配置
         * 
         * @return const DeviceConfiguration 当前激活的配置信息
         */
        const DeviceConfiguration curActivateConfig() const;
        
        /**
         * @brief 设置当前搜索设备得协议条件，默认支持UVC、USB3 Vision,除非需要支持非标准设备时无需修改
         * 
         * @param agreements 
         */
        static void setSupportAgreement(const std::vector<EndPointAgreement>& agreements);
        static std::vector<EndPointAgreement> supportAgreement();


    #ifdef _DEBUG
        // 运行统计(调试/监控用)
        Protocol::StreamStats streamStats() const;
    #endif

    private:
        class libusbDrivImpl;
        libusbDrivImpl* d;
    };
}
