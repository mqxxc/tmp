#include "mmap_backend.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <limits>

#include "gzapp/log.h"

namespace gzapp {
namespace {

std::size_t pageSize() {
    const long value = ::sysconf(_SC_PAGESIZE);
    return value > 0 ? static_cast<std::size_t>(value) : 4096;
}

std::string errorText(const std::string& what) {
    return what + ": " + std::strerror(errno);
}

}  // namespace

MmapRegisterBackend::~MmapRegisterBackend() {
    close();
}

bool MmapRegisterBackend::open(const std::string& device, std::uint64_t base, std::size_t size,
                               std::string& err) {
    close();

    if (device.empty()) {
        err = "mmap device is empty";
        return false;
    }
    if (size == 0) {
        err = "mmap size is zero";
        return false;
    }

    const std::size_t page = pageSize();
    if (size > std::numeric_limits<std::size_t>::max() - page) {
        err = "mmap size is too large";
        return false;
    }

    const std::uint64_t alignedBase = base & ~(static_cast<std::uint64_t>(page) - 1);
    const std::size_t pageOffset = static_cast<std::size_t>(base - alignedBase);
    std::size_t mapLength = pageOffset + size;
    mapLength = (mapLength + page - 1) / page * page;

    int fd = -1;
    do {
        fd = ::open(device.c_str(), O_RDWR | O_SYNC | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) {
        err = errorText("open " + device);
        return false;
    }

    void* mapped = ::mmap(nullptr, mapLength, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
                          static_cast<off_t>(alignedBase));
    if (mapped == MAP_FAILED) {
        err = errorText("mmap " + device);
        ::close(fd);
        return false;
    }

    fd_ = fd;
    map_ = static_cast<std::uint8_t*>(mapped);
    mapLength_ = mapLength;
    pageOffset_ = pageOffset;
    base_ = base;
    size_ = size;

    GZ_INFO("mapped %s base=0x%llx size=0x%llx", device.c_str(),
            static_cast<unsigned long long>(base), static_cast<unsigned long long>(size));
    return true;
}

void MmapRegisterBackend::close() {
    if (map_ != nullptr) {
        ::munmap(map_, mapLength_);
        map_ = nullptr;
    }
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    mapLength_ = 0;
    pageOffset_ = 0;
    size_ = 0;
}

std::uint32_t MmapRegisterBackend::size() const {
    return static_cast<std::uint32_t>(size_);
}

std::uint8_t* MmapRegisterBackend::pointer(std::uint32_t offset, std::uint8_t width,
                                           std::string& err) const {
    if (map_ == nullptr) {
        err = "mmap backend is not open";
        return nullptr;
    }
    if (width != 1 && width != 2 && width != 4) {
        err = "invalid register width";
        return nullptr;
    }
    if (offset > size_ || width > size_ - offset) {
        err = "register access out of mapped range";
        return nullptr;
    }
    if (offset % width != 0) {
        err = "unaligned register access";
        return nullptr;
    }
    std::uint8_t* result = map_ + pageOffset_ + offset;
    if (reinterpret_cast<std::uintptr_t>(result) % width != 0) {
        err = "mapped base is not aligned for this register width";
        return nullptr;
    }
    return result;
}

bool MmapRegisterBackend::read(std::uint32_t offset, std::uint8_t width, std::uint32_t& value,
                               std::string& err) {
    std::uint8_t* p = pointer(offset, width, err);
    if (p == nullptr) {
        return false;
    }

    std::atomic_thread_fence(std::memory_order_seq_cst);
    switch (width) {
        case 1:
            value = *reinterpret_cast<volatile std::uint8_t*>(p);
            break;
        case 2:
            value = *reinterpret_cast<volatile std::uint16_t*>(p);
            break;
        case 4:
            value = *reinterpret_cast<volatile std::uint32_t*>(p);
            break;
        default:
            err = "invalid register width";
            return false;
    }
    std::atomic_thread_fence(std::memory_order_seq_cst);
    return true;
}

bool MmapRegisterBackend::write(std::uint32_t offset, std::uint8_t width, std::uint32_t value,
                                std::string& err) {
    std::uint8_t* p = pointer(offset, width, err);
    if (p == nullptr) {
        return false;
    }

    std::atomic_thread_fence(std::memory_order_seq_cst);
    switch (width) {
        case 1:
            *reinterpret_cast<volatile std::uint8_t*>(p) = static_cast<std::uint8_t>(value);
            break;
        case 2:
            *reinterpret_cast<volatile std::uint16_t*>(p) = static_cast<std::uint16_t>(value);
            break;
        case 4:
            *reinterpret_cast<volatile std::uint32_t*>(p) = value;
            break;
        default:
            err = "invalid register width";
            return false;
    }
    std::atomic_thread_fence(std::memory_order_seq_cst);
    return true;
}

bool MmapRegisterBackend::readBytes(std::uint32_t offset, std::uint8_t* out, std::size_t length,
                                    std::string& err) {
    if (map_ == nullptr) {
        err = "mmap backend is not open";
        return false;
    }
    if (offset > size_ || length > size_ - offset) {
        err = "raw read out of mapped range";
        return false;
    }

    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(map_) + static_cast<std::uintptr_t>(pageOffset_);
    std::size_t position = 0;
    while (position < length) {
        const std::uint32_t address = offset + static_cast<std::uint32_t>(position);
        const std::uintptr_t pointer = base + address;
        const std::size_t remaining = length - position;

        if (remaining >= 4 && pointer % 4 == 0) {
            std::uint32_t value = 0;
            if (!read(address, 4, value, err)) {
                return false;
            }
            for (int i = 0; i < 4; ++i) {
                out[position + static_cast<std::size_t>(i)] =
                    static_cast<std::uint8_t>((value >> (8 * i)) & 0xFF);
            }
            position += 4;
        } else if (remaining >= 2 && pointer % 2 == 0) {
            std::uint32_t value = 0;
            if (!read(address, 2, value, err)) {
                return false;
            }
            out[position] = static_cast<std::uint8_t>(value & 0xFF);
            out[position + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
            position += 2;
        } else {
            std::uint32_t value = 0;
            if (!read(address, 1, value, err)) {
                return false;
            }
            out[position] = static_cast<std::uint8_t>(value & 0xFF);
            position += 1;
        }
    }
    return true;
}

bool MmapRegisterBackend::writeBytes(std::uint32_t offset, const std::uint8_t* data,
                                     std::size_t length, std::string& err) {
    if (map_ == nullptr) {
        err = "mmap backend is not open";
        return false;
    }
    if (offset > size_ || length > size_ - offset) {
        err = "raw write out of mapped range";
        return false;
    }

    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(map_) + static_cast<std::uintptr_t>(pageOffset_);
    std::size_t position = 0;
    while (position < length) {
        const std::uint32_t address = offset + static_cast<std::uint32_t>(position);
        const std::uintptr_t pointer = base + address;
        const std::size_t remaining = length - position;

        if (remaining >= 4 && pointer % 4 == 0) {
            std::uint32_t value = 0;
            for (int i = 0; i < 4; ++i) {
                value |= static_cast<std::uint32_t>(data[position + static_cast<std::size_t>(i)])
                         << (8 * i);
            }
            if (!write(address, 4, value, err)) {
                return false;
            }
            position += 4;
        } else if (remaining >= 2 && pointer % 2 == 0) {
            const std::uint32_t value = static_cast<std::uint32_t>(data[position]) |
                                        (static_cast<std::uint32_t>(data[position + 1]) << 8);
            if (!write(address, 2, value, err)) {
                return false;
            }
            position += 2;
        } else {
            if (!write(address, 1, data[position], err)) {
                return false;
            }
            position += 1;
        }
    }
    return true;
}

}  // namespace gzapp
