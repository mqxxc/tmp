#include "gzapp/sensor.h"

#include <chrono>
#include <climits>
#include <thread>

#include "gzapp/log.h"
#include "gzapp/register.h"

namespace gzapp {
namespace {

bool validDataWidth(std::uint8_t width) {
    return width >= 1 && width <= 4;
}

bool validSettingsWidth(std::uint8_t width) {
    return width == 1 || width == 2 || width == 4;
}

bool readIntOpt(const Config& config, const std::string& section, const std::string& key,
                long long minValue, long long maxValue, long long defaultValue, long long& out,
                std::string& err) {
    if (!config.has(section, key)) {
        out = defaultValue;
        return true;
    }
    const std::string raw = config.get(section, key);
    long long value = 0;
    if (!parseInteger(raw, value)) {
        err = "[" + section + "] " + key + ": invalid integer '" + raw + "'";
        return false;
    }
    if (value < minValue || value > maxValue) {
        err = "[" + section + "] " + key + ": out of range (" + std::to_string(value) + ")";
        return false;
    }
    out = value;
    return true;
}

bool readIntRequired(const Config& config, const std::string& section, const std::string& key,
                     long long minValue, long long maxValue, long long& out, std::string& err) {
    if (!config.has(section, key)) {
        err = "[" + section + "] missing required key: " + key;
        return false;
    }
    return readIntOpt(config, section, key, minValue, maxValue, 0, out, err);
}

bool readBoolOpt(const Config& config, const std::string& section, const std::string& key,
                 bool defaultValue, bool& out, std::string& err) {
    if (!config.has(section, key)) {
        out = defaultValue;
        return true;
    }
    const std::string raw = config.get(section, key);
    if (!parseBoolean(raw, out)) {
        err = "[" + section + "] " + key + ": invalid boolean '" + raw + "'";
        return false;
    }
    return true;
}

bool parseEndian(const std::string& text, bool& bigEndian) {
    const std::string value = toLower(text);
    if (value == "big" || value == "be") {
        bigEndian = true;
        return true;
    }
    if (value == "little" || value == "le") {
        bigEndian = false;
        return true;
    }
    return false;
}

}  // namespace

bool MemoryI2cBus::open(const std::string& device, std::uint16_t address, std::string& err) {
    if (device.empty()) {
        err = "mock i2c device name is empty";
        return false;
    }
    if (address > 0x7F) {
        err = "invalid 7-bit i2c address";
        return false;
    }
    address_ = address;
    open_ = true;
    return true;
}

void MemoryI2cBus::close() {
    open_ = false;
}

bool MemoryI2cBus::read(std::uint16_t reg, std::uint8_t regWidth, std::uint8_t dataWidth,
                        bool /*bigEndian*/, std::uint32_t& value, std::string& err) {
    if (!open_) {
        err = "mock i2c bus is not open";
        return false;
    }
    if (regWidth != 1 && regWidth != 2) {
        err = "invalid i2c register width";
        return false;
    }
    if (regWidth == 1 && reg > 0xFF) {
        err = "register address does not fit 1-byte reg_width";
        return false;
    }
    if (!validDataWidth(dataWidth)) {
        err = "invalid i2c data width";
        return false;
    }
    const auto it = registers_.find(reg);
    value = (it == registers_.end() ? 0u : it->second) & widthMask(dataWidth);
    return true;
}

bool MemoryI2cBus::write(std::uint16_t reg, std::uint8_t regWidth, std::uint8_t dataWidth,
                         bool /*bigEndian*/, std::uint32_t value, std::string& err) {
    if (!open_) {
        err = "mock i2c bus is not open";
        return false;
    }
    if (regWidth != 1 && regWidth != 2) {
        err = "invalid i2c register width";
        return false;
    }
    if (regWidth == 1 && reg > 0xFF) {
        err = "register address does not fit 1-byte reg_width";
        return false;
    }
    if (!validDataWidth(dataWidth)) {
        err = "invalid i2c data width";
        return false;
    }
    registers_[reg] = value & widthMask(dataWidth);
    ++writeCount_;
    return true;
}

SensorController::SensorController(II2cBus& bus) : bus_(&bus) {}

bool SensorController::configure(const SensorSettings& settings, std::vector<SensorInitStep> init,
                                 std::map<std::uint32_t, SensorParamDef> params,
                                 std::string& err) {
    if (settings.regWidth != 1 && settings.regWidth != 2) {
        err = "[sensor] reg_width must be 1 or 2";
        return false;
    }
    if (!validSettingsWidth(settings.dataWidth)) {
        err = "[sensor] data_width must be 1, 2 or 4";
        return false;
    }
    for (const auto& item : params) {
        const SensorParamDef& param = item.second;
        if (param.regWidth != 1 && param.regWidth != 2) {
            err = "param " + std::to_string(param.id) + ": invalid reg_width";
            return false;
        }
        if (!validDataWidth(param.dataWidth)) {
            err = "param " + std::to_string(param.id) + ": invalid width";
            return false;
        }
        if (param.mul == 0 || param.div == 0) {
            err = "param " + std::to_string(param.id) + ": mul/div must be non-zero";
            return false;
        }
    }

    settings_ = settings;
    init_ = std::move(init);
    params_ = std::move(params);
    initialized_ = false;
    return true;
}

bool SensorController::initialize(std::string& err) {
    if (!settings_.enabled) {
        initialized_ = true;
        return true;
    }
    if (initialized_) {
        return true;
    }
    if (!bus_->open(settings_.device, settings_.address, err)) {
        err = "sensor i2c open failed: " + err;
        return false;
    }

    GZ_INFO("sensor init: %llu steps on %s addr=0x%02x", static_cast<unsigned long long>(init_.size()), settings_.device.c_str(),
            settings_.address);

    for (std::size_t i = 0; i < init_.size(); ++i) {
        const SensorInitStep& step = init_[i];
        switch (step.op) {
            case SensorInitStep::Op::Write: {
                if (!bus_->write(step.reg, settings_.regWidth, settings_.dataWidth,
                                 settings_.bigEndian, step.value, err)) {
                    err = "sensor init step " + std::to_string(i + 1) + " (write 0x" +
                          std::to_string(step.reg) + "): " + err;
                    bus_->close();
                    return false;
                }
                break;
            }
            case SensorInitStep::Op::Delay: {
                if (step.delayMs > 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(step.delayMs));
                }
                break;
            }
            case SensorInitStep::Op::Poll: {
                const auto deadline = std::chrono::steady_clock::now() +
                                      std::chrono::milliseconds(step.timeoutMs);
                bool matched = false;
                std::uint32_t value = 0;
                while (std::chrono::steady_clock::now() < deadline) {
                    if (!bus_->read(step.reg, settings_.regWidth, settings_.dataWidth,
                                    settings_.bigEndian, value, err)) {
                        err = "sensor init step " + std::to_string(i + 1) + " (poll 0x" +
                              std::to_string(step.reg) + "): " + err;
                        bus_->close();
                        return false;
                    }
                    if ((value & step.mask) == (step.value & step.mask)) {
                        matched = true;
                        break;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
                if (!matched) {
                    err = "sensor init step " + std::to_string(i + 1) + " (poll 0x" +
                          std::to_string(step.reg) + "): timeout, last value=0x" +
                          std::to_string(value);
                    bus_->close();
                    return false;
                }
                break;
            }
        }
    }

    if (settings_.applyDefaults) {
        std::size_t applied = 0;
        for (const auto& item : params_) {
            const SensorParamDef& param = item.second;
            const std::int64_t raw = static_cast<std::int64_t>(param.defaultPhysical) *
                                     static_cast<std::int64_t>(param.mul) /
                                     static_cast<std::int64_t>(param.div);
            if (raw < 0 || static_cast<std::uint64_t>(raw) > widthMask(param.dataWidth)) {
                err = "default value does not fit register width for param " +
                      std::to_string(param.id);
                bus_->close();
                return false;
            }
            if (!writeRaw(param, static_cast<std::uint32_t>(raw), err)) {
                err = "failed to apply default for param " + std::to_string(param.id) + ": " + err;
                bus_->close();
                return false;
            }
            ++applied;
        }
        GZ_INFO("applied %llu default parameter values",
                static_cast<unsigned long long>(applied));
    }

    initialized_ = true;
    GZ_INFO("sensor init complete");
    return true;
}

bool SensorController::hasParam(std::uint32_t id) const {
    return params_.find(id) != params_.end();
}

const SensorParamDef* SensorController::paramDef(std::uint32_t id) const {
    const auto it = params_.find(id);
    return it == params_.end() ? nullptr : &it->second;
}

bool SensorController::readRaw(const SensorParamDef& param, std::uint32_t& raw,
                               std::string& err) {
    return bus_->read(param.reg, param.regWidth, param.dataWidth, param.bigEndian, raw, err);
}

bool SensorController::writeRaw(const SensorParamDef& param, std::uint32_t raw,
                                std::string& err) {
    return bus_->write(param.reg, param.regWidth, param.dataWidth, param.bigEndian, raw, err);
}

bool SensorController::getParam(std::uint32_t id, std::uint32_t& value, std::string& err) {
    const auto it = params_.find(id);
    if (it == params_.end()) {
        err = "sensor parameter not configured: " + std::to_string(id);
        return false;
    }
    if (!initialized_) {
        err = "sensor is not initialized";
        return false;
    }

    std::uint32_t raw = 0;
    if (!readRaw(it->second, raw, err)) {
        return false;
    }
    const std::int64_t physical =
        static_cast<std::int64_t>(raw) * static_cast<std::int64_t>(it->second.div) /
        static_cast<std::int64_t>(it->second.mul);
    if (physical < 0 || physical > 0xFFFFFFFFLL) {
        err = "sensor parameter conversion overflow";
        return false;
    }
    value = static_cast<std::uint32_t>(physical);
    return true;
}

bool SensorController::setParam(std::uint32_t id, std::uint32_t value, std::uint32_t& applied,
                                std::string& err) {
    const auto it = params_.find(id);
    if (it == params_.end()) {
        err = "sensor parameter not configured: " + std::to_string(id);
        return false;
    }
    if (!initialized_) {
        err = "sensor is not initialized";
        return false;
    }

    const SensorParamDef& param = it->second;
    const std::int64_t physical = static_cast<std::int64_t>(value);
    if (physical < param.min || physical > param.max) {
        err = "value " + std::to_string(value) + " outside [" + std::to_string(param.min) + ", " +
              std::to_string(param.max) + "]";
        return false;
    }

    if (param.mul != 0 && physical > LLONG_MAX / static_cast<std::int64_t>(param.mul)) {
        err = "sensor parameter conversion overflow";
        return false;
    }
    const std::int64_t rawValue =
        physical * static_cast<std::int64_t>(param.mul) / static_cast<std::int64_t>(param.div);
    if (rawValue < 0 || static_cast<std::uint64_t>(rawValue) > widthMask(param.dataWidth)) {
        err = "converted raw value does not fit register width";
        return false;
    }

    if (!writeRaw(param, static_cast<std::uint32_t>(rawValue), err)) {
        return false;
    }

    std::uint32_t readback = 0;
    if (!readRaw(param, readback, err)) {
        return false;
    }
    const std::int64_t appliedValue =
        static_cast<std::int64_t>(readback) * static_cast<std::int64_t>(param.div) /
        static_cast<std::int64_t>(param.mul);
    if (appliedValue < 0 || appliedValue > 0xFFFFFFFFLL) {
        err = "sensor parameter readback overflow";
        return false;
    }
    applied = static_cast<std::uint32_t>(appliedValue);
    if (readback != static_cast<std::uint32_t>(rawValue)) {
        GZ_DEBUG("param %u: wrote raw 0x%x, read back 0x%x", id,
                 static_cast<unsigned>(rawValue), static_cast<unsigned>(readback));
    }
    return true;
}

bool SensorController::setStreaming(bool on, std::string& err) {
    if (!settings_.enabled || !settings_.hasStream) {
        err = "sensor stream register is not configured";
        return false;
    }
    if (!initialized_) {
        err = "sensor is not initialized";
        return false;
    }
    const std::uint32_t value = on ? settings_.streamOn : settings_.streamOff;
    if (!bus_->write(settings_.streamReg, settings_.regWidth, settings_.dataWidth,
                     settings_.bigEndian, value, err)) {
        return false;
    }
    return true;
}

bool SensorController::softTrigger(std::string& err) {
    if (!settings_.enabled || !settings_.hasTrigger) {
        err = "sensor trigger register is not configured";
        return false;
    }
    if (!initialized_) {
        err = "sensor is not initialized";
        return false;
    }
    return bus_->write(settings_.triggerReg, settings_.regWidth, settings_.dataWidth,
                       settings_.bigEndian, settings_.triggerValue, err);
}

bool loadSensorConfig(const Config& config, SensorSettings& settings,
                      std::vector<SensorInitStep>& init,
                      std::map<std::uint32_t, SensorParamDef>& params, std::string& err) {
    settings = SensorSettings{};
    init.clear();
    params.clear();

    if (!readBoolOpt(config, "sensor", "enabled", true, settings.enabled, err) ||
        !readBoolOpt(config, "sensor", "required", true, settings.required, err) ||
        !readBoolOpt(config, "sensor", "apply_defaults", false, settings.applyDefaults, err)) {
        return false;
    }
    if (!settings.enabled) {
        return true;
    }

    settings.backend = toLower(config.get("sensor", "backend", "i2c"));
    if (settings.backend != "i2c" && settings.backend != "mock") {
        err = "[sensor] backend must be 'i2c' or 'mock'";
        return false;
    }
    settings.device = config.get("sensor", "device", "/dev/i2c-1");
    if (settings.device.empty()) {
        err = "[sensor] device is empty";
        return false;
    }

    long long number = 0;
    if (!readIntOpt(config, "sensor", "address", 0, 0x7F, 0x36, number, err)) {
        return false;
    }
    settings.address = static_cast<std::uint16_t>(number);

    if (!readIntOpt(config, "sensor", "reg_width", 1, 2, 2, number, err)) {
        return false;
    }
    settings.regWidth = static_cast<std::uint8_t>(number);

    if (!readIntOpt(config, "sensor", "data_width", 1, 4, 1, number, err)) {
        return false;
    }
    settings.dataWidth = static_cast<std::uint8_t>(number);
    if (!validSettingsWidth(settings.dataWidth)) {
        err = "[sensor] data_width must be 1, 2 or 4";
        return false;
    }

    if (!parseEndian(config.get("sensor", "data_endian", "big"), settings.bigEndian)) {
        err = "[sensor] data_endian must be 'big' or 'little'";
        return false;
    }

    const std::uint32_t mask = widthMask(settings.dataWidth);
    const long long maxReg = settings.regWidth == 1 ? 0xFF : 0xFFFF;
    if (config.has("sensor", "stream_reg")) {
        settings.hasStream = true;
        if (!readIntOpt(config, "sensor", "stream_reg", 0, maxReg, 0, number, err)) {
            return false;
        }
        settings.streamReg = static_cast<std::uint16_t>(number);
        long long streamOn = 0;
        long long streamOff = 0;
        if (!readIntOpt(config, "sensor", "stream_on", 0, mask, 1, streamOn, err) ||
            !readIntOpt(config, "sensor", "stream_off", 0, mask, 0, streamOff, err)) {
            return false;
        }
        settings.streamOn = static_cast<std::uint32_t>(streamOn);
        settings.streamOff = static_cast<std::uint32_t>(streamOff);
    }

    if (config.has("sensor", "trigger_reg")) {
        settings.hasTrigger = true;
        if (!readIntOpt(config, "sensor", "trigger_reg", 0, maxReg, 0, number, err)) {
            return false;
        }
        settings.triggerReg = static_cast<std::uint16_t>(number);
        if (!readIntOpt(config, "sensor", "trigger_value", 0, mask, 1, number, err)) {
            return false;
        }
        settings.triggerValue = static_cast<std::uint32_t>(number);
    }

    // ---------------------------------------------------------------------
    // [sensor.init] : ordered list of writes, delays and polls.
    //   w     = 0xREG 0xVALUE
    //   delay = MILLISECONDS
    //   poll  = 0xREG 0xMASK 0xVALUE TIMEOUT_MS
    // ---------------------------------------------------------------------
    std::size_t stepNumber = 0;
    for (const auto& entry : config.entries("sensor.init")) {
        ++stepNumber;
        const std::string op = toLower(entry.key);
        const std::vector<std::string> args = splitWhitespace(entry.value);
        SensorInitStep step;

        if (op == "w" || op == "write") {
            if (args.size() != 2) {
                err = "[sensor.init] step " + std::to_string(stepNumber) +
                      ": expected 'w = REG VALUE'";
                return false;
            }
            long long reg = 0;
            long long value = 0;
            if (!parseInteger(args[0], reg) || !parseInteger(args[1], value)) {
                err = "[sensor.init] step " + std::to_string(stepNumber) + ": invalid integer";
                return false;
            }
            if (reg < 0 || reg > maxReg || value < 0 || value > mask) {
                err = "[sensor.init] step " + std::to_string(stepNumber) + ": value out of range";
                return false;
            }
            step.op = SensorInitStep::Op::Write;
            step.reg = static_cast<std::uint16_t>(reg);
            step.value = static_cast<std::uint32_t>(value);
            init.push_back(step);
        } else if (op == "delay") {
            if (args.size() != 1) {
                err = "[sensor.init] step " + std::to_string(stepNumber) +
                      ": expected 'delay = MILLISECONDS'";
                return false;
            }
            long long delay = 0;
            if (!parseInteger(args[0], delay) || delay < 0 || delay > 600000) {
                err = "[sensor.init] step " + std::to_string(stepNumber) + ": invalid delay";
                return false;
            }
            step.op = SensorInitStep::Op::Delay;
            step.delayMs = static_cast<int>(delay);
            init.push_back(step);
        } else if (op == "poll") {
            if (args.size() != 4) {
                err = "[sensor.init] step " + std::to_string(stepNumber) +
                      ": expected 'poll = REG MASK VALUE TIMEOUT_MS'";
                return false;
            }
            long long reg = 0;
            long long value = 0;
            long long expected = 0;
            long long timeout = 0;
            if (!parseInteger(args[0], reg) || !parseInteger(args[1], value) ||
                !parseInteger(args[2], expected) || !parseInteger(args[3], timeout)) {
                err = "[sensor.init] step " + std::to_string(stepNumber) + ": invalid integer";
                return false;
            }
            if (reg < 0 || reg > maxReg || value < 0 || value > mask || expected < 0 ||
                expected > mask) {
                err = "[sensor.init] step " + std::to_string(stepNumber) + ": value out of range";
                return false;
            }
            if (timeout <= 0 || timeout > 600000) {
                err = "[sensor.init] step " + std::to_string(stepNumber) + ": invalid timeout";
                return false;
            }
            step.op = SensorInitStep::Op::Poll;
            step.reg = static_cast<std::uint16_t>(reg);
            step.mask = static_cast<std::uint32_t>(value);
            step.value = static_cast<std::uint32_t>(expected);
            step.timeoutMs = static_cast<int>(timeout);
            init.push_back(step);
        } else {
            err = "[sensor.init] step " + std::to_string(stepNumber) + ": unknown operation '" +
                  entry.key + "'";
            return false;
        }
    }

    // ---------------------------------------------------------------------
    // [param.0xNNNN] sections targeting the sensor.
    // ---------------------------------------------------------------------
    for (const auto& section : config.sections()) {
        if (section.rfind("param.", 0) != 0) {
            continue;
        }
        if (toLower(config.get(section, "target", "sensor")) != "sensor") {
            continue;
        }

        long long id = 0;
        if (!parseInteger(section.substr(6), id) || id <= 0 || id > 0xFFFFFFFFLL) {
            err = "invalid parameter section: [" + section + "]";
            return false;
        }

        SensorParamDef param;
        param.id = static_cast<std::uint32_t>(id);

        long long reg = 0;
        if (!readIntRequired(config, section, "reg", 0, 0xFFFF, reg, err)) {
            return false;
        }
        param.reg = static_cast<std::uint16_t>(reg);

        if (!readIntOpt(config, section, "reg_width", 1, 2, settings.regWidth, number, err)) {
            return false;
        }
        param.regWidth = static_cast<std::uint8_t>(number);
        if (param.regWidth == 1 && param.reg > 0xFF) {
            err = "[" + section + "] reg does not fit 1-byte reg_width";
            return false;
        }

        if (!readIntOpt(config, section, "width", 1, 4, settings.dataWidth, number, err)) {
            return false;
        }
        param.dataWidth = static_cast<std::uint8_t>(number);
        if (!validDataWidth(param.dataWidth)) {
            err = "[" + section + "] width must be 1..4";
            return false;
        }

        if (config.has(section, "endian")) {
            if (!parseEndian(config.get(section, "endian"), param.bigEndian)) {
                err = "[" + section + "] endian must be 'big' or 'little'";
                return false;
            }
        } else {
            param.bigEndian = settings.bigEndian;
        }

        if (!readIntOpt(config, section, "mul", 1, 1000000, 1, number, err)) {
            return false;
        }
        param.mul = static_cast<std::uint32_t>(number);
        if (!readIntOpt(config, section, "div", 1, 1000000, 1, number, err)) {
            return false;
        }
        param.div = static_cast<std::uint32_t>(number);

        const long long paramMask = static_cast<long long>(widthMask(param.dataWidth));
        if (!readIntOpt(config, section, "min", 0, 0xFFFFFFFFLL, 0, number, err)) {
            return false;
        }
        param.min = number;
        if (!readIntOpt(config, section, "max", 0, 0xFFFFFFFFLL, paramMask, number, err)) {
            return false;
        }
        param.max = number;
        if (param.min > param.max) {
            err = "[" + section + "] min is greater than max";
            return false;
        }

        if (config.has(section, "default")) {
            if (!readIntOpt(config, section, "default", 0, 0xFFFFFFFFLL, 0, number, err)) {
                return false;
            }
            param.defaultPhysical = number;
            if (param.defaultPhysical < param.min || param.defaultPhysical > param.max) {
                err = "[" + section + "] default is outside [min, max]";
                return false;
            }
        } else {
            param.defaultPhysical = param.min;
        }

        if (params.find(param.id) != params.end()) {
            err = "duplicate parameter id: " + std::to_string(param.id);
            return false;
        }
        params.emplace(param.id, param);
    }

    return true;
}

}  // namespace gzapp
