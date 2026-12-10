#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "gzapp/protocol.h"
#include "gzapp/register.h"
#include "gzapp/sensor.h"

namespace gzapp {

// Routes protocol parameter IDs (GET/SET) to the image sensor or to FPGA
// registers, applying unit conversion and range checks.
class ParameterService {
public:
    ParameterService(SensorController* sensor, RegisterMap* registers);

    bool addFpgaParam(std::uint32_t id, const std::string& registerName, std::uint32_t mul,
                      std::uint32_t div, std::int64_t min, std::int64_t max, std::string& err);

    bool has(std::uint32_t id) const;

    protocol::Status get(std::uint32_t id, std::uint32_t& value, std::string& err);
    protocol::Status set(std::uint32_t id, std::uint32_t value, std::uint32_t& applied,
                         std::string& err);

private:
    struct FpgaRoute {
        std::string registerName;
        std::uint32_t mul = 1;
        std::uint32_t div = 1;
        std::int64_t min = 0;
        std::int64_t max = 0xFFFFFFFFLL;
    };

    SensorController* sensor_;
    RegisterMap* registers_;
    std::map<std::uint32_t, FpgaRoute> fpgaParams_;
};

// Executes protocol behavior IDs.
class BehaviorService {
public:
    BehaviorService(SensorController* sensor, RegisterMap* registers);

    // Optional register based implementations.  When unset, the sensor's own
    // stream/trigger register is used.
    bool setStreamRegister(const std::string& name, std::string& err);
    bool setTriggerRegister(const std::string& name, std::string& err);

    const std::string& streamRegister() const { return streamRegister_; }
    const std::string& triggerRegister() const { return triggerRegister_; }

    protocol::Status execute(std::uint32_t id, std::uint32_t value, std::uint32_t& result,
                             std::string& err);

private:
    SensorController* sensor_;
    RegisterMap* registers_;
    std::string streamRegister_;
    std::string triggerRegister_;
};

}  // namespace gzapp
