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

namespace
{
    // 单个 URB 缓冲区大小的上下限。 
    // 上限取 4MB：WinUSB 单次传输的默认上限就是 4MB，再大 libusb 会在驱动层 
    // 拆成多个分段，一次 transfer 要等所有分段都完成才回调，延迟变大、 
    // 重新提交的粒度变粗，反而不利于连续流。 
    constexpr size_t kMinTransferSize = 4u * 1024;
    constexpr size_t kMaxTransferSize = 4u * 1024 * 1024;

    // 同时在飞的 URB 数量上限(正常 4~16 就够) 
    constexpr size_t kMaxTransferCount = 16;

    // 事件线程轮询周期，决定 stopStream()/close() 的最坏响应时间 
    constexpr uint32_t kEventPollMs = 100;

    // 停止时等待在飞传输全部回收的超时 
    constexpr uint32_t kDrainTimeoutMs = 5000;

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

    // 端点信息
    struct EndpointInfo
    {
        int      interfaceNumber = -1;  // 数据接口号(claim 用)
        int      configuration   = -1;  // 配置值
        uint8_t  bulkIn          = 0;   // 批量 IN(流端点)
        uint8_t  bulkOut         = 0;   // 批量 OUT(命令端点)
        uint8_t  eventIn         = 0;   // 事件端点(预留，当前固件没有)
        uint16_t maxPacketSize   = 0;   // 流端点的 wMaxPacketSize
        uint8_t  burst           = 0;   // USB3 突发长度(来自 SS 伴随描述符)
    };

    bool isBulkEndpoint(const libusb_endpoint_descriptor& endpoint)
    {
        return (endpoint.bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) == LIBUSB_TRANSFER_TYPE_BULK;
    }

    bool isInEndpoint(const libusb_endpoint_descriptor& endpoint)
    {
        return (endpoint.bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_IN;
    }

    // 在一条接口描述符里找批量端点
    void scanEndpoints(libusb_context* ctx, const libusb_interface_descriptor& desc,
                       EndpointInfo& info)
    {
        for (int k = 0; k < desc.bNumEndpoints; ++k)
        {
            const libusb_endpoint_descriptor& endpoint = desc.endpoint[k];
            if (!isBulkEndpoint(endpoint))
            {
                continue;
            }

            if (isInEndpoint(endpoint))
            {
                if (info.bulkIn == 0)
                {
                    info.bulkIn = endpoint.bEndpointAddress;
                    info.maxPacketSize = endpoint.wMaxPacketSize;
                    info.interfaceNumber = desc.bInterfaceNumber;

                    // USB3 的突发长度在伴随描述符里(只用于诊断)
                    libusb_ss_endpoint_companion_descriptor* companion = nullptr;
                    if (libusb_get_ss_endpoint_companion_descriptor(ctx, &endpoint, &companion) ==
                            LIBUSB_SUCCESS &&
                        companion != nullptr)
                    {
                        info.burst = companion->bMaxBurst;
                        libusb_free_ss_endpoint_companion_descriptor(companion);
                    }
                }
            }
            else if (info.bulkOut == 0)
            {
                info.bulkOut = endpoint.bEndpointAddress;
                if (info.interfaceNumber < 0)
                {
                    info.interfaceNumber = desc.bInterfaceNumber;
                }
            }
        }
    }

    // 扫描整台设备：优先厂商自定义接口(0xFF)，找不到再退化到所有接口 
    bool scanDeviceEndpoints(libusb_context* ctx, libusb_device* device, EndpointInfo& info)
    {
        info = EndpointInfo{};

        libusb_config_descriptor* config = nullptr;
        if (libusb_get_active_config_descriptor(device, &config) != LIBUSB_SUCCESS ||
            config == nullptr)
        {
            return false;
        }

        for (int pass = 0; pass < 2 && info.bulkIn == 0; ++pass)
        {
            const bool vendorOnly = (pass == 0);
            for (int i = 0; i < config->bNumInterfaces && info.bulkIn == 0; ++i)
            {
                for (int j = 0; j < config->interface[i].num_altsetting && info.bulkIn == 0; ++j)
                {
                    const libusb_interface_descriptor& desc = config->interface[i].altsetting[j];
                    if (desc.bNumEndpoints == 0)
                    {
                        continue;
                    }
                    if (vendorOnly && desc.bInterfaceClass != 0xFF)
                    {
                        continue;
                    }
                    scanEndpoints(ctx, desc, info);
                }
            }
        }

        info.configuration = config->bConfigurationValue;
        libusb_free_config_descriptor(config);
        return info.bulkIn != 0;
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
    struct SlotContext
    {
        libusbDrivImpl*  owner = nullptr;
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

    libusb_context*       ctx = nullptr;
    libusb_device_handle* handle = nullptr;
    EndpointInfo          endpoints;

    std::thread             eventThread;
    std::thread::id         eventThreadId{};
    std::atomic<bool>       eventStop{ false };
    mutable std::mutex      mutex;
    std::condition_variable idleCv;

    // ---- 流式读 ---- 
    std::vector<StreamSlot>                   slots;
    std::vector<std::unique_ptr<SlotContext>> slotContexts;
    Protocol::StreamConfig                    streamConfig;
    libusbDriv::TransferCallback              streamCallback;
    bool                                      streaming = false;
    size_t                                    streamInFlight = 0;  // 提交中 + 回调执行中
    Protocol::StreamStats                     stats;

    // ---- 异步写 ---- 
    std::unordered_set<WriteRequest*> pendingWrites;
    bool                              closing = false;

    void startEventThread();
    void stopEventThread();
    void eventLoop();
    bool isEventThread() const;

    void cancelStreamLocked();
    void freeStreamLocked();
    int  buildStreamLocked(const Protocol::StreamConfig& config, TransferCallback callback);
    int  shutdownStream();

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
        timeval timeout;
        timeout.tv_sec = 0;
        timeout.tv_usec = static_cast<long>(kEventPollMs) * 1000;

        // 所有异步传输的完成回调都从这里派发。
        // 没有这条线程(上一版就没有)，libusb 的异步传输永远不会完成。
        const int ret = libusb_handle_events_timeout_completed(ctx, &timeout, nullptr);
        if (ret < 0 && ret != LIBUSB_ERROR_INTERRUPTED)
        {
            // 上下文/设备异常时退避，避免空转占满一个核
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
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

void libusbDriv::libusbDrivImpl::cancelStreamLocked()
{
    for (auto& slot : slots)
    {
        if (slot.inFlight)
        {
            // 异步取消：这里只是标记，完成回调仍在事件线程里派发
            libusb_cancel_transfer(slot.transfer);
        }
    }
}

void libusbDriv::libusbDrivImpl::freeStreamLocked()
{
    for (auto& slot : slots)
    {
        if (slot.transfer != nullptr)
        {
            libusb_free_transfer(slot.transfer);
            slot.transfer = nullptr;
        }
    }
    slots.clear();
    slotContexts.clear();       // user_data 指向它们，必须先释放 transfer
    streamCallback = nullptr;
}

int libusbDriv::libusbDrivImpl::buildStreamLocked(const Protocol::StreamConfig& config, TransferCallback callback)
{
    slots.clear();
    slotContexts.clear();
    stats = Protocol::StreamStats{};
    streamConfig = config;
    streamCallback = std::move(callback);

    try
    {
        slots.resize(config.transferCount);
        slotContexts.reserve(config.transferCount);

        for (size_t i = 0; i < config.transferCount; ++i)
        {
            StreamSlot& slot = slots[i];
            slot.transfer = libusb_alloc_transfer(0);
            if (slot.transfer == nullptr)
            {
                freeStreamLocked();
                return static_cast<int>(MV_E_RESOURCE);
            }

            slot.buffer.resize(config.transferSize);

            auto context = std::make_unique<SlotContext>();
            context->owner = this;
            context->index = i;

            libusb_fill_bulk_transfer(slot.transfer,
                                      handle,
                                      config.endpoint,
                                      slot.buffer.data(),
                                      static_cast<int>(slot.buffer.size()),
                                      &libusbDrivImpl::onStreamTransfer,
                                      context.get(),
                                      static_cast<unsigned int>(config.timeoutMs));
            slotContexts.push_back(std::move(context));
        }
    }
    catch (const std::bad_alloc&)
    {
        freeStreamLocked();
        return static_cast<int>(MV_E_RESOURCE);
    }

    return static_cast<int>(MV_OK);
}

// 停止流并回收：取消 -> 等回调全部返回 -> 释放 URB
// 只能在非事件线程调用(事件线程上等待会自锁)
int libusbDriv::libusbDrivImpl::shutdownStream()
{
    if (isEventThread())
    {
        return static_cast<int>(MV_E_CALLORDER);
    }

    std::unique_lock<std::mutex> lock(mutex);
    if (!streaming && slots.empty())
    {
        return static_cast<int>(MV_OK);
    }

    streaming = false;
    cancelStreamLocked();

    const bool drained = idleCv.wait_for(
        lock,
        std::chrono::milliseconds(kDrainTimeoutMs),
        [this]() { return streamInFlight == 0; });

    if (!drained)
    {
        // 正常不会走到这里：说明回调卡住或事件线程已不可用。
        // 此时绝不能释放 URB(回调还在引用)，只能保留并上报错误。
        //logError("stopStream timeout: transfer callbacks are still running");
        return static_cast<int>(MV_E_BUSY);
    }

    freeStreamLocked();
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

    // 1) 更新状态并决定是否交付数据。
    //    注意：这里不减少 streamInFlight —— 整个回调(含用户回调)算一次"在飞"，
    //    stopStream() 必须等它彻底返回后才能释放缓冲区。
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (index >= impl->slots.size())
        {
            return;     // 理论上不会发生
        }

        StreamSlot& slot = impl->slots[index];
        slot.inFlight = false;
        ++impl->stats.transfersDone;

        switch (status)
        {
        case LIBUSB_TRANSFER_COMPLETED:
            if (actualLength > 0)
            {
                impl->stats.bytesReceived += static_cast<uint64_t>(actualLength);
                if (static_cast<size_t>(actualLength) < slot.buffer.size())
                {
                    // 短包：设备侧没有填满缓冲区(帧边界 / FIFO 欠载)
                    ++impl->stats.shortPackets;
                }
                if (impl->streaming)
                {
                    deliverData = true;
                    dataPointer = slot.buffer.data();
                    dataLength = static_cast<size_t>(actualLength);
                }
            }
            break;

        case LIBUSB_TRANSFER_TIMED_OUT:
            // 用 timeout 做探活，超时后重新提交，属于正常现象
            ++impl->stats.timeouts;
            break;

        case LIBUSB_TRANSFER_CANCELLED:
            break;

        default:
            ++impl->stats.errors;
            if (impl->streaming)
            {
                // 拔出/STALL/溢出：停止重新提交，取消其余 URB，并向上报一次错
                impl->streaming = false;
                deliverError = true;
                errorCode = transferStatusToMv(status);
                for (auto& other : impl->slots)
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
    if (deliverData && impl->streamCallback)
    {
        try
        {
            impl->streamCallback(static_cast<int>(MV_OK), dataPointer, dataLength);
        }
        catch (...)
        {
            //logError("user stream callback threw an exception");
        }
    }
    else if (deliverError && impl->streamCallback)
    {
        try
        {
            impl->streamCallback(errorCode, nullptr, 0);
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
        if (index >= impl->slots.size() || impl->slots[index].transfer != transfer)
        {
            return;     // 已被 stopStream 回收
        }

        const bool resubmit = impl->streaming &&
                              (status == LIBUSB_TRANSFER_COMPLETED ||
                               status == LIBUSB_TRANSFER_TIMED_OUT);

        if (resubmit)
        {
            const int ret = libusb_submit_transfer(transfer);
            if (ret == LIBUSB_SUCCESS)
            {
                impl->slots[index].inFlight = true;
                ++impl->stats.resubmitted;
            }
            else
            {
                // 提交失败(设备已拔出/带宽不足)，终止整条流
                ++impl->stats.errors;
                impl->streaming = false;
                //logError("resubmit bulk transfer failed, stream stopped");
            }
        }

        if (impl->streamInFlight > 0)
        {
            --impl->streamInFlight;
        }
        if (impl->streamInFlight == 0)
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

bool libusbDriv::isStreaming() const
{
    if (!d)
    {
        return false;
    }

    std::lock_guard<std::mutex> lock(d->mutex);
    return d->streaming;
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
        EndpointInfo endpoints;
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
        info.CrtlInEndPoint  = 0;       // 当前固件没有控制 IN 端点
        info.CrtlOutEndPoint = endpoints.bulkOut;
        info.StreamEndPoint  = endpoints.bulkIn;
        info.EventEndPoint   = endpoints.eventIn;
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

int libusbDriv::open(const _MV_USB3_DEVICE_INFO_& info)
{
    if (d->ctx == nullptr)
    {
        return static_cast<int>(MV_E_HANDLE);
    }

    if (d->handle != nullptr)
    {
        return static_cast<int>(MV_E_CALLORDER);   // 已打开，先 close()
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
    EndpointInfo endpoints;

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

        EndpointInfo candidate;
        if (!scanDeviceEndpoints(d->ctx, device, candidate))
        {
            continue;   // 不是带批量 IN 端点的设备
        }

        libusb_device_handle* opened = nullptr;
        if (libusb_open(device, &opened) != LIBUSB_SUCCESS || opened == nullptr)
        {
            continue;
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
        const int ret = libusb_set_configuration(handle, 1);
        if (ret != LIBUSB_SUCCESS)
        {
            libusb_close(handle);
            return toMvError(ret);
        }
    }

    if (endpoints.interfaceNumber < 0)
    {
        libusb_close(handle);
        return static_cast<int>(MV_E_USB_DEVICE);
    }

    {
        const int ret = libusb_claim_interface(handle, endpoints.interfaceNumber);
        if (ret != LIBUSB_SUCCESS)
        {
            libusb_close(handle);
            return toMvError(ret);
        }
    }

    d->handle = handle;
    d->endpoints = endpoints;

    d->startEventThread();
    return static_cast<int>(MV_OK);
}

void libusbDriv::close()
{
    if(d == nullptr)
    {
        return;
    }

    // 回调里调用 close() 只能被忽略，否则会等自己
    if (d->isEventThread())
    {
        //logError("close() called from the transfer callback is ignored");
        return;
    }

    // 1. 停止流并回收流 URB
    d->shutdownStream();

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
                std::chrono::milliseconds(kDrainTimeoutMs),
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
            if (d->endpoints.interfaceNumber >= 0)
            {
                libusb_release_interface(d->handle, d->endpoints.interfaceNumber);
            }
            libusb_close(d->handle);
            d->handle = nullptr;
            d->endpoints = EndpointInfo{};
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
    const int stopResult = d->shutdownStream();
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
    if (d->endpoints.interfaceNumber >= 0)
    {
        libusb_release_interface(d->handle, d->endpoints.interfaceNumber);
        ret = libusb_claim_interface(d->handle, d->endpoints.interfaceNumber);
        if (ret != LIBUSB_SUCCESS)
        {
            return toMvError(ret);
        }
    }

    return static_cast<int>(MV_OK);
}

int libusbDriv::clearHalt(uint8_t endpoint)
{
    if (d == nullptr || d->ctx == nullptr)
    {
        return static_cast<int>(MV_E_HANDLE);
    }
    if (endpoint == 0)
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

    const int ret = libusb_clear_halt(d->handle, endpoint);
    return (ret == LIBUSB_SUCCESS) ? static_cast<int>(MV_OK) : toMvError(ret);
}

int libusbDriv::read(uint8_t endpoint, std::vector<uint8_t>& out, size_t length,
                     uint32_t timeoutMs)
{
    out.clear();

    if (d == nullptr)
    {
        return static_cast<int>(MV_E_HANDLE);
    }
    if (endpoint == 0 || (endpoint & LIBUSB_ENDPOINT_DIR_MASK) != LIBUSB_ENDPOINT_IN)
    {
        return static_cast<int>(MV_E_PARAMETER);
    }
    if (length == 0 || length > kMaxTransferSize)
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
    const int ret = libusb_bulk_transfer(handle, endpoint, out.data(),
                                         static_cast<int>(length), &transferred,
                                         static_cast<unsigned int>(timeoutMs));
    if (ret != LIBUSB_SUCCESS)
    {
        out.clear();
        return toMvError(ret);
    }

    out.resize(static_cast<size_t>(transferred));
    return static_cast<int>(MV_OK);
}

int libusbDriv::write(const std::vector<uint8_t>& data, uint8_t endpoint,
                      uint32_t timeoutMs, TransferCallback callback)
{
    if (d == nullptr || d->ctx == nullptr)
    {
        return static_cast<int>(MV_E_HANDLE);
    }
    if (endpoint == 0 || (endpoint & LIBUSB_ENDPOINT_DIR_MASK) != LIBUSB_ENDPOINT_OUT)
    {
        return static_cast<int>(MV_E_PARAMETER);
    }
    if (data.empty() || data.size() > kMaxTransferSize)
    {
        return static_cast<int>(MV_E_PARAMETER);
    }
    if (data.size() > static_cast<size_t>(0x7FFFFFFF))
    {
        return static_cast<int>(MV_E_PARAMETER);
    }

    auto* request = new (std::nothrow) libusbDrivImpl::WriteRequest;
    if (request == nullptr)
    {
        return static_cast<int>(MV_E_RESOURCE);
    }

    request->owner = d;
    request->callback = std::move(callback);
    request->buffer = data;                 // 拷贝，调用方不必保活
    request->transfer = libusb_alloc_transfer(0);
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

    libusb_fill_bulk_transfer(request->transfer,
                              handle,
                              endpoint,
                              request->buffer.data(),
                              static_cast<int>(request->buffer.size()),
                              &libusbDrivImpl::onWriteComplete,
                              request,
                              static_cast<unsigned int>(timeoutMs));

    if (data.size() == d->endpoints.maxPacketSize)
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

int libusbDriv::writeSync(const std::vector<uint8_t>& data, uint8_t endpoint,
                          uint32_t timeoutMs)
{
    if (d == nullptr || d->ctx)
    {
        return static_cast<int>(MV_E_HANDLE);
    }
    if (endpoint == 0 || (endpoint & LIBUSB_ENDPOINT_DIR_MASK) != LIBUSB_ENDPOINT_OUT)
    {
        return static_cast<int>(MV_E_PARAMETER);
    }
    if (data.empty() || data.size() > kMaxTransferSize)
    {
        return static_cast<int>(MV_E_PARAMETER);
    }
    if (d->isEventThread())
    {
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

    int transferred = 0;
    // libusb 的 OUT 参数没有 const，这里不会修改数据
    const int ret = libusb_bulk_transfer(handle, endpoint,
                                         const_cast<unsigned char*>(data.data()),
                                         static_cast<int>(data.size()), &transferred,
                                         static_cast<unsigned int>(timeoutMs));
    if (ret != LIBUSB_SUCCESS)
    {
        return toMvError(ret);
    }
    if (transferred != static_cast<int>(data.size()))
    {
        return static_cast<int>(MV_E_USB_WRITE);
    }

    return static_cast<int>(MV_OK);
}

int libusbDriv::startStream(const Protocol::StreamConfig& config, TransferCallback callback)
{
    if (d == nullptr || d->ctx == nullptr)
    {
        return static_cast<int>(MV_E_HANDLE);
    }
    if (!callback)
    {
        return static_cast<int>(MV_E_PARAMETER);
    }
    if (config.endpoint == 0 ||
        (config.endpoint & LIBUSB_ENDPOINT_DIR_MASK) != LIBUSB_ENDPOINT_IN)
    {
        return static_cast<int>(MV_E_PARAMETER);
    }
    if (config.transferSize < kMinTransferSize || config.transferSize > kMaxTransferSize)
    {
        return static_cast<int>(MV_E_PARAMETER);
    }
    if (config.transferCount == 0 || config.transferCount > kMaxTransferCount)
    {
        return static_cast<int>(MV_E_PARAMETER);
    }
    if (d->isEventThread())
    {
        return static_cast<int>(MV_E_CALLORDER);
    }

    // 回收上一次残留(例如上一次是错误终止)，保证可以从错误里直接重启
    const int drainResult = d->shutdownStream();
    if (drainResult != static_cast<int>(MV_OK))
    {
        return drainResult;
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

    const int buildResult = d->buildStreamLocked(config, std::move(callback));
    if (buildResult != static_cast<int>(MV_OK))
    {
        return buildResult;
    }

    // 先整体置为 streaming，再逐个提交：回调里据此判断是否重新提交
    d->streaming = true;
    d->streamInFlight = 0;

    int submitError = LIBUSB_SUCCESS;
    for (size_t i = 0; i < d->slots.size(); ++i)
    {
        libusbDrivImpl::StreamSlot& slot = d->slots[i];
        const int ret = libusb_submit_transfer(slot.transfer);
        if (ret != LIBUSB_SUCCESS)
        {
            submitError = ret;
            break;
        }
        slot.inFlight = true;
        ++d->streamInFlight;
    }

    if (submitError != LIBUSB_SUCCESS)
    {
        lock.unlock();
        d->shutdownStream();     // 取消已提交的并回收
        return toMvError(submitError);
    }

    return static_cast<int>(MV_OK);
}

int libusbDriv::stopStream()
{
    if (!d)
    {
        return static_cast<int>(MV_E_HANDLE);
    }
    return d->shutdownStream();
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
    snapshot = d->stats;
    snapshot.inFlight = static_cast<uint32_t>(d->streamInFlight);
    return snapshot;
}
#endif