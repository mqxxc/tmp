#pragma once
#include "include/GZCameraDevice.h"

#include <map>
#include <memory>

namespace Protocol 
{
    class USBTransportLayer;
}

namespace Device 
{
    class PacketAssembler;
}

namespace Tool 
{
    class SyncEvent;
    class FrameBuffer;
    class EventDistrib;
    class EventPack;
}

namespace USBDevice
{
    class IVideoCapture;
    /**
     * @brief 实现以UVC协议的相机设备接口
     * 
     */
    class USBCameraDevice : public gzs::dev::CameraDevice
    {
    public:
        USBCameraDevice();
        ~USBCameraDevice();

        int connectDevice(IN const MV_CC_DEVICE_INFO& info) override;
        
        void disconnectDevice() override;

        bool isConnected() const override;

        int send(IN const gzs::dev::ProtocolPack& pack, uint32_t timeoutMs = 3000) override;

        int startStreaming() override;

        int stopStreaming() override;

        int softTriggerOnce() override;

        int checkProperty(IN uint32_t key) override;

        int setProperty(IN uint32_t key, IN const std::any& value) override;

        std::any getPropertySimple(IN uint32_t key, IN const std::any& defValue) override;

        int getProperty(IN uint32_t key, IN OUT std::any& outValue) override;

        int isDeviceAccessible(IN uint32_t accessMode) override;

        int setTriggerMode(IN uint32_t mode) override;
        void setTriggerCallBackFun(IN gzs::dev::OutputImageCallBack fun, IN void* userData) override;
        int setCurTriggerSource(IN uint32_t value) override;

        static int searchDevice(IN OUT MV_CC_DEVICE_INFO_LIST& infos);

    private:
        // ======================== 回调函数 =======================
        void captureImage(const MV_FRAME_OUT&);
        void captureCtrInData(int state, const uint8_t* data, size_t length, void* userData);
        void eventDistributionThread(Tool::EventPack* ev);
        void deviceStateChanged();                                              // 设备拔出事件回调

    private:
        Protocol::USBTransportLayer* m_pUSBDevice = nullptr;                    // 控制设备实例
        IVideoCapture* m_videoCap = nullptr;                                    // 取图像数据实例
        std::map<uint16_t, std::shared_ptr<Tool::SyncEvent>> m_request;         // 请求同步事件管理
        Tool::FrameBuffer* m_frameBuffer = nullptr;                             // 帧缓冲池
        Tool::EventDistrib* m_eventDistribution = nullptr;                      // 外部事件分发线程
        Device::PacketAssembler* m_apcketAssembler = nullptr;                   // 控制命令拼包辅助函数

        gzs::dev::OutputImageCallBack m_outputImageCallBack = nullptr;          // 图像数据回调
        void* m_pOutputImageData = nullptr;                                     // 图像数据回调自定义数据
    };
}