#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "gzapp/config.h"

namespace gzapp {

// Register level I2C transfer.  Register addresses are transmitted most
// significant byte first; data byte order is selected per transfer.
class II2cBus {
public:
    virtual ~II2cBus() = default;

    virtual bool open(const std::string& device, std::uint16_t address, std::string& err) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;

    virtual bool read(std::uint16_t reg, std::uint8_t regWidth, std::uint8_t dataWidth,
                      bool bigEndian, std::uint32_t& value, std::string& err) = 0;
    virtual bool write(std::uint16_t reg, std::uint8_t regWidth, std::uint8_t dataWidth,
                       bool bigEndian, std::uint32_t value, std::string& err) = 0;
};

// RAM backed I2C bus used by unit tests and by [sensor] backend = mock.
class MemoryI2cBus : public II2cBus {
public:
    bool open(const std::string& device, std::uint16_t address, std::string& err) override;
    void close() override;
    bool isOpen() const override { return open_; }

    bool read(std::uint16_t reg, std::uint8_t regWidth, std::uint8_t dataWidth, bool bigEndian,
              std::uint32_t& value, std::string& err) override;
    bool write(std::uint16_t reg, std::uint8_t regWidth, std::uint8_t dataWidth, bool bigEndian,
               std::uint32_t value, std::string& err) override;

    void poke(std::uint16_t reg, std::uint32_t value) { registers_[reg] = value; }
    const std::map<std::uint16_t, std::uint32_t>& registers() const { return registers_; }
    std::uint64_t writeCount() const { return writeCount_; }

private:
    bool open_ = false;
    std::uint16_t address_ = 0;
    std::map<std::uint16_t, std::uint32_t> registers_;
    std::uint64_t writeCount_ = 0;
};

struct SensorSettings {
    bool enabled = true;
    bool required = true;
    bool applyDefaults = false;
    std::string backend = "i2c";
    std::string device = "/dev/i2c-1";
    std::uint16_t address = 0x36;
    std::uint8_t regWidth = 2;
    std::uint8_t dataWidth = 1;
    bool bigEndian = true;

    bool hasStream = false;
    std::uint16_t streamReg = 0;
    std::uint32_t streamOn = 1;
    std::uint32_t streamOff = 0;

    bool hasTrigger = false;
    std::uint16_t triggerReg = 0;
    std::uint32_t triggerValue = 1;
};

struct SensorParamDef {
    std::uint32_t id = 0;
    std::uint16_t reg = 0;
    std::uint8_t regWidth = 2;
    std::uint8_t dataWidth = 1;
    bool bigEndian = true;
    std::uint32_t mul = 1;  // raw = physical * mul / div
    std::uint32_t div = 1;  // physical = raw * div / mul
    std::int64_t min = 0;
    std::int64_t max = 0xFFFFFFFFLL;
    std::int64_t defaultPhysical = 0;
};

struct SensorInitStep {
    enum class Op { Write, Delay, Poll };
    Op op = Op::Write;
    std::uint16_t reg = 0;
    std::uint32_t value = 0;
    std::uint32_t mask = 0xFFFFFFFFu;
    int delayMs = 0;
    int timeoutMs = 0;
};

// Loads [sensor], [sensor.init] and [param.*] sections.
bool loadSensorConfig(const Config& config, SensorSettings& settings,
                      std::vector<SensorInitStep>& init,
                      std::map<std::uint32_t, SensorParamDef>& params, std::string& err);

class SensorController {
public:
    explicit SensorController(II2cBus& bus);

    bool configure(const SensorSettings& settings, std::vector<SensorInitStep> init,
                   std::map<std::uint32_t, SensorParamDef> params, std::string& err);

    // Opens the bus and runs the init sequence.
    bool initialize(std::string& err);

    bool initialized() const { return initialized_; }
    bool hasParam(std::uint32_t id) const;
    const SensorParamDef* paramDef(std::uint32_t id) const;
    bool getParam(std::uint32_t id, std::uint32_t& value, std::string& err);
    bool setParam(std::uint32_t id, std::uint32_t value, std::uint32_t& applied, std::string& err);

    bool setStreaming(bool on, std::string& err);
    bool softTrigger(std::string& err);

    const SensorSettings& settings() const { return settings_; }

private:
    bool writeRaw(const SensorParamDef& param, std::uint32_t raw, std::string& err);
    bool readRaw(const SensorParamDef& param, std::uint32_t& raw, std::string& err);

    II2cBus* bus_;
    SensorSettings settings_;
    std::vector<SensorInitStep> init_;
    std::map<std::uint32_t, SensorParamDef> params_;
    bool initialized_ = false;
};

}  // namespace gzapp
