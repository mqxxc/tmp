#ifndef MODERN_CPP_INI_H
#define MODERN_CPP_INI_H

#include "SimpleIni.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace gzs
{
    namespace cmf
    {
        template <typename T>
        class optionalVar
        {
        public:
            optionalVar() = default;
            optionalVar(const T& value)
            {
                m_value = value;
                m_isValid = true;
            }
            optionalVar(const optionalVar& other)
            {
                m_value = other.m_value;
                m_isValid = other.m_isValid;
            }

            ~optionalVar() = default;

            bool isValid() const { return m_isValid; }
            const T& value() const { return m_value; }

            const T* operator->() const { return &m_value; }

        private:
            T m_value;
            bool m_isValid = false;
        };

        class ModernIni
        {
        public:
            using SectionMap = std::unordered_map<std::string, std::string>;
            using AllDataMap = std::unordered_map<std::string, SectionMap>;
            using CommentMap = std::unordered_map<std::string, std::string>;

            // 构造函数
            ModernIni() : m_loaded(false) { setupIni(); }

            explicit ModernIni(const std::string& filename) : m_loaded(false)
            {
                setupIni();
                loadFile(filename);
            }

            // 拷贝构造和赋值被禁用（CSimpleIniA不可拷贝）
            ModernIni(const ModernIni&) = delete;
            ModernIni& operator=(const ModernIni&) = delete;

            //
            // 文件操作
        public:
            bool loadFile(const std::string& filename)
            {
                // utf8 to ascii
                if (!ensureFileExists(filename))
                {
                    return false;
                }

                SI_Error rc = m_ini.LoadFile(filename.c_str());
                m_loaded = (rc >= 0);
                return m_loaded;
            }

            bool loadFromMemory(const std::string& data)
            {
                SI_Error rc = m_ini.LoadData(data.data());
                m_loaded = (rc >= 0);
                return m_loaded;
            }

            bool saveFile(const std::string& filename) const
            {
                // 修改ModernIni保存的ini为不带BOM的utf8格式，因为使用utl::Config读取ini时，其暂只支持不带BOM的utf8编码
                const_cast<CSimpleIniA*>(&m_ini)->SetUnicode(false);
                SI_Error rc = m_ini.SaveFile(filename.data());
                return rc >= 0;
            }

            std::string saveToMemory() const
            {
                std::string data;
                m_ini.Save(data);
                return data;
            }

            //
            // 键值操作
        public:
            // 类型安全的值获取方法

            template <typename T,
                      typename std::enable_if<
                          std::is_same<T, std::string>::value, int>::type = 0>
            optionalVar<std::string> getValue(const std::string& section,
                                              const std::string& key) const
            {
                if (!m_loaded)
                    return optionalVar<std::string>();

                const char* value =
                    m_ini.GetValue(section.data(), key.data(), nullptr);
                if (!value)
                    return optionalVar<std::string>();

                return std::string{ value };
            }

            template <typename T,
                      typename std::enable_if<std::is_same<T, int>::value,
                                              int>::type = 0>
            optionalVar<int> getValue(const std::string& section,
                                      const std::string& key) const
            {
                if (!m_loaded)
                    return optionalVar<int>();

                const char* value =
                    m_ini.GetValue(section.data(), key.data(), nullptr);
                if (!value)
                    return optionalVar<int>();

                try
                {

                    int base = 10;
                    const char* ptr = value;
                    if (ptr[0] == '+' || ptr[0] == '-')
                    {
                        ++ptr;
                    }
                    if (ptr[0] == '0' && (ptr[1] == 'x' || ptr[1] == 'X'))
                    {
                        base = 16;
                    }
                    return std::stoi(value, nullptr, base);
                }
                catch (const std::exception&)
                {
                    return optionalVar<int>();
                }
            }

            template <typename T,
                      typename std::enable_if<std::is_same<T, double>::value,
                                              int>::type = 0>
            optionalVar<double> getValue(const std::string& section,
                                                 const std::string& key) const
            {
                if (!m_loaded)
                    return optionalVar<double>();

                const char* value =
                    m_ini.GetValue(section.data(), key.data(), nullptr);
                if (!value)
                    return optionalVar<double>();

                try
                {
                    return std::stod(value);
                }
                catch (const std::exception&)
                {
                    return optionalVar<double>();
                }
            }

            template <typename T,
                      typename std::enable_if<std::is_same<T, bool>::value,
                                              int>::type = 0>
            optionalVar<bool> getValue(const std::string& section,
                                             const std::string& key) const
            {
                if (!m_loaded)
                    return optionalVar<bool>();

                const char* value =
                    m_ini.GetValue(section.data(), key.data(), nullptr);
                if (!value)
                    return optionalVar<bool>();

                std::string val{ value };
                std::transform(val.begin(), val.end(), val.begin(),
                               [](char c) { return std::tolower(c); });

                if (val == "true" || val == "yes" || val == "on" || val == "1")
                    return true;
                if (val == "false" || val == "no" || val == "off" || val == "0")
                    return false;

                return optionalVar<bool>();
            }

            // 带默认值的获取方法
            template <typename T>
            T getValueOrDefault(const std::string& section,
                                const std::string& key, T default_value) const
            {
                auto opt_value = getValue<T>(section, key);
                return opt_value.value_or(default_value);
            }

            // 类型安全的值设置方法
            void setValue(const std::string& section, const std::string& key,
                          const std::string& value)
            {
                ensureSectionExists(section);
                m_ini.SetValue(section.data(), key.data(), value.data());
            }

            void setValue(const std::string& section, const std::string& key,
                          int value)
            {
                ensureSectionExists(section);
                m_ini.SetLongValue(section.data(), key.data(),
                                   static_cast<long>(value));
            }

            void setValue(const std::string& section, const std::string& key,
                          double value)
            {
                ensureSectionExists(section);
                m_ini.SetDoubleValue(section.data(), key.data(), value);
            }

            void setValue(const std::string& section, const std::string& key,
                          bool value)
            {
                ensureSectionExists(section);
                m_ini.SetBoolValue(section.data(), key.data(), value);
            }

            // 键值操作
            bool hasKey(const std::string& section,
                        const std::string& key) const
            {
                if (!m_loaded)
                    return false;
                return m_ini.KeyExists(section.data(), key.data());
            }

            bool deleteKey(const std::string& section, const std::string& key)
            {
                return m_ini.Delete(section.data(), key.data());
            }

            std::vector<std::string>
            getSectionKeys(const std::string& section) const
            {
                std::vector<std::string> keys;
                if (!m_loaded)
                    return keys;

                CSimpleIniA::TNamesDepend keylist;
                m_ini.GetAllKeys(section.data(), keylist);

                keys.reserve(keylist.size());
                for (const auto& key : keylist)
                {
                    keys.emplace_back(key.pItem);
                }
                return keys;
            }

            //
            // 节操作
        public:
            std::vector<std::string> getSections() const
            {
                std::vector<std::string> sections;
                if (!m_loaded)
                    return sections;

                CSimpleIniA::TNamesDepend sectionlist;
                m_ini.GetAllSections(sectionlist);

                sections.reserve(sectionlist.size());
                for (const auto& section : sectionlist)
                {
                    sections.emplace_back(section.pItem);
                }
                return sections;
            }

            bool hasSection(const std::string& section) const
            {
                if (!m_loaded)
                    return false;
                CSimpleIniA::TNamesDepend sectionlist;
                m_ini.GetAllSections(sectionlist);

                for (const auto& sect : sectionlist)
                {
                    if (iequals(sect.pItem, section.data()))
                    {
                        return true;
                    }
                }
                return false;
            }

            void createSection(const std::string& section)
            {
                // 通过设置一个临时值来创建节
                std::string tempKey = "__temp_section_creation__";
                m_ini.SetValue(section.data(), tempKey.c_str(), "");
                m_ini.Delete(section.data(), tempKey.c_str());
            }

            bool deleteSection(const std::string& section)
            {
                return m_ini.Delete(section.data(), nullptr);
            }

            // 批量操作
            void setMultipleValues(const std::string& section,
                                   const SectionMap& keyValuePairs)
            {
                ensureSectionExists(section);
                for (const auto& it : keyValuePairs)
                {
                    m_ini.SetValue(section.data(), it.first.c_str(),
                                   it.second.c_str());
                }
            }

            SectionMap getSectionValues(const std::string& section) const
            {
                SectionMap result;
                if (!m_loaded)
                    return result;

                CSimpleIniA::TNamesDepend keylist;
                m_ini.GetAllKeys(section.data(), keylist);

                for (const auto& key : keylist)
                {
                    const char* value =
                        m_ini.GetValue(section.data(), key.pItem, "");
                    result.emplace(key.pItem,
                                   value ? std::string{ value } : "");
                }

                return result;
            }

            //
            // 全部数据
        public:
            AllDataMap getAllData() const
            {
                AllDataMap result;
                if (!m_loaded)
                    return result;

                CSimpleIniA::TNamesDepend sectionlist;
                m_ini.GetAllSections(sectionlist);

                for (const auto& section : sectionlist)
                {
                    SectionMap sectionData;
                    CSimpleIniA::TNamesDepend keylist;
                    m_ini.GetAllKeys(section.pItem, keylist);

                    for (const auto& key : keylist)
                    {
                        const char* value =
                            m_ini.GetValue(section.pItem, key.pItem, "");
                        sectionData.emplace(key.pItem,
                                            value ? std::string{ value } : "");
                    }
                    result.emplace(section.pItem, std::move(sectionData));
                }

                return result;
            }

            //
            // 注释操作
        public:
            optionalVar<std::string> getKeyComment(const std::string& section,
                                                   const std::string& key) const
            {
                if (!m_loaded)
                    return optionalVar<std::string>();

                CSimpleIniA::TNamesDepend keylist;
                m_ini.GetAllKeys(section.data(), keylist);

                for (const auto& k : keylist)
                {
                    if (iequals(k.pItem, key.data()) && k.pComment)
                    {
                        return std::string{ k.pComment };
                    }
                }
                return optionalVar<std::string>();
            }

            // 保留原始的setKeyComment逻辑
            void setKeyComment(const std::string& section,
                               const std::string& key, const std::string& value,
                               const std::string& comment)
            {

                // 存在键时，先删除，才能更新注释
                if (hasKey(section, key))
                {
                    m_ini.Delete(section.data(), key.data());
                }

                // 如果键存在，先获取当前值
                std::string formattedComment = formatComment(comment);

                // 重新创建键，带新注释
                m_ini.SetValue(section.data(), key.data(), value.data(),
                               formattedComment.empty()
                                   ? nullptr
                                   : formattedComment.c_str());
            }

            void setKeyCommentOnly(const std::string& section,
                                   const std::string& key,
                                   const std::string& comment)
            {
                auto currentValue = getValue<std::string>(section, key);
                if (currentValue.isValid())
                {
                    setKeyComment(section, key, currentValue->c_str(), comment);
                }
            }

            optionalVar<std::string>
            getSectionComment(const std::string& section) const
            {
                if (!m_loaded)
                    return optionalVar<std::string>();

                CSimpleIniA::TNamesDepend sectionlist;
                m_ini.GetAllSections(sectionlist);

                for (const auto& s : sectionlist)
                {
                    if (iequals(s.pItem, section.data()) && s.pComment)
                    {
                        return std::string{ s.pComment };
                    }
                }
                return optionalVar<std::string>();
            }

            // 保留原始的updateSectionComment逻辑
            void setSectionComment(const std::string& section,
                                   const std::string& comment)
            {
                updateSectionComment(section, comment);
            }

            CommentMap
            getAllKeyCommentsInSection(const std::string& section) const
            {
                CommentMap comments;
                if (!m_loaded)
                    return comments;

                CSimpleIniA::TNamesDepend keylist;
                m_ini.GetAllKeys(section.data(), keylist);

                for (const auto& key : keylist)
                {
                    if (key.pComment)
                    {
                        comments.emplace(key.pItem,
                                         std::string{ key.pComment });
                    }
                }

                return comments;
            }

            CommentMap getAllSectionComments() const
            {
                CommentMap comments;
                if (!m_loaded)
                    return comments;

                CSimpleIniA::TNamesDepend sectionlist;
                m_ini.GetAllSections(sectionlist);

                for (const auto& section : sectionlist)
                {
                    if (section.pComment)
                    {
                        comments.emplace(section.pItem,
                                         std::string{ section.pComment });
                    }
                }

                return comments;
            }

            //
            // 其它
        public:
            // 工具方法
            bool isLoaded() const noexcept { return m_loaded; }
            void reset()
            {
                m_ini.Reset();
                m_loaded = false;
            }

        private:
            void setupIni()
            {
                m_ini.SetUnicode();
                m_ini.SetMultiKey(false);
                m_ini.SetMultiLine(true);
            }

            void ensureSectionExists(const std::string& section)
            {
                if (!hasSection(section))
                {
                    createSection(section);
                }
            }

            // 保留原始的updateSectionComment逻辑
            void updateSectionComment(const std::string& section,
                                      const std::string& comment)
            {
                if (!hasSection(section))
                {
                    // 如果节不存在，先创建一个空节
                    createSection(section);
                    setSectionComment(section, comment); // 直接设置新注释
                    return;
                }

                // 获取所有数据
                AllDataMap allData = getAllData();
                CommentMap allSectionComments = getAllSectionComments();
                std::unordered_map<std::string, CommentMap> allKeyComments = {};

                // 获取每个节的所有键注释
                const auto& sections = getSections();
                for (const auto& sectionName : sections)
                {
                    allKeyComments[sectionName] =
                        getAllKeyCommentsInSection(sectionName);
                }

                // 清空当前配置
                m_ini.Reset();
                m_loaded = false;

                // 重建配置，更新目标节的注释
                for (const auto& it : allData)
                {
                    std::string sectionCommentToUse =
                        (it.first == section)
                            ? std::string{ comment }
                            : (allSectionComments.count(it.first)
                                   ? allSectionComments[it.first]
                                   : "");

                    if (!sectionCommentToUse.empty())
                    {
                        m_ini.SetValue(
                            it.first.c_str(), nullptr, nullptr,
                            formatComment(sectionCommentToUse).c_str());
                    }

                    for (const auto& values : it.second)
                    {
                        std::string keyCommentToUse =
                            (allKeyComments[it.first].count(values.first)
                                 ? allKeyComments[it.first][values.first]
                                 : "");

                        if (!keyCommentToUse.empty())
                        {
                            setKeyComment(it.first, values.first, values.second,
                                          keyCommentToUse);
                        }
                        else
                        {
                            setValue(it.first, values.first, values.second);
                        }
                    }
                }

                m_loaded = true;
            }

            std::string formatComment(const std::string& comment) const
            {
                if (comment.empty())
                {
                    return std::string{};
                }

                std::string result;
                std::string line;
                std::istringstream iss{ std::string{ comment } };
                bool first_line = true;

                // 处理多行注释
                while (std::getline(iss, line))
                {
                    // 检查是否已经有注释符号
                    size_t start_pos = 0;
                    while (start_pos < line.length() &&
                           isWhitespaceChar(line[start_pos]))
                    {
                        ++start_pos;
                    }

                    if (start_pos < line.length())
                    {
                        char first_non_whitespace = line[start_pos];
                        if (first_non_whitespace != ';' &&
                            first_non_whitespace != '#')
                        {
                            if (!first_line)
                            {
                                result += "\n; " + line;
                            }
                            else
                            {
                                result += "; " + line;
                            }
                        }
                        else
                        {
                            if (!first_line)
                            {
                                result += "\n" + line;
                            }
                            else
                            {
                                result += line; // 已经有注释符号
                            }
                        }
                    }
                    else
                    {
                        // 空行也添加注释前缀
                        if (!first_line)
                        {
                            result += "\n;";
                        }
                        else
                        {
                            result += ";";
                        }
                    }
                    first_line = false;
                }

                return result;
            }

            bool isWhitespaceChar(char c) const
            {
                return c == ' ' || c == '\t' || c == '\r' || c == '\n';
            }

            bool ensureFileExists(const std::string& filepath)
            {
                // 检查文件是否存在
                if (access(filepath.c_str(), F_OK) == 0)
                {
                    return true; // 文件已存在
                }

                /*TODO 当前为c++ 14暂不校验目录是否存在
                // 确保父目录存在
                auto parentPath = std::filesystem::path(filepath).parent_path();
                if (!parentPath.empty())
                {
                    std::filesystem::create_directories(parentPath);
                }
                */

                // 创建文件
                std::ofstream file(filepath.c_str());
                return file.good(); // 返回是否创建成功
            }

            static bool iequals(const std::string& s1, const std::string& s2)
            {
                return s1.size() == s2.size() &&
                       std::equal(
                           s1.begin(), s1.end(), s2.begin(),
                           [](unsigned char a, unsigned char b)
                           { return std::tolower(a) == std::tolower(b); });
            }

        private:
            CSimpleIniA m_ini;
            bool m_loaded{ false };
        };

    } // namespace cmf
} // namespace gzs

#endif // MODERN_CPP_INI_H
