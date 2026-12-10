#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "gzapp/protocol.h"

namespace gzapp {

// Reassembles protocol frames from a byte stream.  Tolerates garbage between
// frames (for example after a line glitch) and partial frames.
class FrameDecoder {
public:
    explicit FrameDecoder(std::size_t maxPayload = protocol::kMaxPayloadSize);

    void setMaxPayload(std::size_t maxPayload);
    std::size_t maxPayload() const { return maxPayload_; }

    // Append received bytes.  Returns the number of bytes accepted.
    std::size_t feed(const std::uint8_t* data, std::size_t size);
    std::size_t feed(const std::vector<std::uint8_t>& data);

    // Extract one complete frame (header + payload + CRC).  Returns false when
    // more bytes are needed.
    bool next(std::vector<std::uint8_t>& frame);

    void reset();

    std::size_t buffered() const { return buffer_.size() - begin_; }
    std::uint64_t droppedBytes() const { return dropped_; }

private:
    bool syncAt(std::size_t pos) const;
    std::size_t findSync(std::size_t start, std::size_t avail) const;
    void compact();

    std::vector<std::uint8_t> buffer_;
    std::size_t begin_ = 0;
    std::size_t maxPayload_ = protocol::kMaxPayloadSize;
    std::uint64_t dropped_ = 0;
};

}  // namespace gzapp
