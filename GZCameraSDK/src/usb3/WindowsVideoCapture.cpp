#ifdef _WIN32
#include "include/internal/usb3/WindowsVideoCapture.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <wrl/client.h>

#include <algorithm>
#include <future>
#include <cstring>
#include <memory>
#include <vector>
#include <string>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "mf.lib")
#pragma comment(lib, "ole32.lib")

using Microsoft::WRL::ComPtr;


namespace USBDevice
{
    std::wstring Utf8ToWide(const std::string& str)
    {
        if (str.empty())
            return {};

        int len = MultiByteToWideChar(
            CP_UTF8, 0, str.c_str(), -1, nullptr, 0);

        if (len <= 0)
            return {};

        std::wstring result(len, L'\0');

        MultiByteToWideChar(
            CP_UTF8, 0, str.c_str(), -1,
            result.data(), len);

        result.resize(len - 1);

        return result;
    }

    std::string WideToUtf8(const std::wstring& str)
    {
        if (str.empty())
            return {};

        int len = WideCharToMultiByte(
            CP_UTF8, 0, str.c_str(), -1,
            nullptr, 0, nullptr, nullptr);

        if (len <= 0)
            return {};

        std::string result(len, '\0');

        WideCharToMultiByte(
            CP_UTF8, 0, str.c_str(), -1,
            result.data(), len, nullptr, nullptr);

        result.resize(len - 1);

        return result;
    }

    WindowsVideoCapture::WindowsVideoCapture()
        : IVideoCapture()
    {
    }

    WindowsVideoCapture::~WindowsVideoCapture()
    {
        close();
    }

    std::vector<CameraInfo> WindowsVideoCapture::enumerate() 
    {
        std::vector<CameraInfo> result;

        HRESULT hr = CoInitializeEx(
            nullptr, COINIT_MULTITHREADED);

        bool needUninitialize = SUCCEEDED(hr);

        if (FAILED(hr) && hr != RPC_E_CHANGED_MODE)
            return result;

        hr = MFStartup(MF_VERSION);

        if (FAILED(hr))
        {
            if (needUninitialize)
                CoUninitialize();

            return result;
        }

        ComPtr<IMFAttributes> attributes;

        hr = MFCreateAttributes(
            &attributes, 1);

        if (SUCCEEDED(hr))
        {
            hr = attributes->SetGUID(
                MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
        }

        IMFActivate** devices = nullptr;
        UINT32 count = 0;

        if (SUCCEEDED(hr))
        {
            hr = MFEnumDeviceSources(
                attributes.Get(),
                &devices,
                &count);
        }

        if (SUCCEEDED(hr))
        {
            for (UINT32 i = 0; i < count; ++i)
            {
                CameraInfo info;

                WCHAR* name = nullptr;
                WCHAR* symbolicLink = nullptr;

                UINT32 nameLength = 0;
                UINT32 linkLength = 0;

                if (SUCCEEDED(devices[i]->GetAllocatedString(
                    MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME,
                    &name,
                    &nameLength)))
                {
                    info.name = WideToUtf8(name);
                    CoTaskMemFree(name);
                }

                if (SUCCEEDED(devices[i]->GetAllocatedString(
                    MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,
                    &symbolicLink,
                    &linkLength)))
                {
                    info.id = WideToUtf8(symbolicLink);
                    CoTaskMemFree(symbolicLink);
                }

                if (!info.id.empty())
                    result.push_back(std::move(info));
            }
        }

        if (devices)
        {
            for (UINT32 i = 0; i < count; ++i)
                devices[i]->Release();

            CoTaskMemFree(devices);
        }

        MFShutdown();

        if (needUninitialize)
            CoUninitialize();

        return result;
    }

    bool WindowsVideoCapture::open(uint16_t VID, uint16_t PID, const std::string& serialNumber) 
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (opened_ || VID == 0x00 || PID == 0x00 /*|| serialNumber == 0x00*/)
            return false;

        auto devices = enumerate();

        auto it = std::find_if(
            devices.begin(),
            devices.end(),
            [&](const CameraInfo& info)
            {
                return info.vendorId == VID && info.productId == PID;       // TODO 存在匹配错设备的可能性
            });

        if (it == devices.end())
            return false;

        deviceId_ = it->id;
        opened_ = true;

        return true;
    }

    bool WindowsVideoCapture::setFormat(const VideoFormat& format) 
    {
        return false;
    }

    bool WindowsVideoCapture::start(FrameCallback callback) 
    {
        std::string deviceId;
        VideoFormat format;

        {
            std::lock_guard<std::mutex> lock(mutex_);

            if (!opened_ || running_ || !callback)
                return false;

            deviceId = deviceId_;
            format = format_;

            running_ = true;
        }

        std::promise<long> promise;
        auto future = promise.get_future();

        worker_ = std::thread(
            &WindowsVideoCapture::captureThread,
            this,
            deviceId,
            format,
            std::move(callback),
            std::move(promise));

        HRESULT hr = static_cast<HRESULT>(
            future.get());

        if (FAILED(hr))
        {
            running_ = false;

            if (worker_.joinable())
                worker_.join();

            return false;
        }

        return true;
    }

    void WindowsVideoCapture::stop() 
    {
         running_ = false;

        if (worker_.joinable())
        {
            // 不允许从采集回调线程直接调用 stop()
            if (worker_.get_id() ==
                std::this_thread::get_id())
            {
                return;
            }

            worker_.join();
        }
    }

    void WindowsVideoCapture::close() 
    {
        stop();

        std::lock_guard<std::mutex> lock(mutex_);

        opened_ = false;
        deviceId_.clear();

        format_ = {};
    }

    void WindowsVideoCapture::captureThread(std::string deviceId, VideoFormat format, FrameCallback callback, std::promise<long> ready)
    {
         HRESULT hr = CoInitializeEx(
        nullptr, COINIT_MULTITHREADED);

        bool comInitialized = SUCCEEDED(hr);

        if (FAILED(hr))
        {
            ready.set_value(hr);
            return;
        }

        hr = MFStartup(MF_VERSION);

        if (FAILED(hr))
        {
            ready.set_value(hr);
            CoUninitialize();
            return;
        }

        ComPtr<IMFAttributes> attributes;
        ComPtr<IMFActivate> activate;
        ComPtr<IMFMediaSource> source;
        ComPtr<IMFSourceReader> reader;

        bool readySent = false;

        auto fail = [&](HRESULT error)
        {
            if (!readySent)
            {
                ready.set_value(error);
                readySent = true;
            }
        };

        //创建清理函数
        auto cleanup = [&](){
            if (!readySent)
                fail(hr);

            reader.Reset();

            if (source)
                source->Shutdown();

            source.Reset();
            activate.Reset();
            attributes.Reset();

            MFShutdown();

            if (comInitialized)
                CoUninitialize();
        };

        // 1. 创建设备属性
        hr = MFCreateAttributes(
            &attributes, 2);

        if (FAILED(hr))
        {
            cleanup();
            return;
        }

        hr = attributes->SetGUID(
            MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
            MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);

        if (FAILED(hr))
        {
            cleanup();
            return;
        }

        // 2. 设置设备 Symbolic Link
        {
            std::wstring link = Utf8ToWide(deviceId);

            hr = attributes->SetString(
                MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,
                link.c_str());
        }

        if (FAILED(hr))
        {
            cleanup();
            return;
        }

        // 3. 创建设备激活对象
        hr = MFCreateDeviceSourceActivate(
            attributes.Get(),
            &activate);

        if (FAILED(hr))
        {
            cleanup();
            return;
        }

        // 4. 激活摄像头
        hr = activate->ActivateObject(
            IID_PPV_ARGS(&source));

        if (FAILED(hr))
        {
            cleanup();
            return;
        }

        // 5. 创建 Source Reader
        hr = MFCreateSourceReaderFromMediaSource(
            source.Get(),
            nullptr,
            &reader);

        if (FAILED(hr))
        {
            cleanup();
            return;
        }

        // 6. 创建输出媒体类型
        {
            ComPtr<IMFMediaType> mediaType;

            hr = MFCreateMediaType(&mediaType);

            if (FAILED(hr))
            {
                cleanup();
                return;
            }

            hr = mediaType->SetGUID(
                MF_MT_MAJOR_TYPE,
                MFMediaType_Video);

            if (FAILED(hr))
            {
                cleanup();
                return;
            }

            // 设备返回的是灰度图数据
            GUID subtype = MFVideoFormat_L8;

            hr = mediaType->SetGUID(
                MF_MT_SUBTYPE,
                subtype);

            if (FAILED(hr))
            {
                cleanup();
                return;
            }

            hr = MFSetAttributeSize(
                mediaType.Get(),
                MF_MT_FRAME_SIZE,
                format.width,
                format.height);

            if (FAILED(hr))
            {
                cleanup();
                return;
            }

            hr = MFSetAttributeRatio(
                mediaType.Get(),
                MF_MT_FRAME_RATE,
                format.fps,
                1);

            if (FAILED(hr))
            {
                cleanup();
                return;
            }

            hr = mediaType->SetUINT32(
                MF_MT_INTERLACE_MODE,
                MFVideoInterlace_Progressive);

            if (FAILED(hr))
            {
                cleanup();
                return;
            }

            // 7. 应用视频格式
            hr = reader->SetCurrentMediaType(
                MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                nullptr,
                mediaType.Get());

            if (FAILED(hr))
            {
                cleanup();
                return;
            }
        }

        // 通知 start()：设备已经准备好
        ready.set_value(S_OK);
        readySent = true;

        // 8. 开始读取视频帧
        {
            uint64_t frameId = 0;

            while (running_)
            {
                DWORD streamIndex = 0;
                DWORD streamFlags = 0;

                LONGLONG timestamp = 0;

                ComPtr<IMFSample> sample;

                hr = reader->ReadSample(
                    MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                    0,
                    &streamIndex,
                    &streamFlags,
                    &timestamp,
                    &sample);

                if (FAILED(hr))
                    break;

                if (!running_)
                    break;

                if (streamFlags & MF_SOURCE_READERF_ENDOFSTREAM)
                    break;

                if (!sample)
                    continue;

                // 9. 转换为连续内存
                ComPtr<IMFMediaBuffer> buffer;

                hr = sample->ConvertToContiguousBuffer(
                    &buffer);

                if (FAILED(hr))
                    continue;

                BYTE* data = nullptr;

                DWORD maxLength = 0;
                DWORD currentLength = 0;

                hr = buffer->Lock(
                    &data,
                    &maxLength,
                    &currentLength);

                if (FAILED(hr))
                    continue;

                // 10. 构造 SDK Frame
                Frame frame;

                frame.data = data;
                frame.size = currentLength;

                frame.width = format.width;
                frame.height = format.height;

                frame.frameId = frameId++;
                frame.timestamp =
                    static_cast<uint64_t>(timestamp);

                // 11. 回调上层
                try
                {
                    callback(frame);
                }
                catch (...)
                {// 防止用户回调异常破坏采集线程
                }

                buffer->Unlock();
            }
        }
    }
}

#endif