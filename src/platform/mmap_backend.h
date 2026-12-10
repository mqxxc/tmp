#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "gzapp/register.h"

namespace gzapp {

// /dev/mem based memory mapped register backend.
//
// The mapped aperture starts at `base` and is `size` bytes long.  Offsets used
// by RegisterMap are relative to `base`.  Accesses are little endian.
class MmapRegisterBackend : public IRegisterBackend {
public:
    MmapRegisterBackend() = default;
    ~MmapRegisterBackend() override;

    MmapRegisterBackend(const MmapRegisterBackend&) = delete;
    MmapRegisterBackend& operator=(const MmapRegisterBackend&) = delete;

    bool open(const std::string& device, std::uint64_t base, std::size_t size,
              std::string& err);
    void close();

    std::uint32_t size() const override;
    bool read(std::uint32_t offset, std::uint8_t width, std::uint32_t& value,
              std::string& err) override;
    bool write(std::uint32_t offset, std::uint8_t width, std::uint32_t value,
               std::string& err) override;
    bool readBytes(std::uint32_t offset, std::uint8_t* out, std::size_t length,
                   std::string& err) override;
    bool writeBytes(std::uint32_t offset, const std::uint8_t* data, std::size_t length,
                    std::string& err) override;

    std::uint64_t base() const { return base_; }
    bool isOpen() const { return map_ != nullptr; }

private:
    std::uint8_t* pointer(std::uint32_t offset, std::uint8_t width, std::string& err) const;

    int fd_ = -1;
    std::uint8_t* map_ = nullptr;
    std::size_t mapLength_ = 0;
    std::size_t pageOffset_ = 0;
    std::uint64_t base_ = 0;
    std::size_t size_ = 0;
};

}  // namespace gzapp
