#pragma once
#include "include/GZCameraDevice.h"

#include <map>
#include <string>

namespace Protocol 
{
    class USBDevice;
}

namespace device
{
    class USBCameraDevice : public gzs::dev::CameraDevice
    {
    public:
        USBCameraDevice();
        ~USBCameraDevice();

        int connectDevice(IN const MV_CC_DEVICE_INFO& info) override;
        void disconnectDevice() override;
        bool isConnect() const override;

        int send(IN const ProtocolPack& pack) override;
        std::optional<ProtocolPack> receive() override;
        int receive(IN OUT std::vector<char>& data, IN size_t length) override;

        int startStreaming() override;
        int stopStreaming() override;

        int property(IN uint8_t key, IN const std::any& value) override;
        std::optional<std::any> property(IN uint8_t key) override;

        int isDeviceAccessible(IN uint32_t accessMode) override;
        int setTriggerMode(IN int mode) override;
        void setTriggerCallBackFun(IN gzs::dev::OutputImageCallBack fun) override;
        void setCurTriggerSource(IN uint32_t value) override;


        static int SearchDevice(std::map<std::string, std::any>& infos);

    private:
        Protocol::USBDevice* m_pUSBDevice = nullptr;
    };
}