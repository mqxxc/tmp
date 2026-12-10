#include "gzapp/log.h"

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>

namespace gzapp {
namespace {

std::atomic<int> g_level{static_cast<int>(LogLevel::Info)};
std::mutex g_mutex;

const char* levelName(LogLevel level) {
    switch (level) {
        case LogLevel::Debug: return "D";
        case LogLevel::Info: return "I";
        case LogLevel::Warn: return "W";
        case LogLevel::Error: return "E";
    }
    return "?";
}

const char* baseName(const char* path) {
    if (path == nullptr) {
        return "";
    }
    const char* slash = std::strrchr(path, '/');
    const char* backslash = std::strrchr(path, '\\');
    if (slash == nullptr && backslash == nullptr) {
        return path;
    }
    if (backslash == nullptr) {
        return slash + 1;
    }
    if (slash == nullptr) {
        return backslash + 1;
    }
    return (slash > backslash ? slash : backslash) + 1;
}

}  // namespace

void setLogLevel(LogLevel level) {
    g_level.store(static_cast<int>(level), std::memory_order_relaxed);
}

LogLevel logLevel() {
    return static_cast<LogLevel>(g_level.load(std::memory_order_relaxed));
}

bool parseLogLevel(const std::string& text, LogLevel& out) {
    std::string value;
    value.reserve(text.size());
    for (char c : text) {
        value.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
    }
    if (value == "debug" || value == "d") {
        out = LogLevel::Debug;
    } else if (value == "info" || value == "i") {
        out = LogLevel::Info;
    } else if (value == "warn" || value == "warning" || value == "w") {
        out = LogLevel::Warn;
    } else if (value == "error" || value == "err" || value == "e") {
        out = LogLevel::Error;
    } else {
        return false;
    }
    return true;
}

void logPrintf(LogLevel level, const char* file, int line, const char* fmt, ...) {
    if (static_cast<int>(level) < g_level.load(std::memory_order_relaxed)) {
        return;
    }

    char message[2048];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);

    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    const auto millis =
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &seconds);
#else
    localtime_r(&seconds, &tm);
#endif

    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tm);

    std::lock_guard<std::mutex> lock(g_mutex);
    std::fprintf(stderr, "%s.%03d %s %s:%d: %s\n", stamp, static_cast<int>(millis),
                 levelName(level), baseName(file), line, message);
    std::fflush(stderr);
}

std::string hexDump(const void* data, std::size_t size, std::size_t maxBytes) {
    static const char* kDigits = "0123456789abcdef";
    const auto* bytes = static_cast<const unsigned char*>(data);
    std::string out;
    if (bytes == nullptr || size == 0) {
        return out;
    }
    const std::size_t count = size < maxBytes ? size : maxBytes;
    out.reserve(count * 3 + 3);
    for (std::size_t i = 0; i < count; ++i) {
        if (i != 0) {
            out.push_back(' ');
        }
        const unsigned char b = bytes[i];
        out.push_back(kDigits[b >> 4]);
        out.push_back(kDigits[b & 0x0F]);
    }
    if (size > maxBytes) {
        out += " ...";
    }
    return out;
}

}  // namespace gzapp
