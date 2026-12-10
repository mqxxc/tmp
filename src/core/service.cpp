#include "gzapp/service.h"

#include <climits>

#include "gzapp/log.h"

namespace gzapp {
namespace {

constexpr std::uint32_t kBehaviorDataStream = 0x0001;
constexpr std::uint32_t kBehaviorSoftTrigger = 0x0002;

}  // namespace

ParameterService::ParameterService(SensorController* sensor, RegisterMap* registers)
    : sensor_(sensor), registers_(registers) {}

bool ParameterService::addFpgaParam(std::uint32_t id, const std::string& registerName,
                                    std::uint32_t mul, std::uint32_t div, std::int64_t min,
                                    std::int64_t max, std::string& err) {
    if (id == 0) {
        err = "parameter id must be non-zero";
        return false;
    }
    if (registers_ == nullptr || !registers_->has(registerName)) {
        err = "unknown register for parameter " + std::to_string(id) + ": " + registerName;
        return false;
    }
    if (sensor_ != nullptr && sensor_->hasParam(id)) {
        err = "parameter " + std::to_string(id) + " is already provided by the sensor";
        return false;
    }
    if (fpgaParams_.find(id) != fpgaParams_.end()) {
        err = "duplicate FPGA parameter id: " + std::to_string(id);
        return false;
    }
    if (mul == 0 || div == 0) {
        err = "parameter " + std::to_string(id) + ": mul/div must be non-zero";
        return false;
    }
    if (min < 0 || max > 0xFFFFFFFFLL || min > max) {
        err = "parameter " + std::to_string(id) + ": invalid range";
        return false;
    }

    FpgaRoute route;
    route.registerName = registerName;
    route.mul = mul;
    route.div = div;
    route.min = min;
    route.max = max;
    fpgaParams_.emplace(id, route);
    return true;
}

bool ParameterService::has(std::uint32_t id) const {
    if (sensor_ != nullptr && sensor_->hasParam(id)) {
        return true;
    }
    return fpgaParams_.find(id) != fpgaParams_.end();
}

protocol::Status ParameterService::get(std::uint32_t id, std::uint32_t& value,
                                       std::string& err) {
    if (sensor_ != nullptr && sensor_->hasParam(id)) {
        if (!sensor_->getParam(id, value, err)) {
            return protocol::Status::ExecutionFailed;
        }
        return protocol::Status::Success;
    }

    const auto it = fpgaParams_.find(id);
    if (it == fpgaParams_.end()) {
        err = "unsupported parameter id: " + std::to_string(id);
        return protocol::Status::Unsupported;
    }

    std::uint32_t raw = 0;
    if (!registers_->read(it->second.registerName, raw, err)) {
        return protocol::Status::ExecutionFailed;
    }
    const std::int64_t physical =
        static_cast<std::int64_t>(raw) * static_cast<std::int64_t>(it->second.div) /
        static_cast<std::int64_t>(it->second.mul);
    if (physical < 0 || physical > 0xFFFFFFFFLL) {
        err = "parameter conversion overflow: " + std::to_string(id);
        return protocol::Status::ExecutionFailed;
    }
    value = static_cast<std::uint32_t>(physical);
    return protocol::Status::Success;
}

protocol::Status ParameterService::set(std::uint32_t id, std::uint32_t value,
                                       std::uint32_t& applied, std::string& err) {
    if (sensor_ != nullptr && sensor_->hasParam(id)) {
        const SensorParamDef* def = sensor_->paramDef(id);
        if (def == nullptr) {
            err = "sensor parameter not found: " + std::to_string(id);
            return protocol::Status::Unsupported;
        }
        if (static_cast<std::int64_t>(value) < def->min ||
            static_cast<std::int64_t>(value) > def->max) {
            err = "value " + std::to_string(value) + " outside [" + std::to_string(def->min) +
                  ", " + std::to_string(def->max) + "]";
            return protocol::Status::ParameterError;
        }
        if (!sensor_->setParam(id, value, applied, err)) {
            return protocol::Status::ExecutionFailed;
        }
        return protocol::Status::Success;
    }

    const auto it = fpgaParams_.find(id);
    if (it == fpgaParams_.end()) {
        err = "unsupported parameter id: " + std::to_string(id);
        return protocol::Status::Unsupported;
    }
    if (static_cast<std::int64_t>(value) < it->second.min ||
        static_cast<std::int64_t>(value) > it->second.max) {
        err = "value " + std::to_string(value) + " outside [" +
              std::to_string(it->second.min) + ", " + std::to_string(it->second.max) + "]";
        return protocol::Status::ParameterError;
    }

    if (static_cast<std::int64_t>(value) >
        LLONG_MAX / static_cast<std::int64_t>(it->second.mul)) {
        err = "parameter conversion overflow";
        return protocol::Status::ParameterError;
    }
    const std::int64_t rawValue =
        static_cast<std::int64_t>(value) * static_cast<std::int64_t>(it->second.mul) /
        static_cast<std::int64_t>(it->second.div);

    const RegisterDef* def = registers_->find(it->second.registerName);
    if (def == nullptr) {
        err = "register disappeared: " + it->second.registerName;
        return protocol::Status::ExecutionFailed;
    }
    if (static_cast<std::uint64_t>(rawValue) > widthMask(def->width)) {
        err = "converted value does not fit register width";
        return protocol::Status::ParameterError;
    }

    if (!registers_->write(it->second.registerName, static_cast<std::uint32_t>(rawValue), err)) {
        return protocol::Status::ExecutionFailed;
    }

    std::uint32_t readback = 0;
    if (!registers_->read(it->second.registerName, readback, err)) {
        return protocol::Status::ExecutionFailed;
    }
    const std::int64_t appliedValue =
        static_cast<std::int64_t>(readback) * static_cast<std::int64_t>(it->second.div) /
        static_cast<std::int64_t>(it->second.mul);
    if (appliedValue < 0 || appliedValue > 0xFFFFFFFFLL) {
        err = "parameter readback overflow";
        return protocol::Status::ExecutionFailed;
    }
    applied = static_cast<std::uint32_t>(appliedValue);
    return protocol::Status::Success;
}

BehaviorService::BehaviorService(SensorController* sensor, RegisterMap* registers)
    : sensor_(sensor), registers_(registers) {}

bool BehaviorService::setStreamRegister(const std::string& name, std::string& err) {
    if (registers_ == nullptr || !registers_->has(name)) {
        err = "unknown stream register: " + name;
        return false;
    }
    streamRegister_ = name;
    return true;
}

bool BehaviorService::setTriggerRegister(const std::string& name, std::string& err) {
    if (registers_ == nullptr || !registers_->has(name)) {
        err = "unknown trigger register: " + name;
        return false;
    }
    triggerRegister_ = name;
    return true;
}

protocol::Status BehaviorService::execute(std::uint32_t id, std::uint32_t value,
                                          std::uint32_t& result, std::string& err) {
    result = 0;

    if (id == kBehaviorDataStream) {
        if (value > 1) {
            err = "data stream value must be 0 or 1";
            return protocol::Status::ParameterError;
        }
        if (!streamRegister_.empty()) {
            if (!registers_->write(streamRegister_, value, err)) {
                return protocol::Status::ExecutionFailed;
            }
        } else {
            if (sensor_ == nullptr || !sensor_->settings().hasStream) {
                err = "no stream register configured";
                return protocol::Status::Unsupported;
            }
            if (!sensor_->setStreaming(value != 0, err)) {
                return protocol::Status::ExecutionFailed;
            }
        }
        result = value;
        return protocol::Status::Success;
    }

    if (id == kBehaviorSoftTrigger) {
        if (!triggerRegister_.empty()) {
            if (!registers_->write(triggerRegister_, 1, err)) {
                return protocol::Status::ExecutionFailed;
            }
        } else {
            if (sensor_ == nullptr || !sensor_->settings().hasTrigger) {
                err = "no trigger register configured";
                return protocol::Status::Unsupported;
            }
            if (!sensor_->softTrigger(err)) {
                return protocol::Status::ExecutionFailed;
            }
        }
        result = 1;
        return protocol::Status::Success;
    }

    err = "unsupported behavior id: " + std::to_string(id);
    return protocol::Status::Unsupported;
}

}  // namespace gzapp
