#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gzapp {

// Byte addressable register file backend.  Offsets are relative to the start
// of the mapped region (FPGA base address).  Accesses are little endian,
// matching ARM/AArch64 memory mapped peripherals.
class IRegisterBackend {
public:
    virtual ~IRegisterBackend() = default;

    virtual std::uint32_t size() const = 0;
    virtual bool read(std::uint32_t offset, std::uint8_t width, std::uint32_t& value,
                      std::string& err) = 0;
    virtual bool write(std::uint32_t offset, std::uint8_t width, std::uint32_t value,
                       std::string& err) = 0;

    virtual bool readBytes(std::uint32_t offset, std::uint8_t* out, std::size_t length,
                           std::string& err);
    virtual bool writeBytes(std::uint32_t offset, const std::uint8_t* data, std::size_t length,
                            std::string& err);
};

// RAM backed register file, used by unit tests and by the mock configuration.
class MemoryRegisterBackend : public IRegisterBackend {
public:
    explicit MemoryRegisterBackend(std::uint32_t size, std::uint8_t fill = 0);

    std::uint32_t size() const override { return static_cast<std::uint32_t>(memory_.size()); }
    bool read(std::uint32_t offset, std::uint8_t width, std::uint32_t& value,
              std::string& err) override;
    bool write(std::uint32_t offset, std::uint8_t width, std::uint32_t value,
               std::string& err) override;
    bool readBytes(std::uint32_t offset, std::uint8_t* out, std::size_t length,
                   std::string& err) override;
    bool writeBytes(std::uint32_t offset, const std::uint8_t* data, std::size_t length,
                    std::string& err) override;

    const std::vector<std::uint8_t>& bytes() const { return memory_; }

private:
    std::vector<std::uint8_t> memory_;
};

struct RegisterDef {
    std::string name;
    std::uint32_t offset = 0;
    std::uint8_t width = 4;
    bool writable = true;
};

// Named register view over a backend, loaded from [reg.NAME] config sections.
class RegisterMap {
public:
    explicit RegisterMap(IRegisterBackend& backend);

    bool add(const RegisterDef& def, std::string& err);
    bool has(const std::string& name) const;
    const RegisterDef* find(const std::string& name) const;
    std::vector<RegisterDef> definitions() const;

    bool read(const std::string& name, std::uint32_t& value, std::string& err);
    bool write(const std::string& name, std::uint32_t value, std::string& err);

private:
    IRegisterBackend* backend_;
    std::map<std::string, RegisterDef> definitions_;
};

// Raw offset based access used by the optional debug commands.
class IRawRegisterAccess {
public:
    virtual ~IRawRegisterAccess() = default;
    virtual bool read(std::uint32_t offset, std::uint32_t length, std::vector<std::uint8_t>& out,
                      std::string& err) = 0;
    virtual bool write(std::uint32_t offset, const std::vector<std::uint8_t>& data,
                       std::string& err) = 0;
};

class BackendRawRegisterAccess : public IRawRegisterAccess {
public:
    explicit BackendRawRegisterAccess(IRegisterBackend& backend) : backend_(&backend) {}

    bool read(std::uint32_t offset, std::uint32_t length, std::vector<std::uint8_t>& out,
              std::string& err) override;
    bool write(std::uint32_t offset, const std::vector<std::uint8_t>& data,
               std::string& err) override;

private:
    IRegisterBackend* backend_;
};

std::uint32_t widthMask(std::uint8_t width);

}  // namespace gzapp
