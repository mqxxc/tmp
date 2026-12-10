#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace gzapp {

// Byte stream link carrying complete protocol frames.  The handler returns
// true and fills `response` when a reply must be sent.
class FrameChannel {
public:
    using FrameHandler =
        std::function<bool(const std::vector<std::uint8_t>& request,
                           std::vector<std::uint8_t>& response)>;

    virtual ~FrameChannel() = default;

    virtual bool start(std::string& err) = 0;
    virtual void stop() = 0;
    virtual void setHandler(FrameHandler handler) = 0;

    // 0: ok (including timeout), -1: unrecoverable link error.
    virtual int runOnce(int timeoutMs) = 0;
};

}  // namespace gzapp
