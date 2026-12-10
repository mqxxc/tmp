#include <signal.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "application.h"
#include "gzapp/version.h"

namespace {

volatile sig_atomic_t g_stopRequested = 0;

void handleSignal(int) {
    g_stopRequested = 1;
}

void installSignalHandlers() {
    struct sigaction action {};
    action.sa_handler = handleSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    ::sigaction(SIGINT, &action, nullptr);
    ::sigaction(SIGTERM, &action, nullptr);

    struct sigaction ignore {};
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    ::sigaction(SIGPIPE, &ignore, nullptr);
}

void printUsage(const char* program) {
    std::printf(
        "Usage: %s [options]\n"
        "  -c, --config PATH   configuration file (default: config/app.ini)\n"
        "  -h, --help          show this help\n"
        "  -v, --version       show version\n",
        program);
}

}  // namespace

int main(int argc, char** argv) {
    std::string configPath = "config/app.ini";

    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (std::strcmp(arg, "-c") == 0 || std::strcmp(arg, "--config") == 0) {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", arg);
                return 2;
            }
            configPath = argv[++i];
        } else if (std::strcmp(arg, "-h") == 0 || std::strcmp(arg, "--help") == 0) {
            printUsage(argv[0]);
            return 0;
        } else if (std::strcmp(arg, "-v") == 0 || std::strcmp(arg, "--version") == 0) {
            std::printf("gzcam-app %s\n", GZAPP_VERSION_STRING);
            return 0;
        } else {
            std::fprintf(stderr, "unknown option: %s\n", arg);
            printUsage(argv[0]);
            return 2;
        }
    }

    installSignalHandlers();

    gzapp::Application application;
    std::string err;
    if (!application.init(configPath, err)) {
        std::fprintf(stderr, "initialization failed: %s\n", err.c_str());
        return 1;
    }

    return application.run([] { return g_stopRequested != 0; });
}
