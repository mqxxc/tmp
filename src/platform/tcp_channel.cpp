#include "tcp_channel.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <utility>

#include "gzapp/log.h"

namespace gzapp {
namespace {

bool setNonBlocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        return false;
    }
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

}  // namespace

TcpFrameChannel::TcpFrameChannel(std::string bindAddress, std::uint16_t port)
    : bindAddress_(std::move(bindAddress)), port_(port) {}

TcpFrameChannel::~TcpFrameChannel() {
    stop();
}

bool TcpFrameChannel::start(std::string& err) {
    stop();

    if (port_ == 0) {
        err = "tcp port is zero";
        return false;
    }

    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        err = std::string("socket: ") + std::strerror(errno);
        return false;
    }

    int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    if (!setNonBlocking(fd)) {
        err = std::string("fcntl: ") + std::strerror(errno);
        ::close(fd);
        return false;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port_);
    if (bindAddress_.empty() || bindAddress_ == "*") {
        address.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (::inet_pton(AF_INET, bindAddress_.c_str(), &address.sin_addr) != 1) {
        err = "invalid bind address: " + bindAddress_;
        ::close(fd);
        return false;
    }

    if (::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        err = std::string("bind: ") + std::strerror(errno);
        ::close(fd);
        return false;
    }
    if (::listen(fd, 4) < 0) {
        err = std::string("listen: ") + std::strerror(errno);
        ::close(fd);
        return false;
    }

    listenFd_ = fd;
    GZ_INFO("tcp server listening on %s:%u", bindAddress_.empty() ? "*" : bindAddress_.c_str(),
            port_);
    return true;
}

void TcpFrameChannel::stop() {
    closeClient("shutdown");
    if (listenFd_ >= 0) {
        ::close(listenFd_);
        listenFd_ = -1;
    }
}

void TcpFrameChannel::setHandler(FrameHandler handler) {
    handler_ = std::move(handler);
}

int TcpFrameChannel::runOnce(int timeoutMs) {
    if (listenFd_ < 0) {
        return -1;
    }

    const int polledClient = clientFd_;
    pollfd fds[2]{};
    fds[0].fd = listenFd_;
    fds[0].events = POLLIN;
    nfds_t count = 1;
    if (polledClient >= 0) {
        fds[1].fd = polledClient;
        fds[1].events = POLLIN;
        count = 2;
    }

    const int rc = ::poll(fds, count, timeoutMs);
    if (rc < 0) {
        if (errno == EINTR) {
            return 0;
        }
        GZ_ERROR("poll failed: %s", std::strerror(errno));
        return -1;
    }
    if (rc == 0) {
        return 0;
    }

    if ((fds[0].revents & POLLIN) != 0) {
        if (!acceptClient()) {
            return -1;
        }
    }

    if (polledClient >= 0 && count == 2 && fds[1].revents != 0) {
        if (clientFd_ == polledClient) {
            readClient();
        }
    }
    return 0;
}

bool TcpFrameChannel::acceptClient() {
    for (;;) {
        sockaddr_in peer{};
        socklen_t peerLength = sizeof(peer);
        const int fd = ::accept(listenFd_, reinterpret_cast<sockaddr*>(&peer), &peerLength);
        if (fd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return true;
            }
            if (errno == EINTR) {
                continue;
            }
            GZ_ERROR("accept failed: %s", std::strerror(errno));
            return false;
        }

        if (clientFd_ >= 0) {
            GZ_WARN("rejecting extra control connection");
            ::close(fd);
            continue;
        }

        if (!setNonBlocking(fd)) {
            GZ_WARN("fcntl on client failed: %s", std::strerror(errno));
            ::close(fd);
            continue;
        }
        int one = 1;
        ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

        char ip[INET_ADDRSTRLEN] = {0};
        ::inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip));
        peer_ = std::string(ip) + ":" + std::to_string(ntohs(peer.sin_port));

        clientFd_ = fd;
        decoder_.reset();
        GZ_INFO("control client connected: %s", peer_.c_str());
        return true;
    }
}

void TcpFrameChannel::closeClient(const std::string& reason) {
    if (clientFd_ < 0) {
        return;
    }
    GZ_INFO("control client disconnected: %s (%s)", peer_.c_str(), reason.c_str());
    ::close(clientFd_);
    clientFd_ = -1;
    peer_.clear();
    decoder_.reset();
}

void TcpFrameChannel::readClient() {
    std::uint8_t buffer[4096];
    std::size_t budget = 64 * 1024;
    for (;;) {
        const ssize_t received = ::recv(clientFd_, buffer, sizeof(buffer), 0);
        if (received > 0) {
            const std::size_t bytes = static_cast<std::size_t>(received);
            decoder_.feed(buffer, bytes);
            processFrames();
            if (clientFd_ < 0) {
                return;
            }
            if (bytes >= budget) {
                return;
            }
            budget -= bytes;
            continue;
        }
        if (received == 0) {
            closeClient("peer closed");
            return;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return;
        }
        closeClient(std::strerror(errno));
        return;
    }
}

void TcpFrameChannel::processFrames() {
    std::vector<std::uint8_t> frame;
    while (clientFd_ >= 0 && decoder_.next(frame)) {
        if (!handler_) {
            continue;
        }
        std::vector<std::uint8_t> response;
        if (!handler_(frame, response) || response.empty()) {
            continue;
        }
        if (!sendAll(response)) {
            closeClient("send failed");
            return;
        }
    }
}

bool TcpFrameChannel::sendAll(const std::vector<std::uint8_t>& data) {
    std::size_t sent = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);

    while (sent < data.size()) {
        const ssize_t written =
            ::send(clientFd_, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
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
            fd.fd = clientFd_;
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
    return true;
}

}  // namespace gzapp
