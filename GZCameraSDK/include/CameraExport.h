#ifndef _CAMERA_EXPORT_H_
#define _CAMERA_EXPORT_H_

#include "CameraParams.h"
#include "GZCameraSDKDef.h"

typedef void* MV_CC_HANDLE;
#define MV_CC_HANDLE_SIZE sizeof(MV_CC_HANDLE)
typedef void(__stdcall* MvImageCallbackEx)(unsigned char* pData,
                                           MV_FRAME_OUT_INFO_EX* pFrameInfo,
                                           void* pUser);

#ifdef __cplusplus
extern "C"
{
#endif

    /**
     * @brief 获取版本号
     * |主    |次    |修正  |  测试|
     * @return unsigned int 版本号对应位组合
     */
    MV_CAMCTRL_API unsigned int __stdcall MV_CC_GetSDKVersion();

    /**
     * @brief 设置SDK日志 默认关闭 调用应在初始化库之前 否则不生效
     *
     * @param open 是否生成日志
     * @param path 日志路径
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_SetLog(IN bool open,
                                              IN const char* path = "\0");

    /**
     * @brief 初始化库
     *
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_Initialize();

    /**
     * @brief 反初始化
     *
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_Finalize();

    /**
     * @brief 枚举当前设备信息
     *
     * @param nTLayerType 设备类型
     * @param pstDevList 输出的可用设备列表
     * @return int MV_OK: 成功 其他:错误码
     * @remarks 设备列表的内存是在SDK内部分配的
     * 多线程调用该接口时会进行设备列表内存的释放和申请
     * 建议尽量避免多线程枚举操作。
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_EnumDevices(IN unsigned int nTLayerType,
                      IN OUT MV_CC_DEVICE_INFO_LIST* pstDevList);

    /**
     * @brief 设备是否可达
     *
     * @param handle 设备句柄 由MV_CC_CreateHandleWithoutLog获取到的句柄
     * @param nAccessMode 访问权限 输入MV_ACCESS_Exclusive等访问方式枚举
     * @return int 权限支持状态
     * @remarks 读取设备CCP寄存器的值，判断当前状态是否具有某种访问权限。 \n
             如果设备不支持MV_ACCESS_ExclusiveWithSwitch、MV_ACCESS_ControlWithSwitch、MV_ACCESS_ControlSwitchEnableWithKey这三种模式，接口返回false。目前设备不支持这3种抢占模式，国际上主流的厂商的设备也都暂不支持这3种模式。
     \n 该接口不支持CameraLink设备。
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_IsDeviceAccessible(IN MV_CC_HANDLE handle,
                             IN unsigned int nAccessMode);

    /**
     * @brief 创建设备句柄
     *
     * @param handle 指向设备句柄的指针
     * @param pstDevInfo 欲打开设备的信息
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_CreateHandleWithoutLog(IN OUT MV_CC_HANDLE* handle,
                                 IN const MV_CC_DEVICE_INFO* pstDevInfo);
    /**
     * @brief 释放句柄
     *
     * @param handle 设备句柄指针
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_DestroyHandle(IN MV_CC_HANDLE* handle);

    /**
     * @brief 打开设备
     *
     * @param handle 指向设备句柄的指针
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_OpenDevice(IN MV_CC_HANDLE handle);

    /**
     * @brief 关闭设备
     *
     * @param handle 设备句柄
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_CloseDevice(IN MV_CC_HANDLE handle);

    /**
     * @brief 设置连续触发模式
     *
     * @param handle 设备句柄
     * @param nMode 连续触发模式 MV_CAM_TRIGGER_MODE枚举值
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_SetTriggerMode(IN MV_CC_HANDLE handle,
                                                      IN unsigned int nMode);

    /**
     * @brief 注册触发回调函数 之后数据会经过回调函数中返回
     * 数据仅在回调过程中有效
     *
     * @param handle 设备句柄
     * @param cbOutput 回调函数
     * @param pUser 回调函数最后一个参数
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_RegisterImageCallBack(IN void* handle, MvImageCallbackEx cbOutput,
                                IN void* pUser);
    /**
     * @brief 设置触发源
     *
     * @param handle 设备句柄
     * @param nValue 由MV_CAM_TRIGGER_SOURCE指定的枚举值
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_SetTriggerSource(IN MV_CC_HANDLE handle, const unsigned int nValue);

    /**
     * @brief 开启数据流
     *
     * @param handle 设备句柄
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_StartGrabbing(IN MV_CC_HANDLE handle);

    /**
     * @brief 关闭数据流
     *
     * @param handle 设备句柄
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_StopGrabbing(IN MV_CC_HANDLE handle);

    /**
     * @brief 主动软触发一次 仅在设置软触发时生效
     *
     * @param handle 设备句柄
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_TriggerSoftwareExecute(IN MV_CC_HANDLE handle);

    /**
     * @brief 设置曝光时间
     *
     * @param handle 设备句柄
     * @param fValue 想要设置的相机曝光时间
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_SetExposureTime(IN MV_CC_HANDLE handle,
                                                       IN const float fValue);

    /**
     * @brief 设置帧率
     *
     * @param handle 设备句柄
     * @param fValue 想要设置的相机帧率
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_SetGain(IN MV_CC_HANDLE handle,
                                               IN const float fValue);

    /**
     * @brief 设置Gamma值
     *
     * @param handle 设备句柄
     * @param fValue 想要设置的相机Gamma值
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_SetGamma(IN MV_CC_HANDLE handle,
                                                IN const float fValue);

    /**
     * @brief 设置图像旋转角度
     *
     * @param handle 设备句柄
     * @param pstRotateParam 图像旋转参数结构体
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_RotateImage(IN MV_CC_HANDLE handle,
                      IN OUT MV_CC_ROTATE_IMAGE_PARAM* pstRotateParam);

    // -------------------- 获取相机属性

    /**
     * @brief 获取Integer属性值
     *
     * @param handle 设备句柄
     * @param strKey 属性键值
     * @param pstIntValue 返回给调用者有关设备属性结构体指针
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_GetIntValueEx(IN MV_CC_HANDLE handle, IN const char* strKey,
                        OUT MVCC_INTVALUE_EX* pstIntValue);

    /**
     * @brief 获取Float属性值
     *
     * @param handle 设备句柄
     * @param strKey 属性键值
     * @param pstFloatValue 返回给调用者有关设备属性结构体指针
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_GetFloatValue(IN MV_CC_HANDLE handle, IN const char* strKey,
                        OUT MVCC_FLOATVALUE* pstFloatValue);

    /**
     * @brief 获取Enum属性值
     *
     * @param handle 设备句柄
     * @param strKey 属性键值
     * @param pstEnumValue 返回给调用者有关设备属性结构体指针
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_GetEnumValue(IN MV_CC_HANDLE handle, IN const char* strKey,
                       OUT MVCC_ENUMVALUE* pstEnumValue);

    /**
     * @brief 获取Bool属性值
     *
     * @param handle 设备句柄
     * @param strKey 属性键值
     * @param pbValue 返回给调用者有关设备属性结构体指针
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_GetBoolValue(IN MV_CC_HANDLE handle,
                                                    IN const char* strKey,
                                                    OUT bool* pbValue);

    /**
     * @brief 获取String属性值
     *
     * @param handle 设备句柄
     * @param strKey 属性键值
     * @param pstStringValue 返回给调用者有关设备属性结构体指针
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_GetStringValue(IN MV_CC_HANDLE handle, IN const char* strKey,
                         OUT MVCC_STRINGVALUE* pstStringValue);

    // -------------------- 设置相机属性

    /**
     * @brief 设置Integer型属性值
     *
     * @param handle 设备句柄
     * @param strKey 属性键值
     * @param pstIntValue 想要设置的相机的属性值
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall
    MV_CC_SetIntValueEx(IN MV_CC_HANDLE handle, IN const char* strKey,
                        OUT MVCC_INTVALUE_EX* pstIntValue);

    /**
     * @brief 设置Float型属性值
     *
     * @param handle 设备句柄
     * @param strKey 属性键值
     * @param fValue 想要设置的相机的属性值
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_SetFloatValue(IN MV_CC_HANDLE handle,
                                                     IN const char* strKey,
                                                     IN float fValue);

    /**
     * @brief 设置Enum型属性值
     *
     * @param handle 设备句柄
     * @param strKey 属性键值
     * @param nValue 想要设置的相机的属性值
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_SetEnumValue(IN MV_CC_HANDLE handle,
                                                    IN const char* strKey,
                                                    IN unsigned int nValue);

    /**
     * @brief 设置Bool型属性值
     *
     * @param handle 设备句柄
     * @param strKey 属性键值
     * @param bValue 想要设置的相机的属性值
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_SetBoolValue(IN MV_CC_HANDLE handle,
                                                    IN const char* strKey,
                                                    IN bool bValue);

    /**
     * @brief 设置String型属性值
     *
     * @param handle 设备句柄
     * @param strKey 属性键值
     * @param strValue 想要设置的相机的属性值
     * @return int MV_OK: 成功 其他:错误码
     */
    MV_CAMCTRL_API int __stdcall MV_CC_SetStringValue(IN MV_CC_HANDLE handle,
                                                      IN const char* strKey,
                                                      IN const char* strValue);

#ifdef __cplusplus
}
#endif

#endif //_CAMERA_EXPORT_H_