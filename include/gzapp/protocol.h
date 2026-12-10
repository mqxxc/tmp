#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gzapp {
namespace protocol {

// Wire protocol shared with the host SDK (DeviceProtocolPack.h):
//
//   offset  size  field
//   0       2     sync code 0xAA66 (little endian: 66 AA)
//   2       1     version 0x01
//   3       1     message type: 1 request, 2 response
//   4       4     command code
//   8       4     payload length (TLV bytes only)
//   12      2     sequence number
//   14      1     status code (responses)
//   15      1     flags
//   16      112   reserved, zero
//   128     N     TLV payload: tag(u32 LE) + length(u16 LE) + value
//   128+N   2     CRC16/CCITT-FALSE over header+payload; 0 means "not set"
constexpr uint16_t kSyncCode = 0xAA66;
constexpr uint8_t kVersion = 0x01;
constexpr std::size_t kHeaderSize = 128;
constexpr std::size_t kCrcSize = 2;
constexpr std::size_t kMinFrameSize = kHeaderSize + kCrcSize;
constexpr std::uint32_t kMaxPayloadSize = 64 * 1024;
constexpr std::size_t kMaxTlvCount = 4096;

enum class MsgType : std::uint8_t {
    Request = 0x01,
    Response = 0x02,
};

enum class Command : std::uint32_t {
    SetValue = 0x0001,
    GetValue = 0x0002,
    Behavior = 0x0003,
    // Optional debug commands, disabled unless allow_raw_registers = true.
    ReadRegister = 0x0004,
    WriteRegister = 0x0005,
};

enum class Status : std::uint8_t {
    Success = 0x00,
    GeneralError = 0x01,
    Unsupported = 0x02,
    ParameterError = 0x03,
    ExecutionFailed = 0x04,
};

const char* statusName(Status status);
const char* commandName(Command command);

struct Tlv {
    std::uint32_t tag = 0;
    std::vector<std::uint8_t> value;
};

struct Frame {
    MsgType type = MsgType::Request;
    std::uint32_t command = 0;
    std::uint16_t seq = 0;
    std::uint8_t status = 0;
    std::uint8_t flags = 0;
    std::vector<Tlv> tlvs;
};

std::uint16_t crc16(const std::uint8_t* data, std::size_t size);

// Serialize a frame.  Returns an empty vector when a TLV value exceeds
// 65535 bytes or the total payload exceeds kMaxPayloadSize.
std::vector<std::uint8_t> encode(const Frame& frame, bool includeCrc = true);

// Parse exactly one complete frame (size must be 130 + payload_len).
// A CRC field of 0 is accepted for compatibility with the existing host SDK;
// a non-zero CRC must match.
bool decode(const std::uint8_t* data, std::size_t size, Frame& out, std::string& err);
bool decode(const std::vector<std::uint8_t>& data, Frame& out, std::string& err);

// Little-endian integer helpers used on the TLV value level.
std::uint16_t readU16(const std::uint8_t* data);
std::uint32_t readU32(const std::uint8_t* data);
void appendU16(std::vector<std::uint8_t>& out, std::uint16_t value);
void appendU32(std::vector<std::uint8_t>& out, std::uint32_t value);

// Accept 1..4 byte little-endian values.
bool valueToU32(const std::vector<std::uint8_t>& value, std::uint32_t& out);
std::vector<std::uint8_t> u32Value(std::uint32_t value);

}  // namespace protocol
}  // namespace gzapp
