#include "gzapp/register.h"

#include <cstring>

namespace gzapp {
namespace {

bool validWidth(std::uint8_t width) {
    return width == 1 || width == 2 || width == 4;
}

bool checkRange(std::uint32_t offset, std::uint8_t width, std::uint32_t size, std::string& err) {
    if (!validWidth(width)) {
        err = "invalid register width: " + std::to_string(width);
        return false;
    }
    if (offset > size || width > size - offset) {
        err = "register access out of range: offset=" + std::to_string(offset) +
              " width=" + std::to_string(width) + " size=" + std::to_string(size);
        return false;
    }
    return true;
}

}  // namespace

std::uint32_t widthMask(std::uint8_t width) {
    switch (width) {
        case 1: return 0xFFu;
        case 2: return 0xFFFFu;
        case 3: return 0xFFFFFFu;
        case 4: return 0xFFFFFFFFu;
        default: return 0;
    }
}

bool IRegisterBackend::readBytes(std::uint32_t offset, std::uint8_t* out, std::size_t length,
                                 std::string& err) {
    for (std::size_t i = 0; i < length; ++i) {
        std::uint32_t value = 0;
        if (!read(offset + static_cast<std::uint32_t>(i), 1, value, err)) {
            return false;
        }
        out[i] = static_cast<std::uint8_t>(value & 0xFF);
    }
    return true;
}

bool IRegisterBackend::writeBytes(std::uint32_t offset, const std::uint8_t* data,
                                  std::size_t length, std::string& err) {
    for (std::size_t i = 0; i < length; ++i) {
        if (!write(offset + static_cast<std::uint32_t>(i), 1, data[i], err)) {
            return false;
        }
    }
    return true;
}

MemoryRegisterBackend::MemoryRegisterBackend(std::uint32_t size, std::uint8_t fill)
    : memory_(size, fill) {}

bool MemoryRegisterBackend::read(std::uint32_t offset, std::uint8_t width, std::uint32_t& value,
                                 std::string& err) {
    if (!checkRange(offset, width, size(), err)) {
        return false;
    }
    std::uint32_t result = 0;
    for (std::uint8_t i = 0; i < width; ++i) {
        result |= static_cast<std::uint32_t>(memory_[offset + i]) << (8 * i);
    }
    value = result;
    return true;
}

bool MemoryRegisterBackend::write(std::uint32_t offset, std::uint8_t width, std::uint32_t value,
                                  std::string& err) {
    if (!checkRange(offset, width, size(), err)) {
        return false;
    }
    if ((value & ~widthMask(width)) != 0) {
        err = "value does not fit register width";
        return false;
    }
    for (std::uint8_t i = 0; i < width; ++i) {
        memory_[offset + i] = static_cast<std::uint8_t>((value >> (8 * i)) & 0xFF);
    }
    return true;
}

bool MemoryRegisterBackend::readBytes(std::uint32_t offset, std::uint8_t* out, std::size_t length,
                                      std::string& err) {
    if (offset > size() || length > size() - offset) {
        err = "raw read out of range";
        return false;
    }
    std::memcpy(out, memory_.data() + offset, length);
    return true;
}

bool MemoryRegisterBackend::writeBytes(std::uint32_t offset, const std::uint8_t* data,
                                       std::size_t length, std::string& err) {
    if (offset > size() || length > size() - offset) {
        err = "raw write out of range";
        return false;
    }
    std::memcpy(memory_.data() + offset, data, length);
    return true;
}

RegisterMap::RegisterMap(IRegisterBackend& backend) : backend_(&backend) {}

bool RegisterMap::add(const RegisterDef& def, std::string& err) {
    if (def.name.empty()) {
        err = "register name is empty";
        return false;
    }
    if (definitions_.find(def.name) != definitions_.end()) {
        err = "duplicate register name: " + def.name;
        return false;
    }
    if (!validWidth(def.width)) {
        err = "register " + def.name + ": width must be 1, 2 or 4 bytes";
        return false;
    }
    if (def.offset % def.width != 0) {
        err = "register " + def.name + ": offset is not aligned to its width";
        return false;
    }
    if (def.offset > backend_->size() || def.width > backend_->size() - def.offset) {
        err = "register " + def.name + ": outside mapped region";
        return false;
    }
    definitions_.emplace(def.name, def);
    return true;
}

bool RegisterMap::has(const std::string& name) const {
    return definitions_.find(name) != definitions_.end();
}

const RegisterDef* RegisterMap::find(const std::string& name) const {
    const auto it = definitions_.find(name);
    return it == definitions_.end() ? nullptr : &it->second;
}

std::vector<RegisterDef> RegisterMap::definitions() const {
    std::vector<RegisterDef> out;
    out.reserve(definitions_.size());
    for (const auto& item : definitions_) {
        out.push_back(item.second);
    }
    return out;
}

bool RegisterMap::read(const std::string& name, std::uint32_t& value, std::string& err) {
    const auto it = definitions_.find(name);
    if (it == definitions_.end()) {
        err = "unknown register: " + name;
        return false;
    }
    return backend_->read(it->second.offset, it->second.width, value, err);
}

bool RegisterMap::write(const std::string& name, std::uint32_t value, std::string& err) {
    const auto it = definitions_.find(name);
    if (it == definitions_.end()) {
        err = "unknown register: " + name;
        return false;
    }
    if (!it->second.writable) {
        err = "register is read-only: " + name;
        return false;
    }
    if ((value & ~widthMask(it->second.width)) != 0) {
        err = "value does not fit register width: " + name;
        return false;
    }
    return backend_->write(it->second.offset, it->second.width, value, err);
}

bool BackendRawRegisterAccess::read(std::uint32_t offset, std::uint32_t length,
                                    std::vector<std::uint8_t>& out, std::string& err) {
    if (length == 0) {
        err = "raw read length is zero";
        return false;
    }
    out.resize(length);
    return backend_->readBytes(offset, out.data(), length, err);
}

bool BackendRawRegisterAccess::write(std::uint32_t offset, const std::vector<std::uint8_t>& data,
                                     std::string& err) {
    if (data.empty()) {
        err = "raw write length is zero";
        return false;
    }
    return backend_->writeBytes(offset, data.data(), data.size(), err);
}

}  // namespace gzapp
