#pragma once

#include <list>
#include <map>
#include <string>
#include <vector>

namespace gzs
{
    namespace app
    {

        struct ConfigEntry
        {
            std::string key;
            std::string value;
        };

        // Minimal INI reader.
        //
        //   # comment
        //   [section]
        //   key = value
        //
        // Duplicate keys are kept in file order (needed by [sensor.init]);
        // get() returns the last one.  Values may be quoted with double quotes.
        class Config
        {
        public:
            static bool parseFile(const std::string& path, Config& out,
                                  std::string& err);
            static bool parseString(const std::string& text, Config& out,
                                    std::string& err);

            bool has(const std::string& section, const std::string& key) const;
            std::string get(const std::string& section, const std::string& key,
                            const std::string& defaultValue = "") const;

            std::vector<ConfigEntry> entries(const std::string& section) const;
            std::vector<std::string> sections() const;
            bool hasSection(const std::string& section) const;

            std::vector<ConfigEntry> all() const;
            void add(const std::string& section, const std::string& key,
                     const std::string& value);

        private:
            std::map<std::string, std::vector<ConfigEntry>> m_entries;
        };

        // Trim leading/trailing ASCII whitespace.
        std::string trim(const std::string& text);

        // Lower-case ASCII letters only.
        std::string toLower(const std::string& text);

        // Split on runs of ASCII whitespace.
        std::vector<std::string> splitWhitespace(const std::string& text);

        // Parse decimal or 0x-prefixed hexadecimal integer with optional sign.
        // The whole (trimmed) string must be consumed.
        bool parseInteger(const std::string& text, long long& value);

        // true/false, yes/no, on/off, 1/0 (case insensitive).
        bool parseBoolean(const std::string& text, bool& value);

    } // namespace app
} // namespace gzs