#include "gzapp/frame_decoder.h"

#include <algorithm>
#include <string>

namespace gzapp {

FrameDecoder::FrameDecoder(std::size_t maxPayload) : maxPayload_(maxPayload) {}

void FrameDecoder::setMaxPayload(std::size_t maxPayload) {
    maxPayload_ = maxPayload;
}

std::size_t FrameDecoder::feed(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr || size == 0) {
        return 0;
    }
    buffer_.insert(buffer_.end(), data, data + size);
    return size;
}

std::size_t FrameDecoder::feed(const std::vector<std::uint8_t>& data) {
    return feed(data.data(), data.size());
}

bool FrameDecoder::syncAt(std::size_t pos) const {
    // Wire bytes of sync code 0xAA66 are 66 AA on little endian targets.
    return buffer_[pos] == 0x66 && buffer_[pos + 1] == 0xAA &&
           buffer_[pos + 2] == protocol::kVersion &&
           (buffer_[pos + 3] == static_cast<std::uint8_t>(protocol::MsgType::Request) ||
            buffer_[pos + 3] == static_cast<std::uint8_t>(protocol::MsgType::Response));
}

std::size_t FrameDecoder::findSync(std::size_t start, std::size_t avail) const {
    if (avail < 4) {
        return std::string::npos;
    }
    for (std::size_t i = start; i + 4 <= start + avail; ++i) {
        if (syncAt(i)) {
            return i;
        }
    }
    return std::string::npos;
}

void FrameDecoder::compact() {
    if (begin_ == 0) {
        return;
    }
    if (begin_ == buffer_.size()) {
        buffer_.clear();
        begin_ = 0;
        return;
    }
    if (begin_ >= 4096 || begin_ * 2 >= buffer_.size()) {
        buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(begin_));
        begin_ = 0;
    }
}

bool FrameDecoder::next(std::vector<std::uint8_t>& frame) {
    for (;;) {
        std::size_t avail = buffer_.size() - begin_;
        if (avail < 4) {
            compact();
            return false;
        }

        const std::size_t sync = findSync(begin_, avail);
        if (sync == std::string::npos) {
            // Keep the last three bytes: they may be a sync code split across
            // two reads.
            const std::size_t keep = std::min<std::size_t>(3, avail);
            dropped_ += static_cast<std::uint64_t>(avail - keep);
            begin_ = buffer_.size() - keep;
            compact();
            return false;
        }

        if (sync > begin_) {
            dropped_ += static_cast<std::uint64_t>(sync - begin_);
            begin_ = sync;
            avail = buffer_.size() - begin_;
        }

        if (avail < protocol::kHeaderSize) {
            compact();
            return false;
        }

        const std::uint32_t payload = protocol::readU32(buffer_.data() + begin_ + 8);
        if (payload > maxPayload_) {
            // Plausible sync but impossible length: skip one byte and rescan.
            ++dropped_;
            ++begin_;
            continue;
        }

        const std::size_t total = protocol::kHeaderSize + static_cast<std::size_t>(payload) +
                                  protocol::kCrcSize;
        if (avail < total) {
            compact();
            return false;
        }

        frame.assign(buffer_.begin() + static_cast<std::ptrdiff_t>(begin_),
                     buffer_.begin() + static_cast<std::ptrdiff_t>(begin_ + total));
        begin_ += total;
        compact();
        return true;
    }
}

void FrameDecoder::reset() {
    buffer_.clear();
    begin_ = 0;
    dropped_ = 0;
}

}  // namespace gzapp
