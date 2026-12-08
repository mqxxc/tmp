#pragma once
#include "include/CameraParams.h"

#include <string>
#include <vector>
#include <functional>

namespace USBDevice
{
    struct CameraInfo
    {
        std::string id;
        std::string name;
        uint16_t vendorId;                  // VID
        uint16_t productId;                 // PID
    };

    struct VideoFormat
    {
        uint32_t width;
        uint32_t height;
        uint32_t fps;
        uint32_t pixelFormat;
    };

    using FrameCallback = std::function<void(const MV_FRAME_OUT&)>;

    class IVideoCapture
    {
    public:
        virtual ~IVideoCapture() = default;

        virtual std::vector<CameraInfo> enumerate() = 0;

        virtual bool open(uint16_t VID, uint16_t PID, const std::string& serialNumber) = 0;

        virtual bool isOpen() const = 0;

        virtual bool setFormat(const VideoFormat& format) = 0;

        virtual bool start(FrameCallback callback) = 0;

        virtual void stop() = 0;

        virtual void close() = 0;
    };
}