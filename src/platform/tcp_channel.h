#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "frame_channel.h"
#include "gzapp/frame_decoder.h"

namespace gzapp {

// TCP server carrying protocol frames.  Accepts a single control client at a
// time; a new client can connect after the previous one disconnects.
class TcpFrameChannel : public FrameChannel {
public:
    TcpFrameChannel(std::string bindAddress, std::uint16_t port);

    ~TcpFrameChannel() override;

    TcpFrameChannel(const TcpFrameChannel&) = delete;
    TcpFrameChannel& operator=(const TcpFrameChannel&) = delete;

    bool start(std::string& err) override;
    void stop() override;
    void setHandler(FrameHandler handler) override;
    int runOnce(int timeoutMs) override;

    bool hasClient() const { return clientFd_ >= 0; }

private:
    bool acceptClient();
    void readClient();
    void processFrames();
    bool sendAll(const std::vector<std::uint8_t>& data);
    void closeClient(const std::string& reason);

    std::string bindAddress_;
    std::uint16_t port_;
    int listenFd_ = -1;
    int clientFd_ = -1;
    std::string peer_;
    FrameDecoder decoder_;
    FrameHandler handler_;
};

}  // namespace gzapp
