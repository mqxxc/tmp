#include "test_framework.h"

#include <cstdint>
#include <string>
#include <vector>

#include "gzapp/frame_decoder.h"
#include "gzapp/protocol.h"

namespace {

void putU16(std::vector<std::uint8_t>& data, std::size_t offset, std::uint16_t value) {
    data[offset] = static_cast<std::uint8_t>(value & 0xFF);
    data[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
}

void putU32(std::vector<std::uint8_t>& data, std::size_t offset, std::uint32_t value) {
    data[offset] = static_cast<std::uint8_t>(value & 0xFF);
    data[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
    data[offset + 2] = static_cast<std::uint8_t>((value >> 16) & 0xFF);
    data[offset + 3] = static_cast<std::uint8_t>((value >> 24) & 0xFF);
}

std::vector<std::uint8_t> makeFrame(std::uint16_t seq, std::uint32_t command,
                                    const std::vector<gzapp::protocol::Tlv>& tlvs) {
    gzapp::protocol::Frame frame;
    frame.type = gzapp::protocol::MsgType::Request;
    frame.command = command;
    frame.seq = seq;
    frame.tlvs = tlvs;
    return gzapp::protocol::encode(frame, true);
}

}  // namespace

TEST_CASE(protocol_crc_known_vector) {
    const std::uint8_t text[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK_EQ(gzapp::protocol::crc16(text, sizeof(text)), 0x29B1);
}

TEST_CASE(protocol_encode_layout) {
    gzapp::protocol::Frame frame;
    frame.type = gzapp::protocol::MsgType::Request;
    frame.command = static_cast<std::uint32_t>(gzapp::protocol::Command::SetValue);
    frame.seq = 0x1234;
    frame.flags = 0x5A;
    frame.tlvs.push_back(gzapp::protocol::Tlv{0x0002, {0xE8, 0x03, 0x00, 0x00}});
    frame.tlvs.push_back(gzapp::protocol::Tlv{0x0009, {}});

    const auto data = gzapp::protocol::encode(frame, true);
    CHECK_EQ(data.size(), 128 + 16 + 2);
    CHECK_EQ(data[0], 0x66);
    CHECK_EQ(data[1], 0xAA);
    CHECK_EQ(data[2], 0x01);
    CHECK_EQ(data[3], 0x01);
    CHECK_EQ(gzapp::protocol::readU32(data.data() + 4), 1);
    CHECK_EQ(gzapp::protocol::readU32(data.data() + 8), 16);
    CHECK_EQ(gzapp::protocol::readU16(data.data() + 12), 0x1234);
    CHECK_EQ(data[14], 0);
    CHECK_EQ(data[15], 0x5A);
    CHECK_EQ(gzapp::protocol::crc16(data.data(), data.size() - 2),
             gzapp::protocol::readU16(data.data() + data.size() - 2));
}

TEST_CASE(protocol_decode_roundtrip) {
    const auto data = makeFrame(7, 2, {{0x0002, {0x10, 0x27, 0x00, 0x00}},
                                       {0x0003, {0x01}}});
    gzapp::protocol::Frame frame;
    std::string err;
    CHECK(gzapp::protocol::decode(data, frame, err));
    CHECK(err.empty());
    CHECK(frame.type == gzapp::protocol::MsgType::Request);
    CHECK_EQ(frame.command, 2);
    CHECK_EQ(frame.seq, 7);
    CHECK_EQ(frame.tlvs.size(), 2);
    CHECK_EQ(frame.tlvs[0].tag, 2);
    CHECK_EQ(frame.tlvs[0].value.size(), 4);
    CHECK_EQ(frame.tlvs[1].tag, 3);
    CHECK_EQ(frame.tlvs[1].value.size(), 1);
    CHECK_EQ(frame.tlvs[1].value[0], 1);
}

TEST_CASE(protocol_decode_accepts_zero_crc) {
    auto data = makeFrame(1, 2, {{1, {0x00}}});
    data[data.size() - 2] = 0;
    data[data.size() - 1] = 0;

    gzapp::protocol::Frame frame;
    std::string err;
    CHECK(gzapp::protocol::decode(data, frame, err));
}

TEST_CASE(protocol_decode_rejects_bad_crc) {
    auto data = makeFrame(1, 2, {{1, {0x00}}});
    data[data.size() - 1] ^= 0xA5;

    gzapp::protocol::Frame frame;
    std::string err;
    CHECK(!gzapp::protocol::decode(data, frame, err));
    CHECK(err.find("crc") != std::string::npos);
}

TEST_CASE(protocol_decode_rejects_malformed) {
    const auto data = makeFrame(1, 2, {{1, {0x00}}});
    gzapp::protocol::Frame frame;
    std::string err;

    CHECK(!gzapp::protocol::decode(data.data(), data.size() - 1, frame, err));

    auto badSync = data;
    badSync[0] = 0x00;
    CHECK(!gzapp::protocol::decode(badSync, frame, err));

    auto badVersion = data;
    badVersion[2] = 0x02;
    CHECK(!gzapp::protocol::decode(badVersion, frame, err));

    auto trailing = data;
    trailing.push_back(0x00);
    CHECK(!gzapp::protocol::decode(trailing, frame, err));
}

TEST_CASE(protocol_decode_rejects_tlv_overflow) {
    std::vector<std::uint8_t> raw(128 + 8 + 2, 0);
    raw[0] = 0x66;
    raw[1] = 0xAA;
    raw[2] = 0x01;
    raw[3] = 0x01;
    putU32(raw, 8, 8);
    putU32(raw, 128, 0x0002);
    putU16(raw, 132, 100);

    gzapp::protocol::Frame frame;
    std::string err;
    CHECK(!gzapp::protocol::decode(raw, frame, err));
    CHECK(err.find("overflow") != std::string::npos);
}

TEST_CASE(protocol_encode_rejects_oversize_tlv) {
    gzapp::protocol::Frame frame;
    frame.tlvs.push_back(gzapp::protocol::Tlv{1, std::vector<std::uint8_t>(65536, 0)});
    CHECK(gzapp::protocol::encode(frame, true).empty());
}

TEST_CASE(protocol_value_helpers) {
    std::uint32_t value = 0;
    CHECK(gzapp::protocol::valueToU32({0x2A}, value));
    CHECK_EQ(value, 0x2A);
    CHECK(gzapp::protocol::valueToU32({0x00, 0x01}, value));
    CHECK_EQ(value, 0x0100);
    CHECK(gzapp::protocol::valueToU32({0x78, 0x56, 0x34, 0x12}, value));
    CHECK_EQ(value, 0x12345678u);
    CHECK(!gzapp::protocol::valueToU32({}, value));
    CHECK(!gzapp::protocol::valueToU32({1, 2, 3, 4, 5}, value));

    const auto encoded = gzapp::protocol::u32Value(0x11223344);
    CHECK_EQ(encoded.size(), 4);
    CHECK_EQ(encoded[0], 0x44);
    CHECK_EQ(encoded[3], 0x11);
}

TEST_CASE(frame_decoder_byte_by_byte) {
    const auto first = makeFrame(1, 2, {{1, {0x11, 0x22}}});
    const auto second = makeFrame(2, 3, {{2, {0x33}}});

    gzapp::FrameDecoder decoder;
    std::vector<std::vector<std::uint8_t>> frames;
    std::vector<std::uint8_t> frame;

    for (std::uint8_t byte : first) {
        decoder.feed(&byte, 1);
        while (decoder.next(frame)) {
            frames.push_back(frame);
        }
    }
    for (std::uint8_t byte : second) {
        decoder.feed(&byte, 1);
        while (decoder.next(frame)) {
            frames.push_back(frame);
        }
    }

    CHECK_EQ(frames.size(), 2);
    CHECK(frames[0] == first);
    CHECK(frames[1] == second);
}

TEST_CASE(frame_decoder_skips_garbage) {
    const auto frameData = makeFrame(9, 2, {{1, {0x00}}});
    std::vector<std::uint8_t> stream = {0x00, 0x11, 0x22, 0x33};
    stream.insert(stream.end(), frameData.begin(), frameData.end());

    gzapp::FrameDecoder decoder;
    CHECK_EQ(decoder.feed(stream), stream.size());

    std::vector<std::uint8_t> frame;
    CHECK(decoder.next(frame));
    CHECK(frame == frameData);
    CHECK(decoder.droppedBytes() >= 4);
}

TEST_CASE(frame_decoder_resyncs_after_bad_length) {
    std::vector<std::uint8_t> bad(128, 0);
    bad[0] = 0x66;
    bad[1] = 0xAA;
    bad[2] = 0x01;
    bad[3] = 0x01;
    putU32(bad, 8, 0x00FFFFFF);

    const auto good = makeFrame(5, 2, {{1, {0x7F}}});
    bad.insert(bad.end(), good.begin(), good.end());

    gzapp::FrameDecoder decoder;
    decoder.feed(bad);

    std::vector<std::uint8_t> frame;
    CHECK(decoder.next(frame));
    CHECK(frame == good);
    CHECK(decoder.droppedBytes() > 0);
}

TEST_CASE(frame_decoder_keeps_partial_sync) {
    const auto frameData = makeFrame(3, 2, {{1, {0x55}}});
    gzapp::FrameDecoder decoder;
    decoder.feed(frameData.data(), 3);

    std::vector<std::uint8_t> frame;
    CHECK(!decoder.next(frame));
    CHECK_EQ(decoder.buffered(), 3);

    decoder.feed(frameData.data() + 3, frameData.size() - 3);
    CHECK(decoder.next(frame));
    CHECK(frame == frameData);
}
