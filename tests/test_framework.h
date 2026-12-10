#pragma once

#include <cstdio>
#include <string>
#include <vector>

struct TestCase {
    const char* name;
    void (*function)();
};

std::vector<TestCase>& testRegistry();
extern int g_testFailures;

struct TestRegistrar {
    TestRegistrar(const char* name, void (*function)()) {
        testRegistry().push_back(TestCase{name, function});
    }
};

#define TEST_CASE(name)                                              \
    static void name();                                              \
    static TestRegistrar test_registrar_##name(#name, &name);        \
    static void name()

#define CHECK(condition)                                                          \
    do {                                                                          \
        if (!(condition)) {                                                       \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++g_testFailures;                                                     \
        }                                                                         \
    } while (0)

#define CHECK_EQ(actual, expected)                                                \
    do {                                                                          \
        const long long checkActual = static_cast<long long>(actual);             \
        const long long checkExpected = static_cast<long long>(expected);         \
        if (checkActual != checkExpected) {                                       \
            std::printf("  FAIL %s:%d: expected %lld, got %lld (%s)\n", __FILE__, \
                        __LINE__, checkExpected, checkActual, #actual);           \
            ++g_testFailures;                                                     \
        }                                                                         \
    } while (0)

#define CHECK_STR_EQ(actual, expected)                                            \
    do {                                                                          \
        const std::string checkActual = (actual);                                 \
        const std::string checkExpected = (expected);                             \
        if (checkActual != checkExpected) {                                       \
            std::printf("  FAIL %s:%d: expected '%s', got '%s'\n", __FILE__,      \
                        __LINE__, checkExpected.c_str(), checkActual.c_str());    \
            ++g_testFailures;                                                     \
        }                                                                         \
    } while (0)
