#include "test_framework.h"

std::vector<TestCase>& testRegistry() {
    static std::vector<TestCase> registry;
    return registry;
}

int g_testFailures = 0;

int main() {
    int failedCases = 0;
    int passedCases = 0;

    for (const auto& test : testRegistry()) {
        const int before = g_testFailures;
        test.function();
        if (g_testFailures != before) {
            std::printf("FAIL %s\n", test.name);
            ++failedCases;
        } else {
            std::printf("PASS %s\n", test.name);
            ++passedCases;
        }
    }

    std::printf("\n%lld checks failed; %d cases passed, %d failed\n",
                static_cast<long long>(g_testFailures), passedCases, failedCases);
    return g_testFailures == 0 ? 0 : 1;
}
