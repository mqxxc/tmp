#pragma once

#ifdef _WIN32
#include "IVideoCapture.h"

#include <atomic>
#include <mutex>
#include <thread>
#include <future>

namespace USBDevice
{
    class WindowsVideoCapture : public IVideoCapture
    {
    public:
        WindowsVideoCapture();
        ~WindowsVideoCapture();

        WindowsVideoCapture(const WindowsVideoCapture&) = delete;
        WindowsVideoCapture(WindowsVideoCapture&&) = delete;

        std::vector<CameraInfo> enumerate() override;
        bool open(uint16_t VID, uint16_t PID, const std::string& serialNumber) override;
        inline bool isOpen() const override { return opened_; }
        bool setFormat(const VideoFormat& format) override;
        bool start(FrameCallback callback) override;
        void stop() override;
        void close() override;

    private:
        void captureThread(
            std::string deviceId,
            VideoFormat format,
            FrameCallback callback,
            std::promise<long> ready);
    private:
        std::mutex mutex_;

        std::thread worker_;

        std::atomic<bool> running_{ false };

        bool opened_ = false;

        std::string deviceId_;

        VideoFormat format_;
    };
}
#endif