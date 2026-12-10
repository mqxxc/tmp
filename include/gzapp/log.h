#pragma once

#include <cstddef>
#include <string>

namespace gzapp {

enum class LogLevel : int {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3,
};

// Global log threshold.  Messages below the threshold are discarded.
void setLogLevel(LogLevel level);
LogLevel logLevel();

bool parseLogLevel(const std::string& text, LogLevel& out);

// printf-style logging.  Thread safe; writes one line to stderr.
void logPrintf(LogLevel level, const char* file, int line, const char* fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 4, 5)))
#endif
    ;

// "aa bb cc ..." with a trailing ellipsis when truncated.
std::string hexDump(const void* data, std::size_t size, std::size_t maxBytes = 64);

}  // namespace gzapp

#define GZ_LOG(level, ...) ::gzapp::logPrintf((level), __FILE__, __LINE__, __VA_ARGS__)
#define GZ_DEBUG(...) GZ_LOG(::gzapp::LogLevel::Debug, __VA_ARGS__)
#define GZ_INFO(...) GZ_LOG(::gzapp::LogLevel::Info, __VA_ARGS__)
#define GZ_WARN(...) GZ_LOG(::gzapp::LogLevel::Warn, __VA_ARGS__)
#define GZ_ERROR(...) GZ_LOG(::gzapp::LogLevel::Error, __VA_ARGS__)
