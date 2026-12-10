#include "application.h"

#include <climits>
#include <utility>

#include "gzapp/log.h"
#include "gzapp/protocol.h"
#include "gzapp/version.h"
#include "i2c_bus.h"
#include "mmap_backend.h"
#include "serial_channel.h"
#include "tcp_channel.h"

namespace gzapp {
namespace {

bool cfgInt(const Config& config, const std::string& section, const std::string& key,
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

bool cfgRequiredInt(const Config& config, const std::string& section, const std::string& key,
                    long long minValue, long long maxValue, long long& out, std::string& err) {
    if (!config.has(section, key)) {
        err = "[" + section + "] missing required key: " + key;
        return false;
    }
    return cfgInt(config, section, key, minValue, maxValue, 0, out, err);
}

bool cfgBool(const Config& config, const std::string& section, const std::string& key,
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

}  // namespace

Application::Application() = default;
Application::~Application() = default;

bool Application::init(const std::string& configPath, std::string& err) {
    if (!Config::parseFile(configPath, config_, err)) {
        return false;
    }
    GZ_INFO("loaded configuration: %s", configPath.c_str());

    LogLevel level = LogLevel::Info;
    const std::string levelText = config_.get("app", "log_level", "info");
    if (parseLogLevel(levelText, level)) {
        setLogLevel(level);
    } else {
        GZ_WARN("invalid log_level '%s', using info", levelText.c_str());
    }

    if (!cfgBool(config_, "app", "crc", true, crcEnabled_, err)) {
        return false;
    }
    if (!cfgBool(config_, "app", "allow_raw_registers", false, allowRawRegisters_, err)) {
        return false;
    }

    if (!setupFpga(err)) {
        return false;
    }
    if (!setupSensor(err)) {
        return false;
    }
    if (!setupServices(err)) {
        return false;
    }
    if (!setupTransport(err)) {
        return false;
    }

    GZ_INFO("gzcam-app %s ready", GZAPP_VERSION_STRING);
    return true;
}

bool Application::setupFpga(std::string& err) {
    const std::string backend = toLower(config_.get("fpga", "backend", "mock"));
    long long size = 0;

    if (backend == "mmap") {
        if (!cfgInt(config_, "fpga", "size", 1, 0x40000000LL, 0x10000, size, err)) {
            return false;
        }
        long long base = 0;
        if (!cfgInt(config_, "fpga", "base", 0, LLONG_MAX, 0, base, err)) {
            return false;
        }
        const std::string device = config_.get("fpga", "device", "/dev/mem");
        auto mmap = std::make_unique<MmapRegisterBackend>();
        if (!mmap->open(device, static_cast<std::uint64_t>(base),
                        static_cast<std::size_t>(size), err)) {
            return false;
        }
        fpgaBackend_ = std::move(mmap);
    } else if (backend == "mock") {
        if (!cfgInt(config_, "fpga", "size", 1, 16 * 1024 * 1024, 0x10000, size, err)) {
            return false;
        }
        fpgaBackend_ = std::make_unique<MemoryRegisterBackend>(static_cast<std::uint32_t>(size));
    } else {
        err = "[fpga] backend must be 'mmap' or 'mock'";
        return false;
    }

    registers_ = std::make_unique<RegisterMap>(*fpgaBackend_);
    std::size_t count = 0;
    for (const auto& section : config_.sections()) {
        if (section.rfind("reg.", 0) != 0) {
            continue;
        }
        const std::string name = section.substr(4);
        if (name.empty()) {
            err = "empty register name in section [" + section + "]";
            return false;
        }

        long long offset = 0;
        long long width = 4;
        if (!cfgRequiredInt(config_, section, "offset", 0, 0xFFFFFFFFLL, offset, err)) {
            return false;
        }
        if (!cfgInt(config_, section, "width", 1, 32, 4, width, err)) {
            return false;
        }
        // Accept both bytes (1/2/4) and bits (8/16/32).
        if (width == 8 || width == 16 || width == 32) {
            width /= 8;
        }
        if (width != 1 && width != 2 && width != 4) {
            err = "[" + section + "] width must be 1/2/4 bytes or 8/16/32 bits";
            return false;
        }

        const std::string access = toLower(config_.get(section, "access", "rw"));
        if (access != "rw" && access != "ro") {
            err = "[" + section + "] access must be 'rw' or 'ro'";
            return false;
        }

        RegisterDef def;
        def.name = name;
        def.offset = static_cast<std::uint32_t>(offset);
        def.width = static_cast<std::uint8_t>(width);
        def.writable = access == "rw";
        if (!registers_->add(def, err)) {
            return false;
        }
        ++count;
    }

    GZ_INFO("fpga backend=%s size=0x%llx registers=%llu", backend.c_str(),
            static_cast<unsigned long long>(size), static_cast<unsigned long long>(count));
    return true;
}

bool Application::setupSensor(std::string& err) {
    SensorSettings settings;
    std::vector<SensorInitStep> init;
    std::map<std::uint32_t, SensorParamDef> params;

    if (!loadSensorConfig(config_, settings, init, params, err)) {
        return false;
    }
    if (!settings.enabled) {
        GZ_INFO("sensor disabled by configuration");
        return true;
    }

    if (settings.backend == "mock") {
        i2cBus_ = std::make_unique<MemoryI2cBus>();
    } else {
        i2cBus_ = std::make_unique<LinuxI2cBus>();
    }

    const std::size_t paramCount = params.size();
    sensor_ = std::make_unique<SensorController>(*i2cBus_);
    if (!sensor_->configure(settings, std::move(init), std::move(params), err)) {
        return false;
    }

    if (!sensor_->initialize(err)) {
        if (settings.required) {
            err = "sensor initialization failed: " + err;
            return false;
        }
        GZ_WARN("sensor initialization failed (optional): %s", err.c_str());
        sensor_.reset();
        i2cBus_.reset();
        return true;
    }

    GZ_INFO("sensor ready: %s addr=0x%02x params=%llu", settings.device.c_str(),
            settings.address, static_cast<unsigned long long>(paramCount));
    return true;
}

bool Application::setupServices(std::string& err) {
    parameters_ = std::make_unique<ParameterService>(sensor_.get(), registers_.get());

    for (const auto& section : config_.sections()) {
        if (section.rfind("param.", 0) != 0) {
            continue;
        }
        const std::string target = toLower(config_.get(section, "target", "sensor"));
        if (target == "sensor") {
            continue;
        }
        if (target != "fpga") {
            err = "[" + section + "] target must be 'sensor' or 'fpga'";
            return false;
        }

        long long id = 0;
        if (!parseInteger(section.substr(6), id) || id <= 0 || id > 0xFFFFFFFFLL) {
            err = "invalid parameter section: [" + section + "]";
            return false;
        }

        const std::string registerName = config_.get(section, "register");
        if (registerName.empty()) {
            err = "[" + section + "] missing required key: register";
            return false;
        }
        const RegisterDef* def = registers_->find(registerName);
        if (def == nullptr) {
            err = "[" + section + "] unknown register: " + registerName;
            return false;
        }

        long long mul = 1;
        long long div = 1;
        long long minValue = 0;
        long long maxValue = static_cast<long long>(widthMask(def->width));
        if (!cfgInt(config_, section, "mul", 1, 1000000, 1, mul, err) ||
            !cfgInt(config_, section, "div", 1, 1000000, 1, div, err) ||
            !cfgInt(config_, section, "min", 0, 0xFFFFFFFFLL, 0, minValue, err) ||
            !cfgInt(config_, section, "max", 0, 0xFFFFFFFFLL, maxValue, maxValue, err)) {
            return false;
        }

        if (!parameters_->addFpgaParam(static_cast<std::uint32_t>(id), registerName,
                                       static_cast<std::uint32_t>(mul),
                                       static_cast<std::uint32_t>(div), minValue, maxValue, err)) {
            return false;
        }
    }

    behaviors_ = std::make_unique<BehaviorService>(sensor_.get(), registers_.get());

    const std::string streamRegister =
        config_.get("behavior", "stream_register", "");
    if (!streamRegister.empty() && !behaviors_->setStreamRegister(streamRegister, err)) {
        return false;
    }
    const std::string triggerRegister =
        config_.get("behavior", "trigger_register", "");
    if (!triggerRegister.empty() && !behaviors_->setTriggerRegister(triggerRegister, err)) {
        return false;
    }

    if (allowRawRegisters_) {
        rawAccess_ = std::make_unique<BackendRawRegisterAccess>(*fpgaBackend_);
    }
    dispatcher_ = std::make_unique<CommandDispatcher>(*parameters_, *behaviors_, rawAccess_.get(),
                                                      allowRawRegisters_);

    GZ_INFO("services ready: raw_registers=%s stream_reg=%s trigger_reg=%s",
            allowRawRegisters_ ? "on" : "off",
            behaviors_->streamRegister().empty() ? "-" : behaviors_->streamRegister().c_str(),
            behaviors_->triggerRegister().empty() ? "-" : behaviors_->triggerRegister().c_str());
    return true;
}

bool Application::setupTransport(std::string& err) {
    const std::string type = toLower(config_.get("transport", "type", "tcp"));

    if (type == "tcp") {
        long long port = 8888;
        if (!cfgInt(config_, "transport", "port", 1, 65535, 8888, port, err)) {
            return false;
        }
        const std::string bind = config_.get("transport", "bind", "0.0.0.0");
        channel_ = std::make_unique<TcpFrameChannel>(bind, static_cast<std::uint16_t>(port));
    } else if (type == "serial") {
        long long baud = 115200;
        if (!cfgInt(config_, "transport", "baud", 9600, 921600, 115200, baud, err)) {
            return false;
        }
        const std::string device = config_.get("transport", "device", "/dev/ttyS3");
        channel_ = std::make_unique<SerialFrameChannel>(device, static_cast<int>(baud));
    } else {
        err = "[transport] type must be 'tcp' or 'serial'";
        return false;
    }

    channel_->setHandler(
        [this](const std::vector<std::uint8_t>& request, std::vector<std::uint8_t>& response) {
            return handleFrame(request, response);
        });

    if (!channel_->start(err)) {
        err = "transport start failed: " + err;
        return false;
    }
    return true;
}

bool Application::handleFrame(const std::vector<std::uint8_t>& request,
                              std::vector<std::uint8_t>& response) {
    protocol::Frame requestFrame;
    std::string err;
    if (!protocol::decode(request, requestFrame, err)) {
        GZ_WARN("dropping malformed frame: %s (data=%s)", err.c_str(),
                hexDump(request.data(), request.size(), 32).c_str());
        return false;
    }

    protocol::Frame responseFrame;
    if (!dispatcher_->dispatch(requestFrame, responseFrame, err)) {
        GZ_WARN("dropping unsupported frame: %s", err.c_str());
        return false;
    }

    auto data = protocol::encode(responseFrame, crcEnabled_);
    if (data.empty()) {
        GZ_ERROR("failed to encode response for command %u",
                 static_cast<unsigned>(requestFrame.command));
        return false;
    }
    response = std::move(data);
    GZ_DEBUG("cmd=%s seq=%u status=%u response=%llu bytes",
             protocol::commandName(static_cast<protocol::Command>(requestFrame.command)),
             requestFrame.seq, responseFrame.status, static_cast<unsigned long long>(response.size()));
    return true;
}

int Application::run(const std::function<bool()>& shouldStop) {
    if (!channel_) {
        GZ_ERROR("application is not initialized");
        return 1;
    }

    GZ_INFO("entering main loop");
    while (!shouldStop()) {
        const int rc = channel_->runOnce(200);
        if (rc < 0) {
            GZ_ERROR("transport link failed, exiting");
            channel_->stop();
            return 1;
        }
    }
    channel_->stop();
    GZ_INFO("stopped");
    return 0;
}

}  // namespace gzapp
