#pragma once
#include "GZCameraSDKDef.h"
#include "CameraParams.h"
#include "ProtocolPack.h"

#include <vector>
#include <functional>
#include <optional>
#include <any>

namespace gzs 
{
    namespace dev 
    {
        using OutputImageCallBack = std::function<void(std::vector<char*> pData, MV_FRAME_OUT_INFO_EX* pFrameInfo, void* pUser)>;

        class CameraDevice
        {
        public:
            CameraDevice() = default;
            virtual ~CameraDevice() = default;

        public:
            // 根据设备信息连接设备
            // return MvErrorDefine.h中的code
            virtual int connectDevice(IN const MV_CC_DEVICE_INFO& info) = 0;

            // 断开连接
            virtual void disconnectDevice() = 0;

            // 判断设备是否连接
            virtual bool isConnected() const = 0;

        public:
            // 非阻塞发送数据
            // pack:待发送数据包
            // retrun 0:成功 其他:错误码
            virtual int send(IN const ProtocolPack& pack, uint32_t timeoutMs = 3000) = 0;

            // 读取数据
            
            // 同步尝试读取一个包(两种读取方法都是读取流中的数据，同时仅能调用一个读数据)
            // return 返回一个数据包一定需要判std::nullopt_t
            virtual std::optional<ProtocolPack> receive(uint32_t timeoutMs = 3000) = 0;

            // 同步尝试读取length字节的数据并覆盖到data中
            // return 实际读取数据字节数， 负数:出错
            virtual int receive(IN OUT std::vector<char>& data, IN size_t length, uint32_t timeoutMs = 3000) = 0;

        public:
            // 开启数据流(后续持续软触发)
            // 重复调用无效果且返回0
            // return 错误码
            virtual int startStreaming() = 0;

            // 关闭数据流
            virtual int stopStreaming() = 0;
            
            // 确定当前设备是拥有某个权限
            // accessMode: 
            virtual int isDeviceAccessible(IN uint32_t accessMode) = 0;

            //设置触发模式开启或关闭
            virtual int setTriggerMode(IN int mode) = 0;

            //设置开启触发模式后从流中获取数据的回调函数
            virtual void setTriggerCallBackFun(IN OutputImageCallBack fun) = 0;

            //设置触发源(软/硬触发,但是下位机说仅有软触发)
            virtual void setCurTriggerSource(IN uint32_t value) = 0;

        public:
            // set属性
            // key:属性枚举
            // value:获取的属性值覆盖value
            // return 0:获取成功 其他:错误
            virtual int setProperty(IN uint32_t key, IN OUT const std::any& value) = 0;

            // get属性
            // key:属性枚举
            // return 返回属性值
            virtual std::optional<std::any> getProperty(IN uint32_t key, IN const std::any& defValue = {}) = 0;

            // 查询属性是否可用
            virtual int checkProperty(IN uint32_t key) = 0;
        };
    }
}

#ifdef __cplusplus
extern "C" 
{
#endif
    // 搜索设备
    // infoList:存放搜索信息
    // return 成功返回0,失败返回-1
    MV_CAMCTRL_API int SearchDevice(IN uint32_t nTLayerType, IN OUT MV_CC_DEVICE_INFO_LIST& infoList);

    // 根据指定传输协议类型创建设备类
    // nTLayerType:设备类型
    // info:预留信息
    // return:设备类指针 失败返回nullptr
    MV_CAMCTRL_API gzs::dev::CameraDevice* CreateCameraDevice(IN uint32_t nTLayerType, IN void* info /*预留*/);

    // 释放设备类资源并置设备类指针为nullptr
    // obj:指向由CreateCameraDevice创建的设别类对象指针的地址
    MV_CAMCTRL_API void ReleaseCameraDevice(IN OUT gzs::dev::CameraDevice** obj);
#ifdef __cplusplus
}
#endif