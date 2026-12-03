#include "include/internal/protocol/usb3/libusbDriv.h"
#include "include/MvErrorDefine.h"

#include "libusb/libusb.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>
#include <map>

namespace Protocol
{
    // libusb 错误码 -> SDK 错误码 
    int toMvError(int libusbError)
    {
        switch (libusbError)
        {
        case LIBUSB_SUCCESS:             return static_cast<int>(MV_OK);
        case LIBUSB_ERROR_IO:            return static_cast<int>(MV_E_USB_READ);
        case LIBUSB_ERROR_INVALID_PARAM: return static_cast<int>(MV_E_PARAMETER);
        case LIBUSB_ERROR_ACCESS:        return static_cast<int>(MV_E_ACCESS_DENIED);
        case LIBUSB_ERROR_NO_DEVICE:     return static_cast<int>(MV_E_USB_DEVICE);
        case LIBUSB_ERROR_NOT_FOUND:     return static_cast<int>(MV_E_HANDLE);
        case LIBUSB_ERROR_BUSY:          return static_cast<int>(MV_E_BUSY);
        case LIBUSB_ERROR_TIMEOUT:       return static_cast<int>(MV_E_GC_TIMEOUT);
        case LIBUSB_ERROR_OVERFLOW:      return static_cast<int>(MV_E_BUFOVER);
        case LIBUSB_ERROR_PIPE:          return static_cast<int>(MV_E_USB_DEVICE);
        case LIBUSB_ERROR_INTERRUPTED:   return static_cast<int>(MV_E_USB_UNKNOW);
        case LIBUSB_ERROR_NO_MEM:        return static_cast<int>(MV_E_RESOURCE);
        case LIBUSB_ERROR_NOT_SUPPORTED: return static_cast<int>(MV_E_SUPPORT);
        default:                         return static_cast<int>(MV_E_USB_UNKNOW);
        }
    }

    // libusb 传输状态 -> SDK 错误码 
    int transferStatusToMv(libusb_transfer_status status)
    {
        switch (status)
        {
        case LIBUSB_TRANSFER_COMPLETED: return static_cast<int>(MV_OK);
        case LIBUSB_TRANSFER_ERROR:     return static_cast<int>(MV_E_USB_READ);
        case LIBUSB_TRANSFER_TIMED_OUT: return static_cast<int>(MV_E_GC_TIMEOUT);
        case LIBUSB_TRANSFER_CANCELLED: return static_cast<int>(MV_E_CALLORDER);
        case LIBUSB_TRANSFER_STALL:     return static_cast<int>(MV_E_USB_DEVICE);
        case LIBUSB_TRANSFER_NO_DEVICE: return static_cast<int>(MV_E_USB_DEVICE);
        case LIBUSB_TRANSFER_OVERFLOW:  return static_cast<int>(MV_E_BUFOVER);
        default:                        return static_cast<int>(MV_E_USB_UNKNOW);
        }
    }

    // ---- USB3Vision 协议端点搜搜条件 ---- 
    // crtIn: 属于0x00接口, Bulk IN
    // crtOut:属于0x00接口, Bulk OUT
    // stream: 属于0x02接口, Bulk IN
    // event: 可选,属于0x01接口, Bulk IN
    bool isCrtInEndpoint_U3V(uint8_t interfaceClass, uint8_t interfaceNum, bool isIN, uint8_t pointType)
    {
        return interfaceClass == LIBUSB_CLASS_MISCELLANEOUS &&
             interfaceNum == 0x00 &&
             isIN &&
             (pointType & LIBUSB_TRANSFER_TYPE_MASK) == LIBUSB_TRANSFER_TYPE_BULK;
    }

    bool isCrtOutEndpoint_U3V(uint8_t interfaceClass, uint8_t interfaceNum, bool isIN, uint8_t pointType)
    {
        return interfaceClass == LIBUSB_CLASS_MISCELLANEOUS &&
             interfaceNum == 0x00 &&
             !isIN &&
             (pointType & LIBUSB_TRANSFER_TYPE_MASK) == LIBUSB_TRANSFER_TYPE_BULK;
    }

    bool isSteamEndpoint_U3V(uint8_t interfaceClass, uint8_t interfaceNum, bool isIN, uint8_t pointType)
    {
        return interfaceClass == LIBUSB_CLASS_MISCELLANEOUS &&
             interfaceNum == 0x02 &&
             isIN &&
             (pointType & LIBUSB_TRANSFER_TYPE_MASK) == LIBUSB_TRANSFER_TYPE_BULK;
    }

    bool isEventEndpoint_U3V(uint8_t interfaceClass, uint8_t interfaceNum, bool isIN, uint8_t pointType)
    {
        return interfaceClass == LIBUSB_CLASS_MISCELLANEOUS &&
             interfaceNum == 0x01 &&
             isIN &&
             (pointType & LIBUSB_TRANSFER_TYPE_MASK) == LIBUSB_TRANSFER_TYPE_BULK;
    }

    // 查找到所有需要的端点
    bool isScanFinish_U3V(const DeviceConfiguration& info)
    {
        return info.crtINEndPoint.endPoint != 0 
            && info.crtOUTEndPoint.endPoint != 0
            && info.streamEndPoint.endPoint != 0;
    }

    // ---- UVC 协议端点搜搜条件 ---- 
    // 控制端点(输入和输出): 所属接口为设备级(端点0)bEndpointAddress固定为0x00(OUT)和0x80(IN)
    // 流端点: 视频流接口(vs)接口下某个备用设置中(Alt>0)中的同步或批量端点, IN方向
    // 事件端点: 可选,视频控制接口(VC)接口描述符之后，中断类型(bmAttributes的BIT0-1为11), IN方向
    bool isCrtInEndpoint_UVC(uint8_t interfaceClass, uint8_t interfaceSubClass, bool isIN, uint8_t pointType)
    {
        return false;
    }

    bool isCrtOutEndpoint_UVC(uint8_t interfaceClass, uint8_t interfaceSubClass, bool isIN, uint8_t pointType)
    {
        return false;
    }

    bool isSteamEndpoint_UVC(uint8_t interfaceClass, uint8_t interfaceSubClass, bool isIN, uint8_t pointType)
    {
        uint8_t transferType = (pointType & LIBUSB_TRANSFER_TYPE_MASK);
        return interfaceClass == LIBUSB_CLASS_VIDEO &&
             interfaceSubClass == 0x02 &&
             isIN &&
             ( transferType == LIBUSB_TRANSFER_TYPE_BULK || transferType == LIBUSB_TRANSFER_TYPE_ISOCHRONOUS);
    }

    bool isEventEndpoint_UVC(uint8_t interfaceClass, uint8_t interfaceSubClass, bool isIN, uint8_t pointType)
    {
        uint8_t transferType = (pointType & LIBUSB_TRANSFER_TYPE_MASK);
        return interfaceClass == LIBUSB_CLASS_VIDEO &&
             interfaceSubClass == 0x01 &&
             isIN && 
             (transferType == LIBUSB_TRANSFER_TYPE_INTERRUPT);
    }

    // 查找到所有需要的端点
    bool isScanFinish_UVC(const DeviceConfiguration& info)
    {
        return info.crtINEndPoint.endPoint == 0 
            && info.crtOUTEndPoint.endPoint == 0
            && info.streamEndPoint.endPoint != 0;
    }


    // ---- 当前搜索设备满足条件协议(默搜索支持 UCV、USB3Vision协议) ---- 
    static std::vector<EndPointAgreement> g_agreements = {
        {
            isCrtInEndpoint_U3V, 
            isCrtOutEndpoint_U3V, 
            isSteamEndpoint_U3V, 
            isEventEndpoint_U3V, 
            isScanFinish_U3V 
        },
        {
            isCrtInEndpoint_UVC,
            isCrtOutEndpoint_UVC,
            isSteamEndpoint_UVC,
            isEventEndpoint_UVC,
            isScanFinish_UVC
        }
    };

    // 端点是IN方向
    bool isInEndpoint(const libusb_endpoint_descriptor& endpoint)
    {
        return (endpoint.bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_IN;
    }

    // 检查当前确认的端点信息符合协议列表中的的某一个
    bool isScanFinish(const DeviceConfiguration& info)
    {
        for(const auto& it : g_agreements)
        {
            if(it.isSuccess != nullptr
                && it.isSuccess(info))
            {
                return true;
            }
        }

        return false;
    }
    
    // 扫描当前接口的备用配置中的端点
    // 接口(控制、流、事件)有不同的接口编号
    void scanEndpoints(libusb_context* ctx, const libusb_interface_descriptor& desc, DeviceConfiguration& info)
    {   
        for (int k = 0; k < desc.bNumEndpoints; ++k)
        {
            const libusb_endpoint_descriptor& endpoint = desc.endpoint[k];

            EndpointInfo* endPointPtr = nullptr;

            for(const auto& it : g_agreements)
            {
                if(it.crtIN != nullptr 
                    && it.crtIN(desc.bInterfaceClass, desc.bInterfaceSubClass, isInEndpoint(endpoint), endpoint.bEndpointAddress))
                {
                    endPointPtr = &info.crtINEndPoint;
                }

                if(it.crtOut != nullptr
                    && it.crtOut(desc.bInterfaceClass, desc.bInterfaceSubClass, isInEndpoint(endpoint), endpoint.bEndpointAddress))
                {
                    endPointPtr = &info.crtOUTEndPoint;
                }

                if(it.crtOut != nullptr
                    && it.crtOut(desc.bInterfaceClass, desc.bInterfaceSubClass, isInEndpoint(endpoint), endpoint.bEndpointAddress))
                {
                    endPointPtr = &info.streamEndPoint;
                }

                if(it.crtOut != nullptr
                    && it.crtOut(desc.bInterfaceClass, desc.bInterfaceSubClass, isInEndpoint(endpoint), endpoint.bEndpointAddress))
                {
                    endPointPtr = &info.eventEndPoint;
                }

                if(endPointPtr != nullptr)
                {
                    break;
                }
            }

            if(endPointPtr != nullptr)
            {
                endPointPtr->endPoint = endpoint.bEndpointAddress;
                endPointPtr->interfaceNumber = desc.bInterfaceNumber;
                endPointPtr->maxPacketSize = endpoint.wMaxPacketSize;

                libusb_ss_endpoint_companion_descriptor* companion = nullptr;
                if (libusb_get_ss_endpoint_companion_descriptor(ctx, &endpoint, &companion) ==
                        LIBUSB_SUCCESS &&
                    companion != nullptr)
                {// USB3 的突发长度在伴随描述符里(只用于诊断)
                    endPointPtr->maxburst = companion->bMaxBurst;
                    endPointPtr->wBytesPerInterval = companion->wBytesPerInterval;
                    libusb_free_ss_endpoint_companion_descriptor(companion);
                }
            }
        }
    }

    // 扫描一个usb设备
    bool scanDeviceEndpoints(libusb_context* ctx, libusb_device* device, DeviceConfiguration& info)
    {
        info = DeviceConfiguration{};

        // 获取当前激活的配置
        libusb_config_descriptor* config = nullptr;
        if (libusb_get_active_config_descriptor(device, &config) != LIBUSB_SUCCESS ||
            config == nullptr)
        {
            return false;
        }

        // 遍历当前配置的接口
        for (int i = 0; i < config->bNumInterfaces && isScanFinish(info); ++i)
        {
            // 遍历接口的备用设置
            for (int j = 0; j < config->interface[i].num_altsetting && isScanFinish(info); ++j)
            {
                // 获取当前备用配置下的接口描述内容
                const libusb_interface_descriptor& desc = config->interface[i].altsetting[j];
                if (desc.bNumEndpoints == 0)
                {// 此备用配置中不存在可用端点
                    continue;
                }

                scanEndpoints(ctx, desc, info);
            }
        }

        info.configuration = config->bConfigurationValue;
        libusb_free_config_descriptor(config);

        bool res = isScanFinish(info);
        if(res)
        {
            info.crtINEndPoint.isValid = res;
            info.crtOUTEndPoint.isValid = res;
            info.streamEndPoint.isValid = res;
            info.eventEndPoint.isValid = info.eventEndPoint.endPoint != 0 && res;
        }

        return res;
    }

    void readStringDescriptor(libusb_device_handle* handle, uint8_t index,
                              unsigned char* buffer, size_t bufferSize)
    {
        if (buffer == nullptr || bufferSize == 0)
        {
            return;
        }
        buffer[0] = '\0';
        if (index == 0)
        {
            return;
        }

        // libusb 最多写 length 字节且不保证以 0 结尾，这里自己补
        const int length = static_cast<int>(bufferSize - 1);
        const int ret = libusb_get_string_descriptor_ascii(handle, index, buffer, length);
        if (ret > 0)
        {
            const int end = (ret < length) ? ret : length;
            buffer[end] = '\0';
        }
    }

    int bcdToDecimal(unsigned int value)
    {
        return static_cast<int>(((value >> 4) & 0x0F) * 10 + (value & 0x0F));
    }

    // bcdDevice(如 0x0102) -> "v1.02"
    void formatDeviceVersion(unsigned short bcdDevice, unsigned char* buffer, size_t bufferSize)
    {
        if (buffer == nullptr || bufferSize == 0)
        {
            return;
        }
        std::snprintf(reinterpret_cast<char*>(buffer), bufferSize, "v%d.%02d",
                      bcdToDecimal((bcdDevice >> 8) & 0xFF),
                      bcdToDecimal(bcdDevice & 0xFF));
    }

    std::string toString(const unsigned char* value, size_t size)
    {
        if (value == nullptr || size == 0)
        {
            return std::string();
        }

        size_t length = 0;
        while (length < size && value[length] != '\0')
        {
            ++length;
        }
        return std::string(reinterpret_cast<const char*>(value), length);
    }

////////////////////////////////////libusbDrivImpl/////////////////////////////////
// libusbDriv 的实现体：上下文、句柄、事件线程、URB 池、在飞写请求 
    class libusbDriv::libusbDrivImpl
    {
    public:
        // 流式读用的一个 URB 槽位 
        struct StreamSlot
        {
            libusb_transfer*     transfer = nullptr;
            std::vector<uint8_t> buffer;
            bool                 inFlight = false;  // 已提交、回调未返回
        };

        // libusb_transfer::user_data，回调里据此找回 owner 和槽位 
        // 提交的URB槽回调中的libusb_transfer.user_data会拥有该类型的指针
        struct SlotContext
        {
            libusbDrivImpl*  owner = nullptr;
            uint8_t endpoint = 0;
            size_t index = 0;
        };

        // 一个异步写请求 
        struct WriteRequest
        {
            libusbDrivImpl*              owner = nullptr;
            libusb_transfer*             transfer = nullptr;
            std::vector<uint8_t>         buffer;
            libusbDriv::TransferCallback callback;
        };

        // 一个端点流式读的信息
        struct StreamReadInfo
        {
            std::vector<StreamSlot>                   slots;
            std::vector<std::unique_ptr<SlotContext>> slotContexts;
            libusbDriv::TransferCallback              streamCallback;
            bool                                      streaming = false;
            size_t                                    streamInFlight = 0;  // 提交中 + 回调执行中
            Protocol::StreamStats                     stats;
        };

        // ---- 当前设备 ---- 
        libusb_context*       ctx = nullptr;        // 上下文
        libusb_device_handle* handle = nullptr;     // 设备操作句柄
        USBDeviceConfig deviceConfig;               // 设备配置

        // ---- libusb异步事件回调 ---- 
        std::thread             eventThread;        // libusb回调事件循环线程
        std::thread::id         eventThreadId{};
        std::atomic<bool>       eventStop{ false }; 
        mutable std::mutex      mutex;
        std::condition_variable idleCv;

        // ----  ---- 
        /**
         * @brief 流式读
         * key:端点号
         * value:端点开启流的信息
         */
        std::map<uint8_t, std::shared_ptr<StreamReadInfo>> endPointStream;

        // ---- 异步写 ---- 
        std::unordered_set<WriteRequest*> pendingWrites;
        bool                              closing = false;

        void startEventThread();
        void stopEventThread();
        void eventLoop();
        bool isEventThread() const;

        std::shared_ptr<StreamReadInfo> getEndpointStream(uint8_t endpoint);

        void cancelStreamLocked(uint8_t endpoint);  // 取消
        void freeStreamLocked(uint8_t endpoint);    // 释放
        int  buildStreamLocked(uint8_t endpoint     
            , TransferCallback callback);                       // 绑定  
        int  shutdownStream(uint8_t endpoint);      // 关闭流

        static void LIBUSB_CALL onStreamTransfer(libusb_transfer* transfer);
        static void LIBUSB_CALL onWriteComplete(libusb_transfer* transfer);
    };

/////////////////////////////////// libusbDrivImpl ///////////////////////////////////
    void libusbDriv::libusbDrivImpl::startEventThread()
    {
        if (eventThread.joinable())
        {
            return;
        }

        eventStop.store(false, std::memory_order_release);
        eventThread = std::thread([this]() { eventLoop(); });

        // 等事件线程记录自己的 id，保证"回调内禁止调用 stopStream"的检测生效
        for (int i = 0; i < 1000; ++i)
        {
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (eventThreadId != std::thread::id())
                {
                    break;
                }
            }
            std::this_thread::yield();
        }
    }

    void libusbDriv::libusbDrivImpl::stopEventThread()
    {
        eventStop.store(true, std::memory_order_release);

        if (eventThread.joinable() && std::this_thread::get_id() != eventThread.get_id())
        {
            eventThread.join();     // 事件循环最多 kEventPollMs 后退出
        }
    }

    void libusbDriv::libusbDrivImpl::eventLoop()
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            eventThreadId = std::this_thread::get_id();
        }

        while (!eventStop.load(std::memory_order_acquire))
        {
            // 注意：timeout 设为 NULL 或者 nullptr 表示无限期阻塞！
            // 有事件时自动唤醒，没事件时操作系统挂起该线程，CPU 占用率为 0。
            int ret = libusb_handle_events(ctx);
            if(ret < 0)
            {// 出错

            }
        }

        {
            std::lock_guard<std::mutex> lock(mutex);
            eventThreadId = std::thread::id();
        }
    }

    bool libusbDriv::libusbDrivImpl::isEventThread() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return eventThreadId == std::this_thread::get_id();
    }

    std::shared_ptr<libusbDriv::libusbDrivImpl::StreamReadInfo> 
        libusbDriv::libusbDrivImpl::getEndpointStream(uint8_t point)
    {
        for(auto& endpoint : endPointStream)
        {
            if(endpoint.first == point)
            {
                return endpoint.second;
            }
        }
        return nullptr;
    }

    void libusbDriv::libusbDrivImpl::cancelStreamLocked(uint8_t endpoint)
    {
        auto stream = getEndpointStream(endpoint);
        if(stream != nullptr)
        {
            for (auto& slot : stream->slots)
            {
                if (slot.inFlight)
                {
                    // 异步取消：这里只是标记，完成回调仍在事件线程里派发
                    libusb_cancel_transfer(slot.transfer);
                }
            }
        }
    }

    void libusbDriv::libusbDrivImpl::freeStreamLocked(uint8_t point)
    {
        for(auto it = endPointStream.begin(); it != endPointStream.end(); ++it)
        {
            if(it->first == point)
            {
                for (auto& slot : it->second->slots)
                {
                    if (slot.transfer != nullptr)
                    {
                        libusb_free_transfer(slot.transfer);
                        slot.transfer = nullptr;
                    }
                }

                endPointStream.erase(it);
                break;
            }
        }
    }

    int libusbDriv::libusbDrivImpl::buildStreamLocked(uint8_t point, TransferCallback callback)
    {
        auto it = endPointStream.find(point);
        if(it != endPointStream.end())
        {
            endPointStream.erase(it);
        }
        endPointStream[point] = std::make_shared<StreamReadInfo>();
        auto& stream = endPointStream[point];
        stream->streamCallback = std::move(callback);

        try
        {
            stream->slots.resize(deviceConfig.urbConfig.transferCount);
            stream->slotContexts.reserve(deviceConfig.urbConfig.transferCount);

            for (size_t i = 0; i < deviceConfig.urbConfig.transferCount; ++i)
            {
                StreamSlot& slot = stream->slots[i];
                slot.transfer = libusb_alloc_transfer(0);
                if (slot.transfer == nullptr)
                {
                    freeStreamLocked(point);
                    return static_cast<int>(MV_E_RESOURCE);
                }

                slot.buffer.resize(deviceConfig.urbConfig.transferSize);

                auto context = std::make_unique<SlotContext>();
                context->owner = this;
                context->index = i;

                libusb_fill_bulk_transfer(slot.transfer,
                                        handle,
                                        deviceConfig.curDeviceConfig().streamEndPoint.endPoint,
                                        slot.buffer.data(),
                                        static_cast<int>(slot.buffer.size()),
                                        &libusbDrivImpl::onStreamTransfer,
                                        context.get(),
                                        static_cast<unsigned int>(deviceConfig.urbConfig.timeoutMs));
                stream->slotContexts.push_back(std::move(context));
            }
        }
        catch (const std::bad_alloc&)
        {
            freeStreamLocked(point);
            return static_cast<int>(MV_E_RESOURCE);
        }

        return static_cast<int>(MV_OK);
    }

// 停止流并回收：取消 -> 等回调全部返回 -> 释放 URB
// 只能在非事件线程调用(事件线程上等待会自锁)
    int libusbDriv::libusbDrivImpl::shutdownStream(uint8_t endpoint)
    {
        if (isEventThread())
        {
            return static_cast<int>(MV_E_CALLORDER);
        }

        std::unique_lock<std::mutex> lock(mutex);

        auto stream = getEndpointStream(endpoint);
        if (stream == nullptr || (!stream->streaming && stream->slots.empty()))
        {
            return static_cast<int>(MV_OK);
        }

        stream->streaming = false;
        cancelStreamLocked(endpoint);

        const bool drained = idleCv.wait_for(
            lock,
            std::chrono::milliseconds(deviceConfig.urbConfig.kDrainTimeoutMs),
            [stream]() { return stream->streamInFlight == 0; });

        if (!drained)
        {
            // 正常不会走到这里：说明回调卡住或事件线程已不可用。
            // 此时绝不能释放 URB(回调还在引用)，只能保留并上报错误。
            //logError("stopStream timeout: transfer callbacks are still running");
            return static_cast<int>(MV_E_BUSY);
        }

        freeStreamLocked(endpoint);
        return static_cast<int>(MV_OK);
    }

/////////////////////////////////// 回调 ///////////////////////////////////

    void LIBUSB_CALL libusbDriv::libusbDrivImpl::onStreamTransfer(libusb_transfer* transfer)
    {
        auto* context = static_cast<SlotContext*>(transfer->user_data);
        if (context == nullptr || context->owner == nullptr)
        {
            return;
        }

        libusbDrivImpl* impl = context->owner;
        const size_t index = context->index;
        const libusb_transfer_status status = transfer->status;
        const int actualLength = transfer->actual_length;

        bool     deliverData = false;
        bool     deliverError = false;
        int      errorCode = static_cast<int>(MV_OK);
        uint8_t* dataPointer = nullptr;
        size_t   dataLength = 0;

        auto stream = impl->getEndpointStream(context->endpoint);

        if(stream == nullptr)
        {
            return;
        }

        // 1) 更新状态并决定是否交付数据。
        //    注意：这里不减少 streamInFlight —— 整个回调(含用户回调)算一次"在飞"，
        //    stopStream() 必须等它彻底返回后才能释放缓冲区。
        {
            std::lock_guard<std::mutex> lock(impl->mutex);
            if (index >= stream->slots.size())
            {
                return;     // 理论上不会发生
            }

            StreamSlot& slot = stream->slots[index];
            slot.inFlight = false;
            ++stream->stats.transfersDone;

            switch (status)
            {
            case LIBUSB_TRANSFER_COMPLETED:
                if (actualLength > 0)
                {
                    stream->stats.bytesReceived += static_cast<uint64_t>(actualLength);
                    if (static_cast<size_t>(actualLength) < slot.buffer.size())
                    {
                        // 短包：设备侧没有填满缓冲区(帧边界 / FIFO 欠载)
                        ++stream->stats.shortPackets;
                    }
                    if (stream->streaming)
                    {
                        deliverData = true;
                        dataPointer = slot.buffer.data();
                        dataLength = static_cast<size_t>(actualLength);
                    }
                }
                break;

            case LIBUSB_TRANSFER_TIMED_OUT:
                // 用 timeout 做探活，超时后重新提交，属于正常现象
                ++stream->stats.timeouts;
                break;

            case LIBUSB_TRANSFER_CANCELLED:
                break;

            default:
                ++stream->stats.errors;
                if (stream->streaming)
                {
                    // 拔出/STALL/溢出：停止重新提交，取消其余 URB，并向上报一次错
                    stream->streaming = false;
                    deliverError = true;
                    errorCode = transferStatusToMv(status);
                    for (auto& other : stream->slots)
                    {
                        if (other.inFlight && other.transfer != transfer)
                        {
                            libusb_cancel_transfer(other.transfer);
                        }
                    }
                }
                break;
            }
        }

        // 2) 交付(不持锁)。用户回调里抛出的异常不能穿过 C 回调，否则 std::terminate。
        if (deliverData && stream->streamCallback)
        {
            try
            {
                stream->streamCallback(static_cast<int>(MV_OK), dataPointer, dataLength);
            }
            catch (...)
            {
                //logError("user stream callback threw an exception");
            }
        }
        else if (deliverError && stream->streamCallback)
        {
            try
            {
                stream->streamCallback(errorCode, nullptr, 0);
            }
            catch (...)
            {
                //logError("user stream callback threw an exception");
            }
        }

        // 3) 重新提交 + 收尾计数。
        //    重新提交放在用户回调之后：回调耗时自然形成对设备的背压，
        //    不会出现"数据还没处理完缓冲区就又被设备写满"的情况。
        {
            std::lock_guard<std::mutex> lock(impl->mutex);
            if (index >= stream->slots.size() || stream->slots[index].transfer != transfer)
            {
                return;     // 已被 stopStream 回收
            }

            const bool resubmit = stream->streaming &&
                                (status == LIBUSB_TRANSFER_COMPLETED ||
                                status == LIBUSB_TRANSFER_TIMED_OUT);

            if (resubmit)
            {
                const int ret = libusb_submit_transfer(transfer);
                if (ret == LIBUSB_SUCCESS)
                {
                    stream->slots[index].inFlight = true;
                    ++stream->stats.resubmitted;
                }
                else
                {
                    // 提交失败(设备已拔出/带宽不足)，终止整条流
                    ++stream->stats.errors;
                    stream->streaming = false;
                    //logError("resubmit bulk transfer failed, stream stopped");
                }
            }

            if (stream->streamInFlight > 0)
            {
                --stream->streamInFlight;
            }
            if (stream->streamInFlight == 0)
            {
                impl->idleCv.notify_all();
            }
        }
    }

    void LIBUSB_CALL libusbDriv::libusbDrivImpl::onWriteComplete(libusb_transfer* transfer)
    {
        auto* request = static_cast<WriteRequest*>(transfer->user_data);
        if (request == nullptr || request->owner == nullptr)
        {
            return;
        }

        libusbDrivImpl* impl = request->owner;
        const int status = transferStatusToMv(transfer->status);
        const int actualLength = transfer->actual_length;

        // 先从在飞集合摘掉，回调里即使调用 close() 也不会等待自己
        {
            std::lock_guard<std::mutex> lock(impl->mutex);
            impl->pendingWrites.erase(request);
            if (impl->pendingWrites.empty())
            {
                impl->idleCv.notify_all();
            }
        }

        if (request->callback)
        {
            try
            {
                request->callback(status, request->buffer.data(),
                                static_cast<size_t>(actualLength));
            }
            catch (...)
            {
                //logError("user write callback threw an exception");
            }
        }

        libusb_free_transfer(transfer);
        delete request;
    }

/////////////////////////////////// libusbDriv ///////////////////////////////////

    libusbDriv::libusbDriv()
        : d(new libusbDrivImpl)
    {
        const int ret = libusb_init(&d->ctx);
        if (ret != LIBUSB_SUCCESS)
        {
            d->ctx = nullptr;
            //logError("libusb_init failed");
        }
    }

    libusbDriv::libusbDriv(libusbDriv&& other)
    {
        this->d = other.d;
        other.d = nullptr;
    }

    libusbDriv::~libusbDriv()
    {
        close();

        if(d != nullptr)
        {
            d->stopEventThread();
            if (d->ctx != nullptr)
            {
                libusb_exit(d->ctx);
                d->ctx = nullptr;
            }

            delete  d;
            d = nullptr;
        }
    }

    bool libusbDriv::isValid() const
    {
        return d != nullptr && d->ctx != nullptr;
    }

    bool libusbDriv::isOpen() const
    {
        if (!d)
        {
            return false;
        }

        return d->handle != nullptr;
    }

    bool libusbDriv::isStreaming(const EndpointInfo& endpoint) const
    {
        if (!d)
        {
            return false;
        }

        std::lock_guard<std::mutex> lock(d->mutex);
        auto stream = d->getEndpointStream(endpoint.endPoint);
        if(stream != nullptr)
        {
            return stream->streaming;
        }
        return false;
    }

    std::vector<_MV_USB3_DEVICE_INFO_> libusbDriv::searchDevice()
    {
        std::vector<_MV_USB3_DEVICE_INFO_> result;
        if (!d || d->ctx == nullptr)
        {
            return result;
        }

        libusb_device** devices = nullptr;
        const ssize_t count = libusb_get_device_list(d->ctx, &devices);
        if (count < 0)
        {
            return result;
        }

        result.reserve(static_cast<size_t>(count));

        for (ssize_t i = 0; i < count; ++i)
        {
            libusb_device* device = devices[i];

            libusb_device_descriptor desc{};
            if (libusb_get_device_descriptor(device, &desc) != LIBUSB_SUCCESS)
            {
                continue;
            }

            // 先在不打开设备的前提下过滤：只保留带批量 IN 端点的设备，
            // 避免去 open 键盘/鼠标/打印机时遇到的占用和权限问题
            DeviceConfiguration endpoints;
            if (!scanDeviceEndpoints(d->ctx, device, endpoints))
            {
                continue;
            }

            libusb_device_handle* handle = nullptr;
            if (libusb_open(device, &handle) != LIBUSB_SUCCESS || handle == nullptr)
            {
                continue;
            }

            _MV_USB3_DEVICE_INFO_ info{};
            info.idVendor        = desc.idVendor;
            info.idProduct       = desc.idProduct;
            info.CrtlInEndPoint  = endpoints.crtINEndPoint.endPoint;
            info.CrtlOutEndPoint = endpoints.crtOUTEndPoint.endPoint;
            info.StreamEndPoint  = endpoints.streamEndPoint.endPoint;
            info.EventEndPoint   = endpoints.eventEndPoint.endPoint;
            info.nbcdUSB         = desc.bcdUSB;
            info.nDeviceAddress  = static_cast<unsigned int>(libusb_get_device_address(device));
            info.nDeviceNumber   = static_cast<unsigned int>(result.size());

            readStringDescriptor(handle, desc.iManufacturer,
                                info.chManufacturerName, sizeof(info.chManufacturerName));
            readStringDescriptor(handle, desc.iProduct,
                                info.chModelName, sizeof(info.chModelName));
            readStringDescriptor(handle, desc.iSerialNumber,
                                info.chSerialNumber, sizeof(info.chSerialNumber));
            formatDeviceVersion(desc.bcdDevice, info.chDeviceVersion, sizeof(info.chDeviceVersion));

            libusb_close(handle);
            result.push_back(info);
        }

        libusb_free_device_list(devices, 1);

        return result;
    }

    int libusbDriv::open(const _MV_USB3_DEVICE_INFO_& info, const StreamURBConfig& config)
    {
        if (d->ctx == nullptr || d->handle != nullptr)
        {// 上下文未初始化或者当前设备已经打开
            return static_cast<int>(MV_E_CALLORDER);        
        }

        if (info.idVendor == 0 || info.idProduct == 0)
        {
            return static_cast<int>(MV_E_PARAMETER);
        }

        const std::string wantSerial = toString(info.chSerialNumber, sizeof(info.chSerialNumber));

        libusb_device** devices = nullptr;
        const ssize_t count = libusb_get_device_list(d->ctx, &devices);
        if (count < 0)
        {
            return toMvError(static_cast<int>(count));
        }

        libusb_device_handle* handle = nullptr;
        DeviceConfiguration endpoints;

        // 根据VID、PID、设备地址在当前设备列表中找到对应设备
        for (ssize_t i = 0; i < count && handle == nullptr; ++i)
        {
            libusb_device* device = devices[i];

            libusb_device_descriptor desc{};
            if (libusb_get_device_descriptor(device, &desc) != LIBUSB_SUCCESS
                    || desc.idVendor != info.idVendor || desc.idProduct != info.idProduct)
            {
                continue;
            }
            // 有设备地址就按地址匹配(列表顺序可能变)，否则按序列号
            if (info.nDeviceAddress != 0 &&
                libusb_get_device_address(device) != static_cast<int>(info.nDeviceAddress))
            {
                continue;
            }

            DeviceConfiguration candidate;
            if (!scanDeviceEndpoints(d->ctx, device, candidate))
            {//不符合任何一个全局协议列表中的任何一个
                continue;
            }

            libusb_device_handle* opened = nullptr;
            if (libusb_open(device, &opened) != LIBUSB_SUCCESS || opened == nullptr)
            {
                continue;   // 打开失败
            }

            if (!wantSerial.empty())
            {
                char serial[sizeof(info.chSerialNumber)] = { 0 };
                readStringDescriptor(opened, desc.iSerialNumber,
                                    reinterpret_cast<unsigned char*>(serial), sizeof(serial));
                if (wantSerial != serial)
                {
                    libusb_close(opened);
                    continue;
                }
            }

            handle = opened;
            endpoints = candidate;
        }

        libusb_free_device_list(devices, 1);

        if (handle == nullptr)
        {
            return static_cast<int>(MV_E_USB_DEVICE);
        }

        // 配置/接口：Windows 上 libusb 也要求先 claim 再传输
        int configValue = 0;
        if (libusb_get_configuration(handle, &configValue) == LIBUSB_SUCCESS && configValue == 0)
        {
            const int ret = libusb_set_configuration(handle, endpoints.configuration);
            if (ret != LIBUSB_SUCCESS)
            {//激活对应配置
                libusb_close(handle);
                return toMvError(ret);
            }
        }

        if (endpoints.configuration < 0)
        {
            libusb_close(handle);
            return static_cast<int>(MV_E_USB_DEVICE);
        }

        const auto& interfaceNumbers = interfaceNumFromDeviceConfig(endpoints);

        for(auto it : interfaceNumbers)
        {
            const int ret = libusb_claim_interface(handle, it);
            if (ret != LIBUSB_SUCCESS)
            {
                libusb_close(handle);
                return toMvError(ret);
            }
        }

        d->handle = handle;
        d->deviceConfig.VID = info.idVendor;
        d->deviceConfig.PID = info.idProduct;
        d->deviceConfig.deviceAddress = info.nDeviceAddress;

        d->deviceConfig.deviceConfigList.push_back(endpoints);
        d->deviceConfig.curConfigNum = endpoints.configuration;
        d->deviceConfig.urbConfig = config;

        d->startEventThread();
        return static_cast<int>(MV_OK);
    }

    void libusbDriv::close()
    {
        // 回调里调用 close() 只能被忽略，否则会等自己
        if(d == nullptr
            || d->isEventThread())
        {
            return;
        }

        // 1. 停止流并回收流 URB
        for(auto& it : d->endPointStream)
            d->shutdownStream(it.first);

        // 2. 取消在飞写请求并等回调回收
        bool writesDrained = true;
        {
            std::unique_lock<std::mutex> lock(d->mutex);
            if (d->handle != nullptr)
            {
                d->closing = true;
                for (libusbDrivImpl::WriteRequest* request : d->pendingWrites)
                {
                    libusb_cancel_transfer(request->transfer);
                }
                writesDrained = d->idleCv.wait_for(
                    lock,
                    std::chrono::milliseconds(d->deviceConfig.urbConfig.kDrainTimeoutMs),
                    [this]() { return d->pendingWrites.empty(); });
            }
        }
        if (!writesDrained)
        {
            //logError("close timeout: write callbacks are still running");
        }

        // 3. 事件线程此时已无传输可派发，安全退出
        d->stopEventThread();

        // 4. 释放接口、关闭句柄
        {
            std::lock_guard<std::mutex> lock(d->mutex);
            if (d->handle != nullptr)
            {
                const auto& interfaceNumbers = interfaceNumFromDeviceConfig(d->deviceConfig.curDeviceConfig());
                for(auto it : interfaceNumbers)
                {
                    libusb_release_interface(d->handle, it);
                }

                libusb_close(d->handle);
                d->handle = nullptr;
                //d->deviceConfig = {};
            }
            d->closing = false;
        }
    }

    int libusbDriv::reset()
    {
        if (d == nullptr || d->ctx == nullptr)
        {
            return static_cast<int>(MV_E_HANDLE);
        }
        if (d->isEventThread())
        {
            return static_cast<int>(MV_E_CALLORDER);
        }

        // 复位会让所有在飞传输失效，必须先停流
        int stopResult = 0;
        for(auto& it : d->endPointStream)
            stopResult |= d->shutdownStream(it.first);

        if (stopResult != static_cast<int>(MV_OK))
        {
            return stopResult;
        }

        std::lock_guard<std::mutex> lock(d->mutex);
        if (d->handle == nullptr)
        {
            return static_cast<int>(MV_E_HANDLE);
        }

        int ret = libusb_reset_device(d->handle);
        if (ret != LIBUSB_SUCCESS)
        {
            return toMvError(ret);
        }

        // 复位后接口声明会失效，按 USB 规范需要重新 claim
        const auto& interfaceNumbers = interfaceNumFromDeviceConfig(d->deviceConfig.curDeviceConfig());
        for(auto it : interfaceNumbers)
        {
            libusb_release_interface(d->handle, it);
            ret = libusb_claim_interface(d->handle, it);
            if (ret != LIBUSB_SUCCESS)
            {
                return toMvError(ret);
            }
        }

        return static_cast<int>(MV_OK);
    }

    int libusbDriv::clearHalt(const EndpointInfo& endpoint)
    {
        if (d == nullptr || d->ctx == nullptr)
        {
            return static_cast<int>(MV_E_HANDLE);
        }
        
        uint8_t point = endpoint.endPoint;
        if (point == 0)
        {
            return static_cast<int>(MV_E_PARAMETER);
        }
        if (d->isEventThread())
        {
            return static_cast<int>(MV_E_CALLORDER);
        }

        std::lock_guard<std::mutex> lock(d->mutex);
        if (d->handle == nullptr)
        {
            return static_cast<int>(MV_E_HANDLE);
        }

        const int ret = libusb_clear_halt(d->handle, point);
        return (ret == LIBUSB_SUCCESS) ? static_cast<int>(MV_OK) : toMvError(ret);
    }

    int libusbDriv::read(const EndpointInfo& endpoint, std::vector<uint8_t>& out, size_t length,
                        uint32_t timeoutMs, uint8_t entityId, uint8_t controlSelector)
    {
        out.clear();
        uint8_t point = endpoint.endPoint;

        if (d == nullptr)
        {
            return static_cast<int>(MV_E_HANDLE);
        }
        if (point != 0 && (point & LIBUSB_ENDPOINT_DIR_MASK) != LIBUSB_ENDPOINT_IN)
        {
            return static_cast<int>(MV_E_PARAMETER);
        }
        if (length == 0)
        {
            return static_cast<int>(MV_E_PARAMETER);
        }
        if (d->isEventThread())
        {
            // 同步接口内部要跑一次事件循环，在事件线程上调用会死锁
            return static_cast<int>(MV_E_CALLORDER);
        }

        libusb_device_handle* handle = nullptr;
        {
            std::lock_guard<std::mutex> lock(d->mutex);
            handle = d->handle;
        }
        if (handle == nullptr)
        {
            return static_cast<int>(MV_E_HANDLE);
        }

        out.resize(length);
        int transferred = 0;

        uint8_t endpointType = point & LIBUSB_TRANSFER_TYPE_MASK;
        int ret = 0;
        if(endpointType == LIBUSB_TRANSFER_TYPE_BULK)
        {// 批量端点
            ret = libusb_bulk_transfer(handle, point, out.data(),
                                    static_cast<int>(length), &transferred,
                                    static_cast<unsigned int>(timeoutMs));
        }
        else if(endpointType == LIBUSB_TRANSFER_TYPE_INTERRUPT)
        {// 中断端点
            ret = libusb_interrupt_transfer (handle, point, out.data(),
                                    static_cast<int>(length), &transferred,
                                    static_cast<unsigned int>(timeoutMs));
        }
        else if(endpointType == LIBUSB_TRANSFER_TYPE_CONTROL)
        {// 控制端点(设备级0端点)
            transferred = libusb_control_transfer(handle, LIBUSB_ENDPOINT_IN | LIBUSB_REQUEST_TYPE_CLASS | LIBUSB_RECIPIENT_INTERFACE,
                                0x01,
                                controlSelector << 8,
                                (entityId << 8) | endpoint.interfaceNumber,
                                const_cast<unsigned char*>(out.data()),
                                static_cast<int>(length),
                                static_cast<unsigned int>(timeoutMs));
            ret = transferred < 0 ? transferred : LIBUSB_SUCCESS;
        }
        else
        {// 其他类型的端点 错误参数
            return MV_E_PARAMETER;
        }

        
        if (ret != LIBUSB_SUCCESS)
        {
            out.clear();
            return toMvError(ret);
        }

        out.resize(static_cast<size_t>(transferred));
        return static_cast<int>(MV_OK);
    }

    int libusbDriv::write(const EndpointInfo& endpoint, const std::vector<uint8_t>& data,
                        uint32_t timeoutMs, TransferCallback callback, 
                        uint8_t entityId, uint8_t controlSelector)
    {
        if (d == nullptr || d->ctx == nullptr)
        {
            return static_cast<int>(MV_E_HANDLE);
        }

        uint8_t point = endpoint.endPoint;

        if (point != 0 && (point & LIBUSB_ENDPOINT_DIR_MASK) != LIBUSB_ENDPOINT_OUT)
        {
            return static_cast<int>(MV_E_PARAMETER);
        }
        if (data.empty() 
            || data.size() > d->deviceConfig.urbConfig.kMaxTransferSize
            || data.size() > static_cast<size_t>(0x7FFFFFFF))
        {
            return static_cast<int>(MV_E_PARAMETER);
        }

        auto* request = new (std::nothrow) libusbDrivImpl::WriteRequest;
        if (request == nullptr)
        {
            return static_cast<int>(MV_E_RESOURCE);
        }

        uint8_t endpointType = point & LIBUSB_TRANSFER_TYPE_MASK;

        request->owner = d;
        request->callback = std::move(callback);
        request->buffer = data;                 // 拷贝，调用方不必保活
        request->transfer = endpointType == LIBUSB_TRANSFER_TYPE_ISOCHRONOUS ?
                libusb_alloc_transfer(data.size() + endpoint.wBytesPerInterval - 1 / endpoint.wBytesPerInterval) :
                libusb_alloc_transfer(0);

        if (request->transfer == nullptr)
        {
            delete request;
            return static_cast<int>(MV_E_RESOURCE);
        }

        libusb_device_handle* handle = nullptr;
        {
            std::lock_guard<std::mutex> lock(d->mutex);
            handle = d->handle;
            if (handle == nullptr)
            {
                libusb_free_transfer(request->transfer);
                delete request;
                return static_cast<int>(MV_E_HANDLE);
            }
            if (d->closing)
            {
                libusb_free_transfer(request->transfer);
                delete request;
                return static_cast<int>(MV_E_CALLORDER);
            }
            d->pendingWrites.insert(request);
        }

        
        if(endpointType == LIBUSB_TRANSFER_TYPE_BULK)
        {// 批量端点
            libusb_fill_bulk_transfer(request->transfer,
                                handle,
                                point,
                                request->buffer.data(),
                                static_cast<int>(request->buffer.size()),
                                &libusbDrivImpl::onWriteComplete,
                                request,
                                static_cast<unsigned int>(timeoutMs));
        }
        else if(endpointType == LIBUSB_TRANSFER_TYPE_INTERRUPT)
        {// 中断端点
            libusb_fill_interrupt_transfer(request->transfer,
                                handle,
                                point,
                                request->buffer.data(),
                                static_cast<int>(request->buffer.size()),
                                &libusbDrivImpl::onWriteComplete,
                                request,
                                static_cast<unsigned int>(timeoutMs));
        }
        else if(endpointType == LIBUSB_TRANSFER_TYPE_CONTROL)
        {// 控制端点
            request->buffer.resize(data.size() + 8, 0x00);
            libusb_fill_control_setup(request->buffer.data(), 
                                LIBUSB_ENDPOINT_OUT, 
                                LIBUSB_REQUEST_TYPE_CLASS, 
                                controlSelector << 8,
                                (entityId << 8) | endpoint.interfaceNumber,
                                data.size());

            libusb_fill_control_transfer(request->transfer,
                                handle,
                                request->buffer.data(),
                                &libusbDrivImpl::onWriteComplete,
                                request,
                                static_cast<unsigned int>(timeoutMs));
        }
        else if(endpointType == LIBUSB_TRANSFER_TYPE_ISOCHRONOUS)
        {// 同步端点
            libusb_fill_iso_transfer(request->transfer,
                            handle,
                            point,
                            request->buffer.data(),
                            static_cast<int>(request->buffer.size()),
                            data.size() + endpoint.wBytesPerInterval - 1 / endpoint.wBytesPerInterval,
                            &libusbDrivImpl::onWriteComplete,
                            request,
                            static_cast<unsigned int>(timeoutMs));
        }
        else 
        {
            delete request;
            return static_cast<int>(MV_E_PARAMETER);
        }

        if (data.size() % endpoint.maxPacketSize == 0)
        {
            // 数据长度正好是 wMaxPacketSize 整数倍时，设备侧收不到"传输结束"，
            // 必须补一个零长度包(命令/寄存器通道常见)
            request->transfer->flags |= LIBUSB_TRANSFER_ADD_ZERO_PACKET;
        }

        const int ret = libusb_submit_transfer(request->transfer);
        if (ret != LIBUSB_SUCCESS)
        {
            std::lock_guard<std::mutex> lock(d->mutex);
            d->pendingWrites.erase(request);
            libusb_free_transfer(request->transfer);
            delete request;
            return toMvError(ret);
        }

        return static_cast<int>(MV_OK);
    }

    int libusbDriv::writeSync(const EndpointInfo& endpoint, const std::vector<uint8_t>& data, int& writeLen,
                            uint32_t timeoutMs, uint8_t entityId, uint8_t controlSelector)
    {
        if (d == nullptr || d->ctx || !endpoint.isValid)
        {
            return static_cast<int>(MV_E_HANDLE);
        }

        if (d->isEventThread())
        {
            return static_cast<int>(MV_E_CALLORDER);
        }

        uint8_t point = endpoint.endPoint;

        if ((point != 0 && point & LIBUSB_ENDPOINT_DIR_MASK) != LIBUSB_ENDPOINT_OUT)
        {
            return static_cast<int>(MV_E_PARAMETER);
        }
        if (data.empty())
        {
            return static_cast<int>(MV_E_PARAMETER);
        }
        
        libusb_device_handle* handle = nullptr;
        {
            std::lock_guard<std::mutex> lock(d->mutex);
            handle = d->handle;
        }
        if (handle == nullptr)
        {
            return static_cast<int>(MV_E_HANDLE);
        }

        writeLen  = 0;
        // libusb 的 OUT 参数没有 const，这里不会修改数据
        uint8_t endpointType = point & LIBUSB_TRANSFER_TYPE_MASK;
        int ret = 0;

        if(endpointType == LIBUSB_TRANSFER_TYPE_BULK)
        {// 批量端点
            ret = libusb_bulk_transfer(handle, point,
                                const_cast<unsigned char*>(data.data()),
                                static_cast<int>(data.size()), &writeLen,
                                static_cast<unsigned int>(timeoutMs));
        }
        else if(endpointType == LIBUSB_TRANSFER_TYPE_INTERRUPT)
        {// 中断端点
            ret = libusb_interrupt_transfer(handle, point,
                                const_cast<unsigned char*>(data.data()),
                                static_cast<int>(data.size()), &writeLen,
                                static_cast<unsigned int>(timeoutMs));
        }
        else if(endpointType == LIBUSB_TRANSFER_TYPE_CONTROL)
        {// 控制类型端点(设备级0端点)
            writeLen = libusb_control_transfer(handle, LIBUSB_ENDPOINT_OUT | LIBUSB_REQUEST_TYPE_CLASS | LIBUSB_RECIPIENT_INTERFACE,
                                0x01,
                                controlSelector << 8,
                                (entityId << 8) | endpoint.interfaceNumber,
                                const_cast<unsigned char*>(data.data()),
                                static_cast<int>(data.size()),
                                static_cast<unsigned int>(timeoutMs));
            ret = writeLen >= 0 ? MV_OK : MV_E_USB_WRITE;
        }
        else
        {// 其他类型的端点 错误参数
            return MV_E_PARAMETER;
        }
        
        if (ret != LIBUSB_SUCCESS)
        {
            return toMvError(ret);
        }
        if (writeLen != static_cast<int>(data.size()))
        {
            return static_cast<int>(MV_E_USB_WRITE);
        }

        return static_cast<int>(MV_OK);
    }

    int libusbDriv::startStream(const EndpointInfo& endpoint, TransferCallback callback)
    {
        if (d == nullptr || d->ctx == nullptr)
        {
            return static_cast<int>(MV_E_HANDLE);
        }

        uint8_t point = endpoint.endPoint;
        if (!callback
            || point == 0 
            || (point & LIBUSB_ENDPOINT_DIR_MASK) != LIBUSB_ENDPOINT_IN
            || d->deviceConfig.urbConfig.transferSize < d->deviceConfig.urbConfig.kMinTransferSize 
            || d->deviceConfig.urbConfig.transferSize > d->deviceConfig.urbConfig.kMaxTransferSize
            || d->deviceConfig.urbConfig.transferCount == 0
            || d->deviceConfig.urbConfig.transferCount > d->deviceConfig.urbConfig.kMaxTransferCount
            )
        {
            return static_cast<int>(MV_E_PARAMETER);
        }

        if (d->isEventThread())
        {
            return static_cast<int>(MV_E_CALLORDER);
        }

        // 回收上一次残留(例如上一次是错误终止)，保证可以从错误里直接重启
        auto stream = d->getEndpointStream(endpoint.endPoint);
        if(stream != nullptr)
        {
            const int drainResult = d->shutdownStream(endpoint.endPoint);
            if (drainResult != static_cast<int>(MV_OK))
            {
                return drainResult;
            }
        }

        std::unique_lock<std::mutex> lock(d->mutex);
        if (d->handle == nullptr)
        {
            return static_cast<int>(MV_E_HANDLE);
        }
        if (d->closing)
        {
            return static_cast<int>(MV_E_CALLORDER);
        }

        const int buildResult = d->buildStreamLocked(endpoint.endPoint, std::move(callback));
        if (buildResult != static_cast<int>(MV_OK))
        {
            return buildResult;
        }

        // 先整体置为 streaming，再逐个提交：回调里据此判断是否重新提交
        stream = d->getEndpointStream(endpoint.endPoint);
        stream->streaming = true;
        stream->streamInFlight = 0;

        int submitError = LIBUSB_SUCCESS;
        for (size_t i = 0; i < stream->slots.size(); ++i)
        {
            libusbDrivImpl::StreamSlot& slot = stream->slots[i];
            const int ret = libusb_submit_transfer(slot.transfer);
            if (ret != LIBUSB_SUCCESS)
            {
                submitError = ret;
                break;
            }
            slot.inFlight = true;
            ++stream->streamInFlight;
        }

        if (submitError != LIBUSB_SUCCESS)
        {
            lock.unlock();
            d->shutdownStream(endpoint.endPoint);     // 取消已提交的并回收
            return toMvError(submitError);
        }

        return static_cast<int>(MV_OK);
    }

    int libusbDriv::stopStream(const EndpointInfo& endpoint)
    {
        if (!d)
        {
            return static_cast<int>(MV_E_HANDLE);
        }
        return d->shutdownStream(endpoint.endPoint);
    }

    std::list<DeviceConfiguration> libusbDriv::getDeviceConfigs() const
    {
        return d->deviceConfig.deviceConfigList;
    }

    int libusbDriv::curActivateConfigNum() const
    {
        return d->deviceConfig.curConfigNum;
    }

    int libusbDriv::activateConfig(int configNum)
    {
        if(d == nullptr || d->handle == nullptr)
        {
            return MV_E_CALLORDER;
        }

        for(const auto& it : d->deviceConfig.deviceConfigList)
        {
            if(it.configuration == configNum)
            {
                // 激活当前设备的对应配置编号
                const int ret = libusb_set_configuration(d->handle, configNum);
                if (ret != LIBUSB_SUCCESS)
                {//激活对应配置
                    return MV_E_PRECONDITION;
                }

                return MV_OK;
            }
        }

        return MV_E_PARAMETER;
    }

    const DeviceConfiguration libusbDriv::curActivateConfig() const
    {
        if(d == nullptr || d->handle == nullptr)
        {
            {};
        }

        for(const auto& it : d->deviceConfig.deviceConfigList)
        {
            if(it.configuration == d->deviceConfig.curConfigNum)
            {
                return it;
            }
        }
        
        return {};
    }

    void libusbDriv::setSupportAgreement(const std::vector<EndPointAgreement>& agreements)
    {//直接修改静态变量
        g_agreements = agreements;
    }

    std::vector<EndPointAgreement> searchDeviceAgreement()
    {
        return g_agreements;
    }

    #ifdef _DEBUG
    Protocol::StreamStats libusbDriv::streamStats() const
    {
        Protocol::StreamStats snapshot;
        if (!d)
        {
            return snapshot;
        }

        std::lock_guard<std::mutex> lock(d->mutex);
        /*snapshot = d->stats;
        snapshot.inFlight = static_cast<uint32_t>(d->streamInFlight);*/
        return snapshot;
    }
    #endif
}