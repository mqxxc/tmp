#pragma once

#include <linux/i2c.h>

#include <cstdint>
#include <string>

#include "gzapp/sensor.h"

namespace gzapp {

// i2c-dev based register transport for image sensors.
class LinuxI2cBus : public II2cBus {
public:
    LinuxI2cBus() = default;
    ~LinuxI2cBus() override;

    LinuxI2cBus(const LinuxI2cBus&) = delete;
    LinuxI2cBus& operator=(const LinuxI2cBus&) = delete;

    bool open(const std::string& device, std::uint16_t address, std::string& err) override;
    void close() override;
    bool isOpen() const override { return fd_ >= 0; }

    bool read(std::uint16_t reg, std::uint8_t regWidth, std::uint8_t dataWidth, bool bigEndian,
              std::uint32_t& value, std::string& err) override;
    bool write(std::uint16_t reg, std::uint8_t regWidth, std::uint8_t dataWidth, bool bigEndian,
               std::uint32_t value, std::string& err) override;

private:
    bool transfer(i2c_msg* messages, int count, std::string& err);

    int fd_ = -1;
    std::uint16_t address_ = 0;
};

}  // namespace gzapp
