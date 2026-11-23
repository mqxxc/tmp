#ifndef _CAMERA_EXPORT_H_
#define _CAMERA_EXPORT_H_

#include "GZCameraSDKDef.h"
#include "CameraParams.h"

typedef void* MV_CC_HANDLE;
#define MV_CC_HANDLE_SIZE sizeof(MV_CC_HANDLE)
typedef void(__stdcall *OutputImageCallBack)(unsigned char * pData, MV_FRAME_OUT_INFO_EX* pFrameInfo, void* pUser);

#ifdef __cplusplus
extern "C" {
#endif 

//获取版本号
MV_CAMCTRL_API unsigned int __stdcall MV_CC_GetSDKVersion();

//设置日志
MV_CAMCTRL_API unsigned int __stdcall MV_CC_SetLog(IN bool open, IN const char* path = "\0");

//初始化库
MV_CAMCTRL_API int __stdcall MV_CC_Initialize();

//反初始化库
MV_CAMCTRL_API int __stdcall MV_CC_Finalize();

//枚举设备信息
MV_CAMCTRL_API int __stdcall MV_CC_EnumDevices(IN unsigned int nTLayerType, IN OUT MV_CC_DEVICE_INFO_LIST* pstDevList);

//检查设备权限
MV_CAMCTRL_API int __stdcall MV_CC_IsDeviceAccessible(IN MV_CC_HANDLE handle, IN unsigned int nAccessMode);

//创建设备句柄
MV_CAMCTRL_API int __stdcall MV_CC_CreateHandleWithoutLog(IN OUT MV_CC_HANDLE* handle, IN const MV_CC_DEVICE_INFO* pstDevInfo);

//打开设备
MV_CAMCTRL_API int __stdcall MV_CC_OpenDevice(IN MV_CC_HANDLE* handle);

//开启/关闭触发模式
MV_CAMCTRL_API int __stdcall MV_CC_SetTriggerMode(IN MV_CC_HANDLE handle, IN unsigned int nMode);

//注册触发回调函数数据会经过回调函数中返回
MV_CAMCTRL_API int __stdcall MV_CC_RegisterImageCallBack(IN void* handle, OutputImageCallBack cbOutput,
                                                         IN void* pUser);

//设置触发源(硬触发/软触发)
MV_CAMCTRL_API int __stdcall MV_CC_SetTriggerSource(IN MV_CC_HANDLE handle, const unsigned int nValue);

//开启数据流
MV_CAMCTRL_API int __stdcall MV_CC_StartGrabbing();

//关闭数据流
MV_CAMCTRL_API int __stdcall MV_CC_StopGrabbing();

//主动软触发一次(仅在设置软触发时生效)
MV_CAMCTRL_API int __stdcall MV_CC_TriggerSoftwareExecut();

//关闭设备
MV_CAMCTRL_API int __stdcall MV_CC_CloseDevice();

//释放句柄
MV_CAMCTRL_API int __stdcall MV_CC_DestroyHandle();

//设置曝光时间
MV_CAMCTRL_API int __stdcall MV_CC_SetExposureTime();

//设置帧率
MV_CAMCTRL_API int __stdcall MV_CC_SetGain();

//设置像素格式以及gamma值
MV_CAMCTRL_API int __stdcall MV_CC_SetGamma();

//设置图像选装角度
MV_CAMCTRL_API int __stdcall MV_CC_RotateImage();		

//获取相机属性
MV_CAMCTRL_API int __stdcall MV_CC_GetFloatValue();
MV_CAMCTRL_API int __stdcall MV_CC_GetEnumValue();

//设置相机属性
MV_CAMCTRL_API int __stdcall MV_CC_SetFloatValue();
MV_CAMCTRL_API int __stdcall MV_CC_SetEnumValue();

#ifdef __cplusplus
}
#endif 

#endif  //_CAMERA_EXPORT_H_