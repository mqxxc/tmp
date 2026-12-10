#include "i2c_bus.h"

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "gzapp/log.h"

namespace gzapp {
namespace {

std::string errorText(const std::string& what) {
    return what + ": " + std::strerror(errno);
}

bool validDataWidth(std::uint8_t width) {
    return width >= 1 && width <= 4;
}

}  // namespace

LinuxI2cBus::~LinuxI2cBus() {
    close();
}

bool LinuxI2cBus::open(const std::string& device, std::uint16_t address, std::string& err) {
    close();
    if (device.empty()) {
        err = "i2c device is empty";
        return false;
    }
    if (address > 0x7F) {
        err = "invalid 7-bit i2c address";
        return false;
    }

    int fd = -1;
    do {
        fd = ::open(device.c_str(), O_RDWR | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) {
        err = errorText("open " + device);
        return false;
    }

    fd_ = fd;
    address_ = address;
    GZ_INFO("i2c open %s address=0x%02x", device.c_str(), address);
    return true;
}

void LinuxI2cBus::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

bool LinuxI2cBus::transfer(i2c_msg* messages, int count, std::string& err) {
    if (fd_ < 0) {
        err = "i2c bus is not open";
        return false;
    }

    i2c_rdwr_ioctl_data transferData{};
    transferData.msgs = messages;
    transferData.nmsgs = static_cast<std::uint32_t>(count);

    for (int attempt = 0; attempt < 3; ++attempt) {
        const int rc = ::ioctl(fd_, I2C_RDWR, &transferData);
        if (rc >= 0) {
            return true;
        }
        if (errno == EINTR) {
            continue;
        }
        err = errorText("I2C_RDWR");
        return false;
    }
    err = "I2C_RDWR interrupted";
    return false;
}

bool LinuxI2cBus::read(std::uint16_t reg, std::uint8_t regWidth, std::uint8_t dataWidth,
                       bool bigEndian, std::uint32_t& value, std::string& err) {
    if ((regWidth != 1 && regWidth != 2) || !validDataWidth(dataWidth)) {
        err = "invalid i2c register/data width";
        return false;
    }
    if (regWidth == 1 && reg > 0xFF) {
        err = "register address does not fit 1-byte reg_width";
        return false;
    }

    std::uint8_t regBuf[2] = {0, 0};
    if (regWidth == 2) {
        regBuf[0] = static_cast<std::uint8_t>(reg >> 8);
        regBuf[1] = static_cast<std::uint8_t>(reg & 0xFF);
    } else {
        regBuf[0] = static_cast<std::uint8_t>(reg & 0xFF);
    }

    std::uint8_t dataBuf[4] = {0, 0, 0, 0};
    i2c_msg messages[2]{};
    messages[0].addr = address_;
    messages[0].flags = 0;
    messages[0].len = regWidth;
    messages[0].buf = regBuf;
    messages[1].addr = address_;
    messages[1].flags = I2C_M_RD;
    messages[1].len = dataWidth;
    messages[1].buf = dataBuf;

    if (!transfer(messages, 2, err)) {
        return false;
    }

    std::uint32_t result = 0;
    for (std::uint8_t i = 0; i < dataWidth; ++i) {
        const std::uint8_t byte = bigEndian ? dataBuf[dataWidth - 1 - i] : dataBuf[i];
        result |= static_cast<std::uint32_t>(byte) << (8 * i);
    }
    value = result;
    GZ_DEBUG("i2c rd reg=0x%04x -> 0x%x", reg, static_cast<unsigned>(value));
    return true;
}

bool LinuxI2cBus::write(std::uint16_t reg, std::uint8_t regWidth, std::uint8_t dataWidth,
                        bool bigEndian, std::uint32_t value, std::string& err) {
    if ((regWidth != 1 && regWidth != 2) || !validDataWidth(dataWidth)) {
        err = "invalid i2c register/data width";
        return false;
    }
    if (regWidth == 1 && reg > 0xFF) {
        err = "register address does not fit 1-byte reg_width";
        return false;
    }

    std::uint8_t buffer[6] = {0, 0, 0, 0, 0, 0};
    if (regWidth == 2) {
        buffer[0] = static_cast<std::uint8_t>(reg >> 8);
        buffer[1] = static_cast<std::uint8_t>(reg & 0xFF);
    } else {
        buffer[0] = static_cast<std::uint8_t>(reg & 0xFF);
    }

    for (std::uint8_t i = 0; i < dataWidth; ++i) {
        const std::uint8_t byte =
            bigEndian ? static_cast<std::uint8_t>((value >> (8 * (dataWidth - 1 - i))) & 0xFF)
                      : static_cast<std::uint8_t>((value >> (8 * i)) & 0xFF);
        buffer[regWidth + i] = byte;
    }

    i2c_msg message{};
    message.addr = address_;
    message.flags = 0;
    message.len = static_cast<std::uint16_t>(regWidth + dataWidth);
    message.buf = buffer;

    if (!transfer(&message, 1, err)) {
        return false;
    }
    GZ_DEBUG("i2c wr reg=0x%04x <- 0x%x", reg, static_cast<unsigned>(value));
    return true;
}

}  // namespace gzapp
