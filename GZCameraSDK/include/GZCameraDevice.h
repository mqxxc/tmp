#pragma once
#include "GZCameraSDKDef.h"
#include "CameraParams.h"
#include "ProtocolPack.h"

#include <vector>
#include <functional>
#include <any>

namespace gzs::dev 
{
    /**
     * @brief 开启流后，图像数据回调函数定义
     * 
     */
    using OutputImageCallBack = std::function<void(std::vector<uint8_t> pData, MV_FRAME_OUT_INFO_EX* pFrameInfo, void* pUser)>;

    /**
     * @brief 相机设备类
     * 
     */
    class CameraDevice
    {
    public:
        CameraDevice() = default;
        virtual ~CameraDevice() = default;

    public:
        /**
         * @brief 根据设备信息连接设备
         * 
         * @param info 
         * @return int MV_OK:成功 其他:错误码
         */
        virtual int connectDevice(IN const MV_CC_DEVICE_INFO& info) = 0;

        /**
         * @brief 断开连接设备
         * 
         */
        virtual void disconnectDevice() = 0;

        /**
         * @brief 判断设备是否连接
         * 
         * @return true 当前设备处于连接状态
         * @return false 当前设备处于未连接设备
         */
        virtual bool isConnected() const = 0;

        /**
         * @brief 确定当前设备支持的打开某个权限
         * 
         * @param accessMode 权限ID
         * @return int MV_OK:有权限 MV_E_SUPPORT: 无权限 其他:错误码
         */
        virtual int isDeviceAccessible(IN uint32_t accessMode) = 0;

    public:

        /**
         * @brief 设置触发模式开启或关闭
         * 
         * @param mode MV_CAM_TRIGGER_MODE枚举
         * @return int MV_OK:成功 其他:错误码
         */
        virtual int setTriggerMode(IN int mode) = 0;

        /**
         * @brief 设置触发源(软/硬触发) 仅在触发模式开启时生效
         * 
         * @param value MV_CAM_TRIGGER_SOURCE枚举
         * @return int MV_OK:成功 其他:错误码
         */
        virtual int setCurTriggerSource(IN uint32_t value) = 0;

        /**
         * @brief 软触发一次
         * 
         * @return int MV_OK:成功 其他:错误码
         */
        virtual int softTriggerOnce() = 0;
    
        /**
         * @brief 开启图像数据流 重复调用无效果且返回MV_OK 仅在触发模式关闭时有效
         * 
         * @return int MV_OK:成功 其他:错误码
         */
        virtual int startStreaming() = 0;

        /**
         * @brief 关闭数据流
         * 
         * @return int MV_OK:成功 其他:错误码
         */
        virtual int stopStreaming() = 0;

        /**
         * @brief 设置获取图像数据的回调函数
         * 
         * @param fun 回调函数
         * @param userData 
         */
        virtual void setTriggerCallBackFun(IN OutputImageCallBack fun, IN void* userData) = 0;
    
    public:

        /**
         * @brief 以同步的方式发送数据
         * 
         * @param pack 待发送数据包
         * @param timeoutMs 异步发送超时时间 0:永不超时
         * @return int MV_OK:成功 其他:错误码
         */
        virtual int send(IN const ProtocolPack& pack, uint32_t timeoutMs = 3000) = 0;

    public:
        /**
         * @brief set属性
         * 
         * @param key 属性枚举
         * @param value 获取的属性值覆盖value
         * @return int MV_OK:成功 其他:错误码
         */
        virtual int setProperty(IN uint32_t key, IN const std::any& value) = 0;

        /**
         * @brief get属性
         * 
         * @param key 属性key
         * @param defValue 获取属性值失败时给定的默认值
         * @return std::any 对应的属性值
         */
        virtual std::any getPropertySimple(IN uint32_t key, IN const std::any& defValue = {}) = 0;

        /**
         * @brief Get 属性
         * 
         * @param key 属性key
         * @param outValue 获取的值 如果获取失败,该值无效
         * @return int 错误码
         */
        virtual int getProperty(IN uint32_t key, IN OUT std::any& outValue) = 0;

        /**
         * @brief 查询属性是否可用
         * 
         * @param key 属性枚举
         * @return int MV_OK:有该属性 MV_E_SUPPORT: 无该属性 其他:错误码
         */
        virtual int checkProperty(IN uint32_t key) = 0;
    };
}

#ifdef __cplusplus
extern "C" 
{
#endif
    /**
     * @brief 搜索设备
     * 
     * @param nTLayerType 传输协议 诸如MV_USB_DEVICE等枚举
     * @param infoList 存储搜索的设备信息
     * @return int MV_OK:成功 其他:错误码
     */
    MV_CAMCTRL_API int SearchDevice(IN uint32_t nTLayerType, IN OUT MV_CC_DEVICE_INFO_LIST& infoList);

    /**
     * @brief 根据指定传输协议类型创建设备类
     * 
     * @param nTLayerType 传输协议 诸如MV_USB_DEVICE等枚举
     * @param info 预留信息
     * @return int MV_OK:成功 其他:错误码
     */
    MV_CAMCTRL_API gzs::dev::CameraDevice* CreateCameraDevice(IN uint32_t nTLayerType, IN void* info/*预留*/);

    /**
     * @brief 释放由CreateCameraDevice创建的设备类资源并置设备类指针为nullptr
     * 
     * @param obj 指向设备类资源对象指针的指针
     * @return int MV_OK:成功 其他:错误码 
     */
    MV_CAMCTRL_API void ReleaseCameraDevice(IN OUT gzs::dev::CameraDevice** obj);
#ifdef __cplusplus
}
#endif