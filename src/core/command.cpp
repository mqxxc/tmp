#include "gzapp/command.h"

#include <vector>

#include "gzapp/log.h"

namespace gzapp {
namespace {

constexpr std::uint32_t kMaxRawLength = 64;

protocol::Tlv makeU32Tlv(std::uint32_t tag, std::uint32_t value) {
    protocol::Tlv tlv;
    tlv.tag = tag;
    tlv.value = protocol::u32Value(value);
    return tlv;
}

}  // namespace

CommandDispatcher::CommandDispatcher(ParameterService& parameters, BehaviorService& behaviors,
                                     IRawRegisterAccess* rawRegisters, bool allowRawRegisters)
    : parameters_(parameters),
      behaviors_(behaviors),
      rawRegisters_(rawRegisters),
      allowRawRegisters_(allowRawRegisters) {}

bool CommandDispatcher::dispatch(const protocol::Frame& request, protocol::Frame& response,
                                 std::string& err) {
    if (request.type != protocol::MsgType::Request) {
        err = "not a request frame";
        return false;
    }

    response = protocol::Frame{};
    response.type = protocol::MsgType::Response;
    response.command = request.command;
    response.seq = request.seq;
    response.status = static_cast<std::uint8_t>(protocol::Status::Success);

    protocol::Status status = protocol::Status::Success;
    switch (static_cast<protocol::Command>(request.command)) {
        case protocol::Command::GetValue:
            status = handleGet(request, response, err);
            break;
        case protocol::Command::SetValue:
            status = handleSet(request, response, err);
            break;
        case protocol::Command::Behavior:
            status = handleBehavior(request, response, err);
            break;
        case protocol::Command::ReadRegister:
            status = handleReadRegister(request, response, err);
            break;
        case protocol::Command::WriteRegister:
            status = handleWriteRegister(request, response, err);
            break;
        default:
            err = "unsupported command: " + std::to_string(request.command);
            status = protocol::Status::Unsupported;
            break;
    }

    response.status = static_cast<std::uint8_t>(status);
    if (status != protocol::Status::Success) {
        GZ_WARN("command %s seq=%u failed: %s (%s)",
                protocol::commandName(static_cast<protocol::Command>(request.command)),
                request.seq, protocol::statusName(status), err.c_str());
    }
    return true;
}

protocol::Status CommandDispatcher::handleGet(const protocol::Frame& request,
                                              protocol::Frame& response, std::string& err) {
    if (request.tlvs.empty()) {
        err = "GET request has no parameter TLVs";
        return protocol::Status::ParameterError;
    }

    for (const auto& tlv : request.tlvs) {
        std::uint32_t value = 0;
        const protocol::Status status = parameters_.get(tlv.tag, value, err);
        if (status != protocol::Status::Success) {
            response.tlvs.clear();
            return status;
        }
        response.tlvs.push_back(makeU32Tlv(tlv.tag, value));
    }
    return protocol::Status::Success;
}

protocol::Status CommandDispatcher::handleSet(const protocol::Frame& request,
                                              protocol::Frame& response, std::string& err) {
    if (request.tlvs.empty()) {
        err = "SET request has no parameter TLVs";
        return protocol::Status::ParameterError;
    }

    for (const auto& tlv : request.tlvs) {
        std::uint32_t value = 0;
        if (!protocol::valueToU32(tlv.value, value)) {
            err = "SET value for parameter " + std::to_string(tlv.tag) +
                  " must be 1..4 bytes";
            response.tlvs.clear();
            return protocol::Status::ParameterError;
        }
        std::uint32_t applied = 0;
        const protocol::Status status = parameters_.set(tlv.tag, value, applied, err);
        if (status != protocol::Status::Success) {
            response.tlvs.clear();
            return status;
        }
        response.tlvs.push_back(makeU32Tlv(tlv.tag, applied));
    }
    return protocol::Status::Success;
}

protocol::Status CommandDispatcher::handleBehavior(const protocol::Frame& request,
                                                   protocol::Frame& response, std::string& err) {
    if (request.tlvs.empty()) {
        err = "BEHAVIOR request has no behavior TLV";
        return protocol::Status::ParameterError;
    }

    const protocol::Tlv& tlv = request.tlvs.front();
    std::uint32_t value = 0;
    if (!tlv.value.empty() && !protocol::valueToU32(tlv.value, value)) {
        err = "behavior value must be 1..4 bytes";
        return protocol::Status::ParameterError;
    }

    std::uint32_t result = 0;
    const protocol::Status status = behaviors_.execute(tlv.tag, value, result, err);
    if (status != protocol::Status::Success) {
        return status;
    }
    response.tlvs.push_back(makeU32Tlv(tlv.tag, result));
    return protocol::Status::Success;
}

protocol::Status CommandDispatcher::handleReadRegister(const protocol::Frame& request,
                                                       protocol::Frame& response,
                                                       std::string& err) {
    if (!allowRawRegisters_ || rawRegisters_ == nullptr) {
        err = "raw register access is disabled";
        return protocol::Status::Unsupported;
    }
    if (request.tlvs.size() != 1) {
        err = "READ_REGISTER expects exactly one TLV";
        return protocol::Status::ParameterError;
    }

    const protocol::Tlv& tlv = request.tlvs.front();
    std::uint32_t length = 4;
    if (!tlv.value.empty() && !protocol::valueToU32(tlv.value, length)) {
        err = "READ_REGISTER length must be 1..4 bytes";
        return protocol::Status::ParameterError;
    }
    if (length == 0 || length > kMaxRawLength) {
        err = "READ_REGISTER length must be 1..64";
        return protocol::Status::ParameterError;
    }

    std::vector<std::uint8_t> data;
    if (!rawRegisters_->read(tlv.tag, length, data, err)) {
        return protocol::Status::ExecutionFailed;
    }
    protocol::Tlv result;
    result.tag = tlv.tag;
    result.value = std::move(data);
    response.tlvs.push_back(std::move(result));
    return protocol::Status::Success;
}

protocol::Status CommandDispatcher::handleWriteRegister(const protocol::Frame& request,
                                                        protocol::Frame& response,
                                                        std::string& err) {
    if (!allowRawRegisters_ || rawRegisters_ == nullptr) {
        err = "raw register access is disabled";
        return protocol::Status::Unsupported;
    }
    if (request.tlvs.size() != 1) {
        err = "WRITE_REGISTER expects exactly one TLV";
        return protocol::Status::ParameterError;
    }

    const protocol::Tlv& tlv = request.tlvs.front();
    if (tlv.value.empty() || tlv.value.size() > kMaxRawLength) {
        err = "WRITE_REGISTER data must be 1..64 bytes";
        return protocol::Status::ParameterError;
    }

    if (!rawRegisters_->write(tlv.tag, tlv.value, err)) {
        return protocol::Status::ExecutionFailed;
    }

    std::vector<std::uint8_t> readback;
    if (rawRegisters_->read(tlv.tag, static_cast<std::uint32_t>(tlv.value.size()), readback,
                            err)) {
        protocol::Tlv result;
        result.tag = tlv.tag;
        result.value = std::move(readback);
        response.tlvs.push_back(std::move(result));
    }
    return protocol::Status::Success;
}

}  // namespace gzapp
