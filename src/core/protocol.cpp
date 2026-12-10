#include "gzapp/protocol.h"

#include <cstring>

namespace gzapp {
namespace protocol {
namespace {

void writeU16(std::uint8_t* out, std::uint16_t value) {
    out[0] = static_cast<std::uint8_t>(value & 0xFF);
    out[1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
}

void writeU32(std::uint8_t* out, std::uint32_t value) {
    out[0] = static_cast<std::uint8_t>(value & 0xFF);
    out[1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
    out[2] = static_cast<std::uint8_t>((value >> 16) & 0xFF);
    out[3] = static_cast<std::uint8_t>((value >> 24) & 0xFF);
}

}  // namespace

const char* statusName(Status status) {
    switch (status) {
        case Status::Success: return "Success";
        case Status::GeneralError: return "GeneralError";
        case Status::Unsupported: return "Unsupported";
        case Status::ParameterError: return "ParameterError";
        case Status::ExecutionFailed: return "ExecutionFailed";
    }
    return "Unknown";
}

const char* commandName(Command command) {
    switch (command) {
        case Command::SetValue: return "SetValue";
        case Command::GetValue: return "GetValue";
        case Command::Behavior: return "Behavior";
        case Command::ReadRegister: return "ReadRegister";
        case Command::WriteRegister: return "WriteRegister";
    }
    return "Unknown";
}

std::uint16_t readU16(const std::uint8_t* data) {
    return static_cast<std::uint16_t>(data[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(data[1]) << 8);
}

std::uint32_t readU32(const std::uint8_t* data) {
    return static_cast<std::uint32_t>(data[0]) |
           (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) |
           (static_cast<std::uint32_t>(data[3]) << 24);
}

void appendU16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
}

void appendU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFF));
}

std::uint16_t crc16(const std::uint8_t* data, std::size_t size) {
    std::uint16_t crc = 0xFFFF;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= static_cast<std::uint16_t>(static_cast<std::uint16_t>(data[i]) << 8);
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 0x8000) != 0) {
                crc = static_cast<std::uint16_t>((crc << 1) ^ 0x1021);
            } else {
                crc = static_cast<std::uint16_t>(crc << 1);
            }
        }
    }
    return crc;
}

std::vector<std::uint8_t> encode(const Frame& frame, bool includeCrc) {
    std::size_t payload = 0;
    for (const auto& tlv : frame.tlvs) {
        if (tlv.value.size() > 0xFFFF) {
            return {};
        }
        payload += 6 + tlv.value.size();
        if (payload > kMaxPayloadSize) {
            return {};
        }
    }

    std::vector<std::uint8_t> out(kHeaderSize, 0);
    writeU16(out.data() + 0, kSyncCode);
    out[2] = kVersion;
    out[3] = static_cast<std::uint8_t>(frame.type);
    writeU32(out.data() + 4, frame.command);
    writeU32(out.data() + 8, static_cast<std::uint32_t>(payload));
    writeU16(out.data() + 12, frame.seq);
    out[14] = frame.status;
    out[15] = frame.flags;

    out.reserve(kHeaderSize + payload + kCrcSize);
    for (const auto& tlv : frame.tlvs) {
        appendU32(out, tlv.tag);
        appendU16(out, static_cast<std::uint16_t>(tlv.value.size()));
        out.insert(out.end(), tlv.value.begin(), tlv.value.end());
    }

    const std::uint16_t crc = includeCrc ? crc16(out.data(), out.size()) : 0;
    appendU16(out, crc);
    return out;
}

bool decode(const std::uint8_t* data, std::size_t size, Frame& out, std::string& err) {
    if (data == nullptr) {
        err = "null frame";
        return false;
    }
    if (size < kMinFrameSize) {
        err = "frame too short: " + std::to_string(size) + " bytes";
        return false;
    }
    if (readU16(data) != kSyncCode) {
        err = "bad sync code";
        return false;
    }
    if (data[2] != kVersion) {
        err = "unsupported protocol version: " + std::to_string(data[2]);
        return false;
    }

    const std::uint8_t type = data[3];
    if (type != static_cast<std::uint8_t>(MsgType::Request) &&
        type != static_cast<std::uint8_t>(MsgType::Response)) {
        err = "bad message type: " + std::to_string(type);
        return false;
    }

    const std::uint32_t payload = readU32(data + 8);
    if (payload > kMaxPayloadSize) {
        err = "payload too large: " + std::to_string(payload);
        return false;
    }
    if (size != kHeaderSize + payload + kCrcSize) {
        err = "frame size mismatch: header says " + std::to_string(payload) +
              " payload bytes, buffer has " + std::to_string(size);
        return false;
    }

    const std::uint16_t storedCrc = readU16(data + size - kCrcSize);
    if (storedCrc != 0) {
        const std::uint16_t actual = crc16(data, size - kCrcSize);
        if (storedCrc != actual) {
            err = "crc mismatch";
            return false;
        }
    }

    Frame parsed;
    parsed.type = static_cast<MsgType>(type);
    parsed.command = readU32(data + 4);
    parsed.seq = readU16(data + 12);
    parsed.status = data[14];
    parsed.flags = data[15];

    std::size_t pos = kHeaderSize;
    const std::size_t end = kHeaderSize + payload;
    while (pos < end) {
        if (end - pos < 6) {
            err = "truncated TLV header";
            return false;
        }
        const std::uint32_t tag = readU32(data + pos);
        const std::uint16_t length = readU16(data + pos + 4);
        pos += 6;
        if (length > end - pos) {
            err = "TLV value overflows payload";
            return false;
        }
        if (parsed.tlvs.size() >= kMaxTlvCount) {
            err = "too many TLVs";
            return false;
        }
        Tlv tlv;
        tlv.tag = tag;
        tlv.value.assign(data + pos, data + pos + length);
        pos += length;
        parsed.tlvs.push_back(std::move(tlv));
    }

    out = std::move(parsed);
    return true;
}

bool decode(const std::vector<std::uint8_t>& data, Frame& out, std::string& err) {
    return decode(data.data(), data.size(), out, err);
}

bool valueToU32(const std::vector<std::uint8_t>& value, std::uint32_t& out) {
    if (value.empty() || value.size() > 4) {
        return false;
    }
    std::uint32_t result = 0;
    for (std::size_t i = 0; i < value.size(); ++i) {
        result |= static_cast<std::uint32_t>(value[i]) << (8 * i);
    }
    out = result;
    return true;
}

std::vector<std::uint8_t> u32Value(std::uint32_t value) {
    std::vector<std::uint8_t> out;
    out.reserve(4);
    appendU32(out, value);
    return out;
}

}  // namespace protocol
}  // namespace gzapp
