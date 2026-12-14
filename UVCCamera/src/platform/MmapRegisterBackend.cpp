#include "platform/MmapRegisterBackend.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <limits>
#include <sys/mman.h>
#include <unistd.h>

namespace gzs
{
    namespace sys
    {
        size_t pageSize()
        {
            const long value = ::sysconf(_SC_PAGESIZE);
            return value > 0 ? static_cast<size_t>(value) : 4096;
        }

        bool MmapRegisterBackend::open(const std::string& device, uint64_t base,
                                       size_t size)
        {
            if (device.empty())
            {
                std::cout << "mmap device is empty" << std::endl;
                return false;
            }

            if (size == 0)
            {
                std::cout << "mmap size is zero" << std::endl;
                return false;
            }

            if (m_devMemFd >= 0)
            {
                close();
            }

            const size_t page = pageSize();
            if (size > std::numeric_limits<size_t>::max() - page)
            {
                std::cout << "mmap size is too large" << std::endl;
                return false;
            }

            const uint64_t alignedBase =
                base & ~(static_cast<uint64_t>(page) - 1);
            const size_t pageOffset = static_cast<size_t>(base - alignedBase);
            size_t mapLength = pageOffset + size;
            mapLength = (mapLength + page - 1) / page * page;

            int fd = -1;
            do
            {
                fd = ::open(device.c_str(), O_RDWR | O_SYNC | O_CLOEXEC);
            } while (fd < 0 && errno == EINTR);
            if (fd < 0)
            {
                std::cout << "open " << device
                          << "error:" << std::strerror(errno);
                return false;
            }

            void* mapped =
                ::mmap(nullptr, mapLength, PROT_READ | PROT_WRITE, MAP_SHARED,
                       fd, static_cast<off_t>(alignedBase));
            if (mapped == MAP_FAILED)
            {
                std::cout << "mmap " << device
                          << "error:" << std::strerror(errno);
                ::close(fd);
                return false;
            }

            m_devMemFd = fd;
            m_mmapAddr = static_cast<uint8_t*>(mapped);
            m_mmapLen = mapLength;
            return true;
        }

        void MmapRegisterBackend::close()
        {
            if (m_mmapAddr != nullptr)
            {
                ::munmap((void*)m_mmapAddr, m_mmapLen);
                m_mmapAddr = nullptr;
            }
            if (m_devMemFd >= 0)
            {
                ::close(m_devMemFd);
                m_devMemFd = -1;
            }
            m_mmapLen = 0;
            m_pageOffset = 0;
            m_mmapSize = 0;
        }

        bool MmapRegisterBackend::isOpen() const
        {
            return m_mmapAddr != nullptr;
        }

        std::uint32_t MmapRegisterBackend::size() const { return m_mmapSize; }

        volatile uint8_t* MmapRegisterBackend::pointer(uint32_t offset,
                                                       uint8_t width) const
        {
            std::string err;

            if (m_mmapAddr == nullptr)
            {
                err = "mmap backend is not open";
                return nullptr;
            }
            if (width != 1 && width != 2 && width != 4)
            {
                err = "invalid register width";
                return nullptr;
            }
            if (offset > m_mmapSize || width > m_mmapSize - offset)
            {
                err = "register access out of mapped range";
                return nullptr;
            }
            if (offset % width != 0)
            {
                err = "unaligned register access";
                return nullptr;
            }
            volatile uint8_t* result = m_mmapAddr + m_pageOffset + offset;
            if (reinterpret_cast<uintptr_t>(result) % width != 0)
            {
                err = "mapped base is not aligned for this register width";
                return nullptr;
            }
            return result;
        }

        bool MmapRegisterBackend::read(uint32_t offset, uint32_t& value,
                                       uint8_t width)
        {
            std::string err;

            auto addr = pointer(offset, width);
            if (addr == nullptr)
            {
                return false;
            }

            std::atomic_thread_fence(std::memory_order_seq_cst);
            switch (width)
            {
            case 1:
                value = *reinterpret_cast<volatile uint8_t*>(addr);
                break;
            case 2:
                value = *reinterpret_cast<volatile uint16_t*>(addr);
                break;
            case 4:
                value = *reinterpret_cast<volatile uint32_t*>(addr);
                break;
            default:
                err = "invalid register width";
                return false;
            }
            std::atomic_thread_fence(std::memory_order_seq_cst);
            return true;
        }

        bool MmapRegisterBackend::write(uint32_t offset, uint32_t value,
                                        uint8_t width)
        {
            std::string err;

            auto addr = pointer(offset, width);
            if (addr == nullptr)
            {
                return false;
            }

            std::atomic_thread_fence(std::memory_order_seq_cst);
            switch (width)
            {
            case 1:
                *reinterpret_cast<volatile uint8_t*>(addr) =
                    static_cast<uint8_t>(value);
                break;
            case 2:
                *reinterpret_cast<volatile uint16_t*>(addr) =
                    static_cast<uint16_t>(value);
                break;
            case 4:
                *reinterpret_cast<volatile uint32_t*>(addr) = value;
                break;
            default:
                err = "invalid register width";
                return false;
            }
            std::atomic_thread_fence(std::memory_order_seq_cst);
            return true;
        }

        bool MmapRegisterBackend::readBytes(uint32_t offset, uint8_t* out,
                                            size_t length, uint8_t width)
        {
            std::string err;

            if (m_mmapAddr == nullptr)
            {
                err = "mmap backend is not open";
                return false;
            }
            if (offset > m_mmapSize || length > m_mmapSize - offset)
            {
                err = "raw read out of mapped range";
                return false;
            }

            const std::uintptr_t base =
                reinterpret_cast<uintptr_t>(m_mmapAddr) +
                static_cast<uintptr_t>(m_pageOffset);

            size_t position = 0;
            while (position < length)
            {
                const uint32_t address =
                    offset + static_cast<uint32_t>(position);
                const uintptr_t pointer = base + address;

                const size_t remaining = length - position;

                auto readOffset =
                    (uint32_t)pointer % width; // 读取时地址与寄存器位数之间的偏移
                if (readOffset == 0 && remaining >= width)
                {
                    uint32_t value = 0x00;
                    if (!read(address, value, width))
                    {
                        return false;
                    }

                    for (int i = 0; i < width; ++i)
                    {
                        out[position + static_cast<size_t>(i)] =
                            static_cast<uint8_t>((value >> (8 * i)) & 0xFF);
                    }
                    position += width;
                }
                else
                { // 保证读取时与寄存器位数对其
                    uint32_t value = 0x00;
                    if (!read(address - readOffset, value, width))
                    {
                        return false;
                    }

                    for (int i = 0; i < width - readOffset; ++i)
                    {
                        out[position + static_cast<size_t>(i)] =
                            static_cast<uint8_t>(
                                (value >> (8 * (i + readOffset))) & 0xFF);
                    }

                    position +=
                        readOffset == 0 ? remaining : width - readOffset;
                }
            }
            return true;
        }

        bool MmapRegisterBackend::writeBytes(uint32_t offset,
                                             const uint8_t* data, size_t length,
                                             uint8_t width)
        {
            if (m_mmapLen <= offset + length || m_mmapAddr == nullptr)
            {
                return false;
            }

            const std::uintptr_t base =
                reinterpret_cast<std::uintptr_t>(m_mmapAddr) +
                static_cast<std::uintptr_t>(m_pageOffset);

            // 写入
            size_t position = 0;
            while (position < length)
            {
                const uint32_t address =
                    offset + static_cast<uint32_t>(position);
                const uintptr_t pointer = base + address;

                const size_t remaining = length - position;

                auto writeOffset =
                    pointer % width; // 读取时地址与寄存器位数之间的偏移

                if (writeOffset == 0)
                {
                    if (remaining >= width)
                    {
                        uint32_t value = 0x00;
                        if (!write(address, value, width))
                        {
                            return false;
                        }
                        position += width;
                    }
                    else
                    { // 数据后段不足寄存器位数的数据
                        uint32_t value = 0x00;
                        if (!read(address, value, width))
                        {
                            return false;
                        }

                        for (int i = 0; i < remaining; ++i)
                        {
                            value |= data[position + i] << 8 * (remaining - i);
                        }

                        if (!write(address, value, width))
                        {
                            return false;
                        }

                        position += remaining;
                    }
                }
                else
                { // 数据前段不足寄存器位数的数据
                    uint32_t value = 0x00;
                    if (!read(address - writeOffset, value, width))
                    {
                        return false;
                    }

                    for (int i = 0; i < width - writeOffset; ++i)
                    {
                        value |= data[position + i]
                                 << 8 * (width - writeOffset - i);
                    }

                    if (!write(address - writeOffset, value, width))
                    {
                        return false;
                    }

                    position += width - writeOffset;
                }
            }

            // 读取验证写入成功
            uint8_t* readData = new uint8_t[length];
            readBytes(offset, readData, length);
            bool res = true;
            for(int i = 0; i < length; ++i)
            {
                if(data[i] != readData[i])
                {
                    res = false;
                    break;
                }
            }

            delete[] readData;
            return true;
        }
    } // namespace app
} // namespace gzs