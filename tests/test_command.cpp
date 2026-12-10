#include "test_framework.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "gzapp/command.h"
#include "gzapp/register.h"
#include "gzapp/sensor.h"
#include "gzapp/service.h"

namespace {

struct Fixture {
    gzapp::MemoryRegisterBackend registers{256, 0};
    gzapp::RegisterMap map{registers};
    gzapp::MemoryI2cBus bus;
    gzapp::SensorController sensor{bus};
    gzapp::BackendRawRegisterAccess raw{registers};
    gzapp::ParameterService parameters{&sensor, &map};
    gzapp::BehaviorService behaviors{&sensor, &map};
    gzapp::CommandDispatcher dispatcher{parameters, behaviors, &raw, true};
    std::string err;
    bool ok = true;

    Fixture() {
        ok = ok && map.add({"STREAM_EN", 0x00, 4, true}, err);
        ok = ok && map.add({"FRAME_RATE", 0x08, 4, true}, err);

        gzapp::SensorSettings settings;
        settings.backend = "mock";
        settings.device = "mock0";
        settings.address = 0x36;
        settings.regWidth = 2;
        settings.dataWidth = 2;
        settings.bigEndian = true;

        std::map<std::uint32_t, gzapp::SensorParamDef> params;
        gzapp::SensorParamDef param;
        param.id = 2;
        param.reg = 0x0200;
        param.regWidth = 2;
        param.dataWidth = 2;
        param.bigEndian = true;
        param.mul = 2;
        param.div = 1;
        param.min = 0;
        param.max = 1000;
        params.emplace(param.id, param);

        ok = ok && sensor.configure(settings, {}, params, err);
        ok = ok && sensor.initialize(err);
        ok = ok && parameters.addFpgaParam(3, "FRAME_RATE", 100, 1, 1, 1000, err);
        ok = ok && behaviors.setStreamRegister("STREAM_EN", err);
    }
};

bool run(gzapp::CommandDispatcher& dispatcher, std::uint32_t command,
         const std::vector<gzapp::protocol::Tlv>& tlvs, gzapp::protocol::Frame& response,
         std::string& err) {
    gzapp::protocol::Frame request;
    request.type = gzapp::protocol::MsgType::Request;
    request.command = command;
    request.seq = 0x55AA;
    request.tlvs = tlvs;
    return dispatcher.dispatch(request, response, err);
}

std::uint32_t valueOf(const gzapp::protocol::Tlv& tlv) {
    std::uint32_t value = 0;
    gzapp::protocol::valueToU32(tlv.value, value);
    return value;
}

}  // namespace

TEST_CASE(command_get_sensor_parameter) {
    Fixture fixture;
    CHECK(fixture.ok);
    if (!fixture.ok) {
        return;
    }

    fixture.bus.poke(0x0200, 50);
    gzapp::protocol::Frame response;
    std::string err;
    CHECK(run(fixture.dispatcher, 0x0002, {{0x0002, {}}}, response, err));
    CHECK_EQ(response.type, gzapp::protocol::MsgType::Response);
    CHECK_EQ(response.seq, 0x55AA);
    CHECK_EQ(response.status, 0);
    CHECK_EQ(response.tlvs.size(), 1);
    CHECK_EQ(valueOf(response.tlvs[0]), 25);
}

TEST_CASE(command_set_sensor_parameter) {
    Fixture fixture;
    CHECK(fixture.ok);
    if (!fixture.ok) {
        return;
    }

    gzapp::protocol::Frame response;
    std::string err;
    CHECK(run(fixture.dispatcher, 0x0001, {{0x0002, gzapp::protocol::u32Value(100)}}, response,
              err));
    CHECK_EQ(response.status, 0);
    CHECK_EQ(valueOf(response.tlvs.at(0)), 100);
    CHECK_EQ(fixture.bus.registers().at(0x0200), 200);
}

TEST_CASE(command_fpga_parameter_roundtrip) {
    Fixture fixture;
    CHECK(fixture.ok);
    if (!fixture.ok) {
        return;
    }

    gzapp::protocol::Frame response;
    std::string err;

    CHECK(run(fixture.dispatcher, 0x0001, {{0x0003, gzapp::protocol::u32Value(60)}}, response,
              err));
    CHECK_EQ(response.status, 0);
    CHECK_EQ(valueOf(response.tlvs.at(0)), 60);

    std::uint32_t raw = 0;
    CHECK(fixture.map.read("FRAME_RATE", raw, err));
    CHECK_EQ(raw, 6000);

    CHECK(run(fixture.dispatcher, 0x0002, {{0x0003, {}}}, response, err));
    CHECK_EQ(response.status, 0);
    CHECK_EQ(valueOf(response.tlvs.at(0)), 60);
}

TEST_CASE(command_behavior_stream) {
    Fixture fixture;
    CHECK(fixture.ok);
    if (!fixture.ok) {
        return;
    }

    gzapp::protocol::Frame response;
    std::string err;
    CHECK(run(fixture.dispatcher, 0x0003, {{0x0001, gzapp::protocol::u32Value(1)}}, response,
              err));
    CHECK_EQ(response.status, 0);
    CHECK_EQ(valueOf(response.tlvs.at(0)), 1);

    std::uint32_t raw = 0;
    CHECK(fixture.map.read("STREAM_EN", raw, err));
    CHECK_EQ(raw, 1);
}

TEST_CASE(command_errors) {
    Fixture fixture;
    CHECK(fixture.ok);
    if (!fixture.ok) {
        return;
    }

    gzapp::protocol::Frame response;
    std::string err;

    CHECK(run(fixture.dispatcher, 0x0002, {{0x0099, {}}}, response, err));
    CHECK_EQ(response.status, 2);
    CHECK(response.tlvs.empty());

    CHECK(run(fixture.dispatcher, 0x0001, {{0x0002, gzapp::protocol::u32Value(5000)}}, response,
              err));
    CHECK_EQ(response.status, 3);

    CHECK(run(fixture.dispatcher, 0x0003, {{0x0099, {}}}, response, err));
    CHECK_EQ(response.status, 2);

    CHECK(run(fixture.dispatcher, 0x0099, {}, response, err));
    CHECK_EQ(response.status, 2);

    gzapp::protocol::Frame notRequest;
    notRequest.type = gzapp::protocol::MsgType::Response;
    CHECK(!fixture.dispatcher.dispatch(notRequest, response, err));
}

TEST_CASE(command_raw_registers) {
    Fixture fixture;
    CHECK(fixture.ok);
    if (!fixture.ok) {
        return;
    }

    gzapp::protocol::Frame response;
    std::string err;

    const std::vector<std::uint8_t> payload = {0x11, 0x22, 0x33, 0x44};
    CHECK(run(fixture.dispatcher, 0x0005, {{0x0020, payload}}, response, err));
    CHECK_EQ(response.status, 0);
    CHECK_EQ(response.tlvs.size(), 1);
    CHECK(response.tlvs[0].value == payload);

    CHECK(run(fixture.dispatcher, 0x0004, {{0x0020, gzapp::protocol::u32Value(4)}}, response,
              err));
    CHECK_EQ(response.status, 0);
    CHECK(response.tlvs[0].value == payload);
}

TEST_CASE(command_raw_registers_disabled) {
    Fixture fixture;
    CHECK(fixture.ok);
    if (!fixture.ok) {
        return;
    }

    gzapp::CommandDispatcher disabled(fixture.parameters, fixture.behaviors, nullptr, false);
    gzapp::protocol::Frame response;
    std::string err;
    CHECK(run(disabled, 0x0004, {{0x0020, gzapp::protocol::u32Value(4)}}, response, err));
    CHECK_EQ(response.status, 2);
}

TEST_CASE(command_wire_roundtrip) {
    Fixture fixture;
    CHECK(fixture.ok);
    if (!fixture.ok) {
        return;
    }

    fixture.bus.poke(0x0200, 50);

    gzapp::protocol::Frame request;
    request.type = gzapp::protocol::MsgType::Request;
    request.command = 0x0002;
    request.seq = 0x77;
    request.tlvs.push_back({0x0002, {}});

    const auto wire = gzapp::protocol::encode(request);
    CHECK(!wire.empty());

    gzapp::protocol::Frame decoded;
    std::string err;
    CHECK(gzapp::protocol::decode(wire, decoded, err));

    gzapp::protocol::Frame response;
    CHECK(fixture.dispatcher.dispatch(decoded, response, err));

    const auto responseWire = gzapp::protocol::encode(response);
    CHECK(!responseWire.empty());

    gzapp::protocol::Frame decodedResponse;
    CHECK(gzapp::protocol::decode(responseWire, decodedResponse, err));
    CHECK_EQ(decodedResponse.seq, 0x77);
    CHECK_EQ(decodedResponse.status, 0);
    CHECK_EQ(decodedResponse.tlvs.size(), 1);
    CHECK_EQ(valueOf(decodedResponse.tlvs[0]), 25);
}