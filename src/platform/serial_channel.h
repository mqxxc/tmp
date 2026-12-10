#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "frame_channel.h"
#include "gzapp/frame_decoder.h"

namespace gzapp {

// Raw 8N1 serial link carrying protocol frames (for example /dev/ttyS3).
class SerialFrameChannel : public FrameChannel {
public:
    SerialFrameChannel(std::string device, int baud);

    ~SerialFrameChannel() override;

    SerialFrameChannel(const SerialFrameChannel&) = delete;
    SerialFrameChannel& operator=(const SerialFrameChannel&) = delete;

    bool start(std::string& err) override;
    void stop() override;
    void setHandler(FrameHandler handler) override;
    int runOnce(int timeoutMs) override;

private:
    bool processFrames();
    bool writeAll(const std::vector<std::uint8_t>& data);

    std::string device_;
    int baud_;
    int fd_ = -1;
    FrameDecoder decoder_;
    FrameHandler handler_;
};

}  // namespace gzapp
