#include "serial_channel.h"

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <utility>

#include "gzapp/log.h"

namespace gzapp {
namespace {

bool baudToSpeed(int baud, speed_t& speed) {
    switch (baud) {
        case 9600: speed = B9600; return true;
        case 19200: speed = B19200; return true;
        case 38400: speed = B38400; return true;
        case 57600: speed = B57600; return true;
        case 115200: speed = B115200; return true;
        case 230400: speed = B230400; return true;
#ifdef B460800
        case 460800: speed = B460800; return true;
#endif
#ifdef B921600
        case 921600: speed = B921600; return true;
#endif
        default: return false;
    }
}

bool configurePort(int fd, int baud, std::string& err) {
    speed_t speed = B115200;
    if (!baudToSpeed(baud, speed)) {
        err = "unsupported baud rate: " + std::to_string(baud);
        return false;
    }

    termios tty{};
    if (::tcgetattr(fd, &tty) != 0) {
        err = std::string("tcgetattr: ") + std::strerror(errno);
        return false;
    }
    ::cfmakeraw(&tty);
    tty.c_cflag |= static_cast<tcflag_t>(CLOCAL | CREAD);
    tty.c_cflag &= static_cast<tcflag_t>(~CSIZE);
    tty.c_cflag |= CS8;
    tty.c_cflag &= static_cast<tcflag_t>(~(PARENB | CSTOPB | CRTSCTS));
    tty.c_iflag &= static_cast<tcflag_t>(~(IXON | IXOFF | IXANY));
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 0;
    ::cfsetispeed(&tty, speed);
    ::cfsetospeed(&tty, speed);
    if (::tcsetattr(fd, TCSANOW, &tty) != 0) {
        err = std::string("tcsetattr: ") + std::strerror(errno);
        return false;
    }
    return true;
}

}  // namespace

SerialFrameChannel::SerialFrameChannel(std::string device, int baud)
    : device_(std::move(device)), baud_(baud) {}

SerialFrameChannel::~SerialFrameChannel() {
    stop();
}

bool SerialFrameChannel::start(std::string& err) {
    stop();
    if (device_.empty()) {
        err = "serial device is empty";
        return false;
    }

    int fd = -1;
    do {
        fd = ::open(device_.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) {
        err = "open " + device_ + ": " + std::strerror(errno);
        return false;
    }
    if (!configurePort(fd, baud_, err)) {
        ::close(fd);
        return false;
    }

    fd_ = fd;
    decoder_.reset();
    GZ_INFO("serial link open %s at %d 8N1", device_.c_str(), baud_);
    return true;
}

void SerialFrameChannel::stop() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    decoder_.reset();
}

void SerialFrameChannel::setHandler(FrameHandler handler) {
    handler_ = std::move(handler);
}

int SerialFrameChannel::runOnce(int timeoutMs) {
    if (fd_ < 0) {
        return -1;
    }

    pollfd fd{};
    fd.fd = fd_;
    fd.events = POLLIN;
    const int rc = ::poll(&fd, 1, timeoutMs);
    if (rc < 0) {
        if (errno == EINTR) {
            return 0;
        }
        GZ_ERROR("serial poll failed: %s", std::strerror(errno));
        return -1;
    }
    if (rc == 0) {
        return 0;
    }
    if ((fd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
        GZ_ERROR("serial link error (revents=0x%x)", fd.revents);
        return -1;
    }
    if ((fd.revents & POLLIN) == 0) {
        return 0;
    }

    std::uint8_t buffer[4096];
    std::size_t budget = 64 * 1024;
    for (;;) {
        const ssize_t received = ::read(fd_, buffer, sizeof(buffer));
        if (received > 0) {
            const std::size_t bytes = static_cast<std::size_t>(received);
            decoder_.feed(buffer, bytes);
            if (!processFrames()) {
                return -1;
            }
            if (bytes >= budget) {
                return 0;
            }
            budget -= bytes;
            continue;
        }
        if (received == 0) {
            return 0;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0;
        }
        GZ_ERROR("serial read failed: %s", std::strerror(errno));
        return -1;
    }
}

bool SerialFrameChannel::processFrames() {
    std::vector<std::uint8_t> frame;
    while (decoder_.next(frame)) {
        if (!handler_) {
            continue;
        }
        std::vector<std::uint8_t> response;
        if (!handler_(frame, response) || response.empty()) {
            continue;
        }
        if (!writeAll(response)) {
            GZ_ERROR("serial write failed");
            return false;
        }
    }
    return true;
}

bool SerialFrameChannel::writeAll(const std::vector<std::uint8_t>& data) {
    std::size_t sent = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);

    while (sent < data.size() && fd_ >= 0) {
        const ssize_t written = ::write(fd_, data.data() + sent, data.size() - sent);
        if (written > 0) {
            sent += static_cast<std::size_t>(written);
            continue;
        }
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            const auto remaining =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    deadline - std::chrono::steady_clock::now())
                    .count();
            if (remaining <= 0) {
                return false;
            }
            pollfd fd{};
            fd.fd = fd_;
            fd.events = POLLOUT;
            const int rc = ::poll(&fd, 1, static_cast<int>(remaining));
            if (rc < 0 && errno == EINTR) {
                continue;
            }
            if (rc <= 0) {
                return false;
            }
            continue;
        }
        return false;
    }
    return sent == data.size();
}

}  // namespace gzapp
