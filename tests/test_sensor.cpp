#include "test_framework.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "gzapp/config.h"
#include "gzapp/sensor.h"

namespace {

const char* kSensorConfig = R"(
[sensor]
backend = mock
device = mock0
address = 0x36
reg_width = 2
data_width = 2
data_endian = big
stream_reg = 0x0100
stream_on = 1
stream_off = 0
trigger_reg = 0x0101
trigger_value = 1

[sensor.init]
w = 0x0100 0x0001
delay = 0

[param.0x0002]
reg = 0x0200
width = 2
mul = 2
div = 1
min = 0
max = 1000
default = 100
)";

struct Loaded {
    gzapp::SensorSettings settings;
    std::vector<gzapp::SensorInitStep> init;
    std::map<std::uint32_t, gzapp::SensorParamDef> params;
    bool ok = false;
    std::string err;
};

Loaded load(const std::string& text) {
    Loaded result;
    gzapp::Config config;
    std::string err;
    if (!gzapp::Config::parseString(text, config, err)) {
        result.err = err;
        return result;
    }
    result.ok = gzapp::loadSensorConfig(config, result.settings, result.init, result.params,
                                        result.err);
    return result;
}

}  // namespace

TEST_CASE(sensor_load_config) {
    Loaded loaded = load(kSensorConfig);
    CHECK(loaded.ok);
    CHECK_STR_EQ(loaded.settings.backend, "mock");
    CHECK_STR_EQ(loaded.settings.device, "mock0");
    CHECK_EQ(loaded.settings.address, 0x36);
    CHECK_EQ(loaded.settings.regWidth, 2);
    CHECK_EQ(loaded.settings.dataWidth, 2);
    CHECK(loaded.settings.bigEndian);
    CHECK(loaded.settings.hasStream);
    CHECK_EQ(loaded.settings.streamReg, 0x0100);
    CHECK(loaded.settings.hasTrigger);
    CHECK_EQ(loaded.settings.triggerReg, 0x0101);

    CHECK_EQ(loaded.init.size(), 2);
    CHECK(loaded.init[0].op == gzapp::SensorInitStep::Op::Write);
    CHECK_EQ(loaded.init[0].reg, 0x0100);
    CHECK_EQ(loaded.init[1].op, gzapp::SensorInitStep::Op::Delay);

    CHECK_EQ(loaded.params.size(), 1);
    const auto& param = loaded.params.at(2);
    CHECK_EQ(param.reg, 0x0200);
    CHECK_EQ(param.dataWidth, 2);
    CHECK_EQ(param.mul, 2);
    CHECK_EQ(param.div, 1);
    CHECK_EQ(param.max, 1000);
}

TEST_CASE(sensor_initialize_and_access) {
    Loaded loaded = load(kSensorConfig);
    CHECK(loaded.ok);

    gzapp::MemoryI2cBus bus;
    gzapp::SensorController sensor(bus);
    std::string err;
    CHECK(sensor.configure(loaded.settings, loaded.init, loaded.params, err));
    CHECK(sensor.initialize(err));

    CHECK_EQ(bus.registers().at(0x0100), 1);
    CHECK(sensor.hasParam(2));
    CHECK(!sensor.hasParam(99));

    bus.poke(0x0200, 50);
    std::uint32_t value = 0;
    CHECK(sensor.getParam(2, value, err));
    CHECK_EQ(value, 25);

    std::uint32_t applied = 0;
    CHECK(sensor.setParam(2, 100, applied, err));
    CHECK_EQ(applied, 100);
    CHECK_EQ(bus.registers().at(0x0200), 200);

    CHECK(!sensor.setParam(2, 1001, applied, err));
    CHECK(err.find("outside") != std::string::npos);

    CHECK(sensor.setStreaming(false, err));
    CHECK_EQ(bus.registers().at(0x0100), 0);
    CHECK(sensor.setStreaming(true, err));
    CHECK_EQ(bus.registers().at(0x0100), 1);

    CHECK(sensor.softTrigger(err));
    CHECK_EQ(bus.registers().at(0x0101), 1);

    CHECK(sensor.getParam(99, value, err) == false);
}

TEST_CASE(sensor_poll_timeout) {
    const std::string text = R"(
[sensor]
backend = mock
device = mock0
address = 0x36
data_width = 1

[sensor.init]
poll = 0x0300 0xFF 0x01 10
)";
    Loaded loaded = load(text);
    CHECK(loaded.ok);

    gzapp::MemoryI2cBus bus;
    gzapp::SensorController sensor(bus);
    std::string err;
    CHECK(sensor.configure(loaded.settings, loaded.init, loaded.params, err));
    CHECK(!sensor.initialize(err));
    CHECK(err.find("timeout") != std::string::npos);
    CHECK(!sensor.initialized());
}

TEST_CASE(sensor_disabled) {
    const std::string text = R"(
[sensor]
enabled = false
)";
    Loaded loaded = load(text);
    CHECK(loaded.ok);
    CHECK(!loaded.settings.enabled);
    CHECK(loaded.init.empty());
    CHECK(loaded.params.empty());

    gzapp::MemoryI2cBus bus;
    gzapp::SensorController sensor(bus);
    std::string err;
    CHECK(sensor.configure(loaded.settings, loaded.init, loaded.params, err));
    CHECK(sensor.initialize(err));
    CHECK(!sensor.hasParam(2));
}

TEST_CASE(sensor_config_errors) {
    {
        Loaded loaded = load("[sensor]\ndata_width = 3\n");
        CHECK(!loaded.ok);
    }
    {
        Loaded loaded = load(
            "[sensor]\ndata_width = 1\n"
            "[sensor.init]\n"
            "explode = 1\n");
        CHECK(!loaded.ok);
    }
    {
        Loaded loaded = load(
            "[sensor]\ndata_width = 1\n"
            "[param.0x0002]\n"
            "width = 1\n");
        CHECK(!loaded.ok);
        CHECK(loaded.err.find("reg") != std::string::npos);
    }
    {
        Loaded loaded = load(
            "[sensor]\ndata_width = 1\n"
            "[param.0x0002]\n"
            "reg = 0x10\n"
            "width = 1\n"
            "[param.0x2]\n"
            "reg = 0x11\n"
            "width = 1\n");
        CHECK(!loaded.ok);
        CHECK(loaded.err.find("duplicate") != std::string::npos);
    }
    {
        Loaded loaded = load(
            "[sensor]\ndata_width = 1\n"
            "[param.0x0002]\n"
            "reg = 0x10\n"
            "width = 1\n"
            "min = 10\n"
            "max = 5\n");
        CHECK(!loaded.ok);
    }
}

TEST_CASE(sensor_apply_defaults) {
    const std::string text = R"(
[sensor]
backend = mock
device = mock0
address = 0x36
data_width = 2
apply_defaults = true

[param.0x0002]
reg = 0x0200
width = 2
mul = 2
div = 1
min = 0
max = 1000
default = 100
)";
    Loaded loaded = load(text);
    CHECK(loaded.ok);
    CHECK(loaded.settings.applyDefaults);

    gzapp::MemoryI2cBus bus;
    gzapp::SensorController sensor(bus);
    std::string err;
    CHECK(sensor.configure(loaded.settings, loaded.init, loaded.params, err));
    CHECK(sensor.initialize(err));
    CHECK_EQ(bus.registers().at(0x0200), 200);

    std::uint32_t value = 0;
    CHECK(sensor.getParam(2, value, err));
    CHECK_EQ(value, 100);
}
TEST_CASE(sensor_poll_success_with_mask) {
    const std::string text = R"(
[sensor]
backend = mock
device = mock0
address = 0x36
data_width = 1

[sensor.init]
poll = 0x0300 0x0F 0x01 100
)";
    Loaded loaded = load(text);
    CHECK(loaded.ok);

    gzapp::MemoryI2cBus bus;
    bus.poke(0x0300, 0xF1);
    gzapp::SensorController sensor(bus);
    std::string err;
    CHECK(sensor.configure(loaded.settings, loaded.init, loaded.params, err));
    CHECK(sensor.initialize(err));
}
TEST_CASE(sensor_three_byte_parameter) {
    const std::string text = R"(
[sensor]
backend = mock
device = mock0
address = 0x36
data_width = 1

[param.0x0002]
reg = 0x0200
width = 3
min = 0
max = 0xFFFFFF
)";
    Loaded loaded = load(text);
    CHECK(loaded.ok);
    CHECK_EQ(loaded.params.at(2).dataWidth, 3);

    gzapp::MemoryI2cBus bus;
    gzapp::SensorController sensor(bus);
    std::string err;
    CHECK(sensor.configure(loaded.settings, loaded.init, loaded.params, err));
    CHECK(sensor.initialize(err));

    std::uint32_t applied = 0;
    CHECK(sensor.setParam(2, 0x123456, applied, err));
    CHECK_EQ(applied, 0x123456);
    CHECK_EQ(bus.registers().at(0x0200), 0x123456);

    std::uint32_t value = 0;
    CHECK(sensor.getParam(2, value, err));
    CHECK_EQ(value, 0x123456);
}
TEST_CASE(sensor_register_width_validation) {
    {
        Loaded loaded = load(
            "[sensor]\nreg_width = 1\ndata_width = 1\n"
            "[param.0x0002]\nreg = 0x0100\nwidth = 1\n");
        CHECK(!loaded.ok);
    }
    {
        Loaded loaded = load(
            "[sensor]\nreg_width = 1\ndata_width = 1\n"
            "[sensor.init]\nw = 0x0100 0x00\n");
        CHECK(!loaded.ok);
    }
    {
        Loaded loaded = load(
            "[sensor]\nreg_width = 1\ndata_width = 1\nstream_reg = 0x0100\n");
        CHECK(!loaded.ok);
    }
}