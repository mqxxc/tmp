#include "test_framework.h"

#include <cstdint>
#include <string>
#include <vector>

#include "gzapp/register.h"

TEST_CASE(register_memory_backend_widths) {
    gzapp::MemoryRegisterBackend backend(64, 0);
    std::string err;

    CHECK(backend.write(0, 4, 0x11223344, err));
    std::uint32_t value = 0;
    CHECK(backend.read(0, 4, value, err));
    CHECK_EQ(value, 0x11223344u);

    CHECK(backend.write(4, 2, 0xBEEF, err));
    CHECK(backend.read(4, 2, value, err));
    CHECK_EQ(value, 0xBEEFu);

    CHECK(backend.write(6, 1, 0x7F, err));
    CHECK(backend.read(6, 1, value, err));
    CHECK_EQ(value, 0x7Fu);

    const auto& bytes = backend.bytes();
    CHECK_EQ(bytes[0], 0x44);
    CHECK_EQ(bytes[1], 0x33);
    CHECK_EQ(bytes[2], 0x22);
    CHECK_EQ(bytes[3], 0x11);
}

TEST_CASE(register_memory_backend_bounds) {
    gzapp::MemoryRegisterBackend backend(8, 0);
    std::string err;
    std::uint32_t value = 0;

    CHECK(!backend.read(8, 1, value, err));
    CHECK(!backend.read(7, 2, value, err));
    CHECK(!backend.write(0, 3, 0, err));
    CHECK(!backend.write(0, 1, 0x100, err));
}

TEST_CASE(register_map_named_access) {
    gzapp::MemoryRegisterBackend backend(64, 0);
    gzapp::RegisterMap map(backend);
    std::string err;

    CHECK(map.add({"CTRL", 0x10, 4, true}, err));
    CHECK(map.add({"STATUS", 0x14, 4, false}, err));
    CHECK(map.has("CTRL"));
    CHECK(!map.has("MISSING"));
    CHECK_EQ(map.definitions().size(), 2);

    CHECK(map.write("CTRL", 0x12345678, err));
    std::uint32_t value = 0;
    CHECK(map.read("CTRL", value, err));
    CHECK_EQ(value, 0x12345678u);

    CHECK(!map.write("STATUS", 1, err));
    CHECK(!map.write("MISSING", 1, err));
    CHECK(!map.read("MISSING", value, err));
}

TEST_CASE(register_map_validation) {
    gzapp::MemoryRegisterBackend backend(32, 0);
    gzapp::RegisterMap map(backend);
    std::string err;

    CHECK(!map.add({"", 0, 4, true}, err));
    CHECK(!map.add({"BADWIDTH", 0, 3, true}, err));
    CHECK(!map.add({"UNALIGNED", 2, 4, true}, err));
    CHECK(!map.add({"OUTSIDE", 32, 4, true}, err));

    CHECK(map.add({"OK", 0, 4, true}, err));
    CHECK(!map.add({"OK", 4, 4, true}, err));
}

TEST_CASE(register_map_value_width) {
    gzapp::MemoryRegisterBackend backend(32, 0);
    gzapp::RegisterMap map(backend);
    std::string err;

    CHECK(map.add({"R8", 0, 1, true}, err));
    CHECK(map.add({"R16", 2, 2, true}, err));
    CHECK(map.add({"R32", 4, 4, true}, err));

    CHECK(!map.write("R8", 0x100, err));
    CHECK(map.write("R8", 0xFF, err));
    CHECK(!map.write("R16", 0x10000, err));
    CHECK(map.write("R16", 0xFFFF, err));
    CHECK(map.write("R32", 0xFFFFFFFFu, err));
}

TEST_CASE(register_raw_access) {
    gzapp::MemoryRegisterBackend backend(64, 0);
    gzapp::BackendRawRegisterAccess raw(backend);
    std::string err;

    const std::vector<std::uint8_t> payload = {0x10, 0x20, 0x30, 0x40};
    CHECK(raw.write(0x20, payload, err));

    std::vector<std::uint8_t> readback;
    CHECK(raw.read(0x20, 4, readback, err));
    CHECK(readback == payload);

    CHECK(!raw.read(0x3E, 4, readback, err));
    CHECK(!raw.write(0x20, {}, err));
    CHECK(!raw.read(0x20, 0, readback, err));
}

TEST_CASE(register_raw_bytes) {
    gzapp::MemoryRegisterBackend backend(16, 0);
    std::string err;

    const std::uint8_t data[4] = {1, 2, 3, 4};
    CHECK(backend.writeBytes(10, data, 4, err));

    std::uint8_t out[4] = {0, 0, 0, 0};
    CHECK(backend.readBytes(10, out, 4, err));
    CHECK_EQ(out[0], 1);
    CHECK_EQ(out[3], 4);

    CHECK(!backend.readBytes(14, out, 4, err));
}
