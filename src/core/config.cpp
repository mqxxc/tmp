#include "gzapp/config.h"

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace gzapp {
namespace {

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

// Remove a trailing comment that starts with '#' or ';' at the beginning of
// the value or after whitespace.  Quoted text is preserved.
std::string stripComment(const std::string& line) {
    bool inQuotes = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (c == '"') {
            inQuotes = !inQuotes;
            continue;
        }
        if (!inQuotes && (c == '#' || c == ';') && (i == 0 || isSpace(line[i - 1]))) {
            return line.substr(0, i);
        }
    }
    return line;
}

std::string unquote(const std::string& text) {
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
        return text.substr(1, text.size() - 2);
    }
    return text;
}

}  // namespace

std::string trim(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && isSpace(text[begin])) {
        ++begin;
    }
    while (end > begin && isSpace(text[end - 1])) {
        --end;
    }
    return text.substr(begin, end - begin);
}

std::string toLower(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        out.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
    }
    return out;
}

std::vector<std::string> splitWhitespace(const std::string& text) {
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && isSpace(text[i])) {
            ++i;
        }
        if (i >= text.size()) {
            break;
        }
        const std::size_t begin = i;
        while (i < text.size() && !isSpace(text[i])) {
            ++i;
        }
        out.push_back(text.substr(begin, i - begin));
    }
    return out;
}

bool parseInteger(const std::string& text, long long& value) {
    const std::string s = trim(text);
    if (s.empty()) {
        return false;
    }

    const char* p = s.c_str();
    const char* digits = p;
    if (*digits == '+' || *digits == '-') {
        ++digits;
    }
    int base = 10;
    if (digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) {
        base = 16;
    }

    errno = 0;
    char* end = nullptr;
    const long long parsed = std::strtoll(p, &end, base);
    if (errno == ERANGE || end == p || *end != '\0') {
        return false;
    }
    value = parsed;
    return true;
}

bool parseBoolean(const std::string& text, bool& value) {
    const std::string s = toLower(trim(text));
    if (s == "true" || s == "yes" || s == "on" || s == "1") {
        value = true;
        return true;
    }
    if (s == "false" || s == "no" || s == "off" || s == "0") {
        value = false;
        return true;
    }
    return false;
}

bool Config::parseFile(const std::string& path, Config& out, std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = "cannot open config file: " + path;
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (!in.good() && !in.eof()) {
        err = "failed to read config file: " + path;
        return false;
    }
    return parseString(buffer.str(), out, err);
}

bool Config::parseString(const std::string& text, Config& out, std::string& err) {
    out = Config{};
    std::string section;
    std::istringstream input(text);
    std::string rawLine;
    int lineNumber = 0;

    while (std::getline(input, rawLine)) {
        ++lineNumber;
        std::string line = trim(stripComment(rawLine));
        if (line.empty()) {
            continue;
        }

        if (line.front() == '[') {
            if (line.back() != ']') {
                err = "line " + std::to_string(lineNumber) + ": missing ']' in section header";
                return false;
            }
            section = trim(line.substr(1, line.size() - 2));
            if (section.empty()) {
                err = "line " + std::to_string(lineNumber) + ": empty section name";
                return false;
            }
            continue;
        }

        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) {
            err = "line " + std::to_string(lineNumber) + ": expected key = value";
            return false;
        }

        const std::string key = trim(line.substr(0, equals));
        const std::string value = unquote(trim(line.substr(equals + 1)));
        if (key.empty()) {
            err = "line " + std::to_string(lineNumber) + ": empty key";
            return false;
        }
        out.entries_.push_back(ConfigEntry{section, key, value});
    }

    return true;
}

bool Config::has(const std::string& section, const std::string& key) const {
    for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
        if (it->section == section && it->key == key) {
            return true;
        }
    }
    return false;
}

std::string Config::get(const std::string& section, const std::string& key,
                        const std::string& defaultValue) const {
    for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
        if (it->section == section && it->key == key) {
            return it->value;
        }
    }
    return defaultValue;
}

std::vector<ConfigEntry> Config::entries(const std::string& section) const {
    std::vector<ConfigEntry> out;
    for (const auto& entry : entries_) {
        if (entry.section == section) {
            out.push_back(entry);
        }
    }
    return out;
}

std::vector<std::string> Config::sections() const {
    std::vector<std::string> out;
    for (const auto& entry : entries_) {
        bool seen = false;
        for (const auto& section : out) {
            if (section == entry.section) {
                seen = true;
                break;
            }
        }
        if (!seen) {
            out.push_back(entry.section);
        }
    }
    return out;
}

bool Config::hasSection(const std::string& section) const {
    for (const auto& entry : entries_) {
        if (entry.section == section) {
            return true;
        }
    }
    return false;
}

void Config::add(const std::string& section, const std::string& key, const std::string& value) {
    entries_.push_back(ConfigEntry{section, key, value});
}

}  // namespace gzapp
