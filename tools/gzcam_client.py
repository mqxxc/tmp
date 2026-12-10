#!/usr/bin/env python3
"""Host-side test client for gzcam-app.

The wire format matches the existing 0xAA66 / TLV protocol:

    header 128 bytes | TLV payload | CRC16 little endian

Examples:
    python3 tools/gzcam_client.py --host 192.168.1.10 get 0x0002
    python3 tools/gzcam_client.py --host 192.168.1.10 set 0x0002 1000
    python3 tools/gzcam_client.py --host 192.168.1.10 behavior 0x0001 1
    python3 tools/gzcam_client.py --host 192.168.1.10 rawread 0x0020 4
    python3 tools/gzcam_client.py --self-test
"""

import argparse
import socket
import struct
import sys

SYNC = 0xAA66
VERSION = 0x01
HEADER_SIZE = 128
CRC_SIZE = 2

MSG_REQUEST = 0x01
MSG_RESPONSE = 0x02

CMD_SET = 0x0001
CMD_GET = 0x0002
CMD_BEHAVIOR = 0x0003
CMD_READ_REGISTER = 0x0004
CMD_WRITE_REGISTER = 0x0005

STATUS_NAMES = {
    0: "success",
    1: "general_error",
    2: "unsupported",
    3: "parameter_error",
    4: "execution_failed",
}


def crc16(data):
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def encode_frame(command, tlvs, seq=1):
    payload = bytearray()
    for tag, value in tlvs:
        if len(value) > 0xFFFF:
            raise ValueError("TLV value too large")
        payload += struct.pack("<IH", tag, len(value)) + value

    header = bytearray(HEADER_SIZE)
    struct.pack_into(
        "<HBBIIHBB",
        header,
        0,
        SYNC,
        VERSION,
        MSG_REQUEST,
        command,
        len(payload),
        seq,
        0,
        0,
    )
    frame = bytes(header) + bytes(payload)
    return frame + struct.pack("<H", crc16(frame))


def decode_frame(data):
    if len(data) < HEADER_SIZE + CRC_SIZE:
        raise ValueError("frame too short")
    sync, version, msg_type, command, payload_len, seq, status, flags = struct.unpack_from(
        "<HBBIIHBB", data, 0
    )
    if sync != SYNC:
        raise ValueError("bad sync code 0x%04x" % sync)
    if version != VERSION:
        raise ValueError("unsupported version %d" % version)
    if msg_type != MSG_RESPONSE:
        raise ValueError("not a response (type %d)" % msg_type)
    expected = HEADER_SIZE + payload_len + CRC_SIZE
    if len(data) != expected:
        raise ValueError("frame size mismatch: %d != %d" % (len(data), expected))

    stored_crc = struct.unpack_from("<H", data, len(data) - 2)[0]
    if stored_crc != 0 and stored_crc != crc16(data[:-2]):
        raise ValueError("crc mismatch")

    tlvs = []
    position = HEADER_SIZE
    end = HEADER_SIZE + payload_len
    while position < end:
        if end - position < 6:
            raise ValueError("truncated TLV header")
        tag, length = struct.unpack_from("<IH", data, position)
        position += 6
        if length > end - position:
            raise ValueError("TLV value overflows payload")
        tlvs.append((tag, data[position : position + length]))
        position += length

    return {
        "command": command,
        "seq": seq,
        "status": status,
        "flags": flags,
        "tlvs": tlvs,
    }


def recv_exact(sock, length):
    chunks = []
    while length:
        chunk = sock.recv(length)
        if not chunk:
            raise ConnectionError("connection closed by peer")
        chunks.append(chunk)
        length -= len(chunk)
    return b"".join(chunks)


def transact(sock, frame):
    sock.sendall(frame)
    header = recv_exact(sock, HEADER_SIZE)
    payload_len = struct.unpack_from("<I", header, 8)[0]
    body = recv_exact(sock, payload_len + CRC_SIZE)
    return decode_frame(header + body)


def format_tlv(tag, value):
    if len(value) == 4:
        number = struct.unpack("<I", value)[0]
        print("  tag 0x%04x = %d (0x%x)" % (tag, number, number))
    elif len(value) == 2:
        number = struct.unpack("<H", value)[0]
        print("  tag 0x%04x = %d (0x%x)" % (tag, number, number))
    elif len(value) == 1:
        print("  tag 0x%04x = %d (0x%x)" % (tag, value[0], value[0]))
    else:
        print("  tag 0x%04x = %s" % (tag, value.hex(" ")))


def run_self_test():
    assert crc16(b"123456789") == 0x29B1, "crc16 self-test failed"

    frame = encode_frame(CMD_SET, [(0x0002, struct.pack("<I", 1000))], seq=0x1234)
    assert len(frame) == HEADER_SIZE + 6 + 4 + CRC_SIZE
    assert frame[0:2] == b"\x66\xAA"
    assert frame[2] == VERSION
    assert frame[3] == MSG_REQUEST
    assert struct.unpack_from("<I", frame, 8)[0] == 10
    assert struct.unpack_from("<H", frame, 12)[0] == 0x1234

    request = frame
    # Turn the request into a response the same way the device does.
    response = bytearray(request)
    response[3] = MSG_RESPONSE
    struct.pack_into("<H", response, len(response) - 2, crc16(bytes(response[:-2])))
    decoded = decode_frame(bytes(response))
    assert decoded["status"] == 0
    assert decoded["tlvs"] == [(0x0002, struct.pack("<I", 1000))]

    corrupt = bytearray(response)
    corrupt[-1] ^= 0xA5
    try:
        decode_frame(bytes(corrupt))
    except ValueError:
        pass
    else:
        raise AssertionError("corrupt CRC was accepted")

    print("self-test OK")


def parse_int(text):
    return int(text, 0)


def main():
    parser = argparse.ArgumentParser(description="gzcam-app protocol test client")
    parser.add_argument("--host", default="192.168.1.10", help="device address")
    parser.add_argument("--port", type=int, default=8888)
    parser.add_argument("--timeout", type=float, default=3.0)
    parser.add_argument("--seq", type=parse_int, default=1)
    parser.add_argument("--self-test", action="store_true")

    subparsers = parser.add_subparsers(dest="action")

    get_parser = subparsers.add_parser("get", help="read one or more parameters")
    get_parser.add_argument("params", nargs="+", type=parse_int)

    set_parser = subparsers.add_parser("set", help="write one parameter")
    set_parser.add_argument("param", type=parse_int)
    set_parser.add_argument("value", type=parse_int)

    behavior_parser = subparsers.add_parser("behavior", help="execute a behavior")
    behavior_parser.add_argument("behavior", type=parse_int)
    behavior_parser.add_argument("value", type=parse_int, nargs="?", default=0)

    rawread_parser = subparsers.add_parser("rawread", help="read mapped registers")
    rawread_parser.add_argument("address", type=parse_int)
    rawread_parser.add_argument("length", type=parse_int, nargs="?", default=4)

    rawwrite_parser = subparsers.add_parser("rawwrite", help="write mapped registers")
    rawwrite_parser.add_argument("address", type=parse_int)
    rawwrite_parser.add_argument("data", help="hex bytes, e.g. 01 02 03 04")

    args = parser.parse_args()

    if args.self_test:
        run_self_test()
        return 0

    if args.action is None:
        parser.print_help()
        return 2

    try:
        if args.action == "get":
            frame = encode_frame(CMD_GET, [(param, b"") for param in args.params], args.seq)
        elif args.action == "set":
            frame = encode_frame(
                CMD_SET, [(args.param, struct.pack("<I", args.value))], args.seq
            )
        elif args.action == "behavior":
            frame = encode_frame(
                CMD_BEHAVIOR,
                [(args.behavior, struct.pack("<I", args.value))],
                args.seq,
            )
        elif args.action == "rawread":
            frame = encode_frame(
                CMD_READ_REGISTER,
                [(args.address, struct.pack("<I", args.length))],
                args.seq,
            )
        else:
            payload = bytes.fromhex(args.data)
            frame = encode_frame(CMD_WRITE_REGISTER, [(args.address, payload)], args.seq)
    except ValueError as exc:
        print("invalid argument: %s" % exc, file=sys.stderr)
        return 2

    try:
        with socket.create_connection((args.host, args.port), timeout=args.timeout) as sock:
            sock.settimeout(args.timeout)
            response = transact(sock, frame)
    except (OSError, ValueError, ConnectionError) as exc:
        print("request failed: %s" % exc, file=sys.stderr)
        return 1

    status_name = STATUS_NAMES.get(response["status"], "unknown")
    print("status: %d (%s), seq=%d" % (response["status"], status_name, response["seq"]))
    for tag, value in response["tlvs"]:
        format_tlv(tag, value)
    return 0 if response["status"] == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
