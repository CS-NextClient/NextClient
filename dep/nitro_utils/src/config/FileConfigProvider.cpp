#include <nitro_utils/config/FileConfigProvider.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#include <nitro_utils/string_utils.h>

namespace
{
    using nitro_utils::FileConfigProvider;
    using nitro_utils::StringCase;

    enum class LineType
    {
        Ignored,
        Section,
        ListItem,
        KeyValue
    };

    struct ConfigSection
    {
        std::string name;
        bool is_list{};
    };

    struct ConfigLine
    {
        LineType type{};
        std::string_view key;
        std::string_view value;
    };

    constexpr std::string_view kUtf8Bom = "\xef\xbb\xbf";
    constexpr std::string_view kConfigWhitespace = " \t\r\n\v\f";
    constexpr std::filesystem::perms kWritePermissions =
        std::filesystem::perms::owner_write | std::filesystem::perms::group_write | std::filesystem::perms::others_write;

    size_t FindConfigComment(std::string_view text)
    {
        return std::min(text.find("//"), text.find_first_of(";#"));
    }

    std::string_view ReadConfigToken(std::string_view& text)
    {
        if (text.empty())
        {
            return text;
        }

        size_t end;
        if (text.front() == '"' || text.front() == '\'')
        {
            size_t closing = text.find(text.front(), 1);
            end = closing == text.npos ? text.size() : closing + 1;
        }
        else
        {
            end = std::min({text.find_first_of(kConfigWhitespace), FindConfigComment(text), text.size()});
        }

        std::string_view token = text.substr(0, end);
        text.remove_prefix(end);
        text.remove_prefix(std::min(text.find_first_not_of(kConfigWhitespace), text.size()));
        return token;
    }

    std::string_view UnquoteConfigToken(std::string_view token)
    {
        if (!token.empty() && (token.front() == '"' || token.front() == '\''))
        {
            char quote = token.front();
            token.remove_prefix(1);
            if (token.ends_with(quote))
            {
                token.remove_suffix(1);
            }
        }

        return token;
    }

    std::optional<std::string> FormatConfigToken(const std::string& value, std::string_view previous = {})
    {
        if (value.find_first_of("\r\n") != value.npos)
        {
            return std::nullopt;
        }

        if (!previous.empty() && (previous.front() == '"' || previous.front() == '\'') && value.find(previous.front()) == value.npos)
        {
            return previous.front() + value + previous.front();
        }

        if (!value.starts_with('"') && !value.starts_with('\'') && value.find_first_of(kConfigWhitespace) == value.npos &&
            FindConfigComment(value) == value.npos)
        {
            return value;
        }

        if (value.find('"') == value.npos)
        {
            return '"' + value + '"';
        }
        if (value.find('\'') == value.npos)
        {
            return '\'' + value + '\'';
        }

        return std::nullopt;
    }

    bool ReplaceConfigValue(std::string& line, std::string_view token, const std::string& value)
    {
        std::optional<std::string> formatted = FormatConfigToken(value, token);
        if (!formatted)
        {
            return false;
        }

        if (token.empty() && !formatted->empty())
        {
            formatted->insert(0, " ");
        }

        line.replace(token.data() - line.data(), token.size(), *formatted);
        return true;
    }

    bool CommitConfigFile(const std::filesystem::path& temporary, const std::filesystem::path& path, std::filesystem::file_status status)
    {
#ifdef _WIN32
        if (std::filesystem::exists(status))
        {
            return ReplaceFileW(path.c_str(), temporary.c_str(), nullptr, 0, nullptr, nullptr) != 0;
        }

        return MoveFileW(temporary.c_str(), path.c_str()) != 0;
#else
        std::error_code error;
        if (std::filesystem::exists(status))
        {
            std::filesystem::permissions(temporary, status.permissions(), error);
            if (error)
            {
                return false;
            }
        }

        std::filesystem::rename(temporary, path, error);
        return !error;
#endif
    }

    bool ReplaceConfig(const std::filesystem::path& path, const std::string& text, std::filesystem::file_status status)
    {
        if (std::filesystem::exists(status))
        {
            std::fstream writable(path, std::ios::binary | std::ios::in | std::ios::out);
            if (!writable || (status.permissions() & kWritePermissions) == std::filesystem::perms::none)
            {
                return false;
            }
        }

        static std::atomic<unsigned> sequence{};
        std::filesystem::path temporary;
        FILE* file = nullptr;

        do
        {
            temporary = path;
            temporary += ".tmp." + std::to_string(sequence++);

#ifdef _WIN32
            file = _wfopen(temporary.c_str(), L"wbx");
#else
            int descriptor = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
            file = descriptor < 0 ? nullptr : fdopen(descriptor, "wb");
            if (descriptor >= 0 && !file)
            {
                close(descriptor);
                unlink(temporary.c_str());
                return false;
            }
#endif
        } while (!file && errno == EEXIST);

        if (!file)
        {
            return false;
        }

        bool written = std::fwrite(text.data(), 1, text.size(), file) == text.size();
        bool closed = std::fclose(file) == 0;
        if (written && closed && CommitConfigFile(temporary, path, status))
        {
            return true;
        }

        std::error_code error;
        std::filesystem::remove(temporary, error);
        return false;
    }

    ConfigLine ParseConfigLine(std::string_view line, ConfigSection& section)
    {
        using nitro_utils::trim_view;

        std::string_view before_comment = trim_view(line.substr(0, FindConfigComment(line)), kConfigWhitespace);
        if (before_comment.empty())
        {
            return {};
        }

        if (before_comment.starts_with('[') && before_comment.ends_with(']'))
        {
            std::vector<std::string_view> tokens;
            nitro_utils::split(before_comment.substr(1, before_comment.size() - 2), ":", tokens);
            section.name = tokens.front();
            section.is_list = tokens.size() > 1 && tokens[1] == "list";
            return {LineType::Section, {}, {}};
        }

        if (section.is_list)
        {
            return {LineType::ListItem, {}, before_comment};
        }

        line = trim_view(line, kConfigWhitespace);
        std::string_view key = ReadConfigToken(line);
        std::string_view value = ReadConfigToken(line);
        if (!line.empty() && FindConfigComment(line) != 0)
        {
            return {};
        }

        if (value.empty())
        {
            value = key.substr(key.size());
        }

        return {LineType::KeyValue, UnquoteConfigToken(key), value};
    }

    bool ResolveConfigPath(std::filesystem::path& path, std::filesystem::file_status& status)
    {
        std::error_code error;
        status = std::filesystem::symlink_status(path, error);
        if (error && error != std::errc::no_such_file_or_directory)
        {
            return false;
        }

        if (std::filesystem::is_symlink(status))
        {
            path = std::filesystem::canonical(path, error);
            if (error)
            {
                return false;
            }

            status = std::filesystem::status(path, error);
            if (error)
            {
                return false;
            }
        }

        return !std::filesystem::exists(status) || std::filesystem::is_regular_file(status);
    }

    bool WriteConfigChanges(
        std::filesystem::path path,
        const std::string& section_name,
        const std::vector<FileConfigProvider::ValueChange>& values
    )
    {
        std::filesystem::file_status status;
        if (!ResolveConfigPath(path, status))
        {
            return false;
        }

        nitro_utils::transparent_string_map<const FileConfigProvider::ValueChange*, StringCase::Insensitive> replacements;
        for (const auto& change : values)
        {
            replacements[change.key] = &change;
        }

        std::string text;
        std::string_view newline = "\n";
        bool has_bom = false;
        bool changed = false;
        size_t insertion = section_name.empty() ? 0 : std::string::npos;
        nitro_utils::basic_transparent_string_set<StringCase::Insensitive> found;

        bool file_exists = std::filesystem::exists(status);
        std::ifstream input(path, std::ios::binary);
        if (file_exists && !input)
        {
            return false;
        }

        ConfigSection section;
        std::string line;
        bool first_line = true;
        while (std::getline(input, line))
        {
            if (first_line)
            {
                has_bom = line.starts_with(kUtf8Bom);
                if (has_bom)
                {
                    line.erase(0, kUtf8Bom.size());
                }
                if (!input.eof() && line.ends_with('\r'))
                {
                    newline = "\r\n";
                }

                first_line = false;
            }

            ConfigLine entry = ParseConfigLine(line, section);
            if (entry.type == LineType::KeyValue && section.name == section_name)
            {
                auto change = replacements.find(entry.key);
                if (change != replacements.end())
                {
                    found.emplace(entry.key);
                    changed = true;
                    if (!change->second->value)
                    {
                        continue;
                    }

                    if (!ReplaceConfigValue(line, entry.value, *change->second->value))
                    {
                        return false;
                    }
                }
            }

            text += line;
            if (!input.eof())
            {
                text += '\n';
            }
            if (entry.type == LineType::Section && !section_name.empty() && !section.is_list && section.name == section_name)
            {
                insertion = text.size();
            }
        }

        if (file_exists && (input.bad() || !input.eof()))
        {
            return false;
        }
        input.close();

        std::string additions;
        for (const auto& change : values)
        {
            const auto& value = replacements.at(change.key)->value;
            if (value && found.insert(change.key).second)
            {
                std::optional<std::string> key_token =
                    FormatConfigToken(change.key, change.key.empty() || change.key.starts_with('[') ? "\"" : "");
                std::optional<std::string> value_token = FormatConfigToken(*value);
                if (!key_token || !value_token)
                {
                    return false;
                }

                additions += *key_token + " " + *value_token;
                additions += newline;
            }
        }

        if (!additions.empty())
        {
            if (insertion == std::string::npos)
            {
                std::string header = "[" + section_name + "]";
                if (section_name.find_first_of("\r\n") != section_name.npos || ParseConfigLine(header, section).type != LineType::Section ||
                    section.name != section_name || section.is_list)
                {
                    return false;
                }

                insertion = text.size();
                additions.insert(0, header + std::string(newline));
            }
            if (insertion > 0 && text[insertion - 1] != '\n')
            {
                additions.insert(0, newline);
            }

            text.insert(insertion, additions);
            changed = true;
        }

        if (!changed)
        {
            return true;
        }

        if (has_bom)
        {
            text.insert(0, kUtf8Bom);
        }

        return ReplaceConfig(path, text, status);
    }
} // namespace

namespace nitro_utils
{
    FileConfigProvider::FileConfigProvider(const std::string& file_path) :
        file_path_(file_path)
    {
        ReloadFromFile();
    }

    void FileConfigProvider::ReloadFromFile()
    {
        key_value_sections_.clear();
        list_sections_.clear();

        std::ifstream input(file_path_, std::ios::binary);
        std::string line;
        ConfigSection section;
        bool first_line = true;
        while (std::getline(input, line))
        {
            std::string_view content = line;
            if (first_line && content.starts_with(kUtf8Bom))
            {
                content.remove_prefix(kUtf8Bom.size());
            }
            first_line = false;

            ConfigLine entry = ParseConfigLine(content, section);
            if (entry.type == LineType::ListItem)
            {
                list_sections_[section.name].emplace_back(entry.value);
            }
            else if (entry.type == LineType::KeyValue)
            {
                key_value_sections_[section.name][to_lower_copy(std::string(entry.key))] =
                    to_lower_copy(std::string(UnquoteConfigToken(entry.value)));
            }
        }
    }

    std::optional<std::vector<std::string>> FileConfigProvider::GetList(const std::string& section)
    {
        auto list = list_sections_.find(section);
        if (list == list_sections_.end())
        {
            return std::nullopt;
        }

        return list->second;
    }

    std::optional<std::string> FileConfigProvider::GetValue(const std::string& section, const std::string& key)
    {
        auto values = key_value_sections_.find(section);
        if (values == key_value_sections_.end())
        {
            return std::nullopt;
        }

        auto entry = values->second.find(to_lower_copy(key));
        if (entry == values->second.end())
        {
            return std::nullopt;
        }

        return entry->second;
    }

    std::optional<transparent_string_map<std::string>> FileConfigProvider::GetAllValues(const std::string& section)
    {
        auto values = key_value_sections_.find(section);
        if (values == key_value_sections_.end())
        {
            return std::nullopt;
        }

        return values->second;
    }

    bool FileConfigProvider::SetValue(const std::string& section, const std::string& key, const std::string& value, bool update_config_file)
    {
        if (update_config_file && !WriteConfigChanges(file_path_, section, {{key, value}}))
        {
            return false;
        }

        ApplyChange(section, key, value);
        return true;
    }

    bool FileConfigProvider::RemoveValue(const std::string& section, const std::string& key, bool update_config_file)
    {
        if (update_config_file)
        {
            return SaveValues(section, {{key, std::nullopt}});
        }

        ApplyChange(section, key, std::nullopt);
        return true;
    }

    bool FileConfigProvider::SaveValues(const std::string& section, const std::vector<ValueChange>& values)
    {
        if (!values.empty() && !WriteConfigChanges(file_path_, section, values))
        {
            return false;
        }

        for (const auto& change : values)
        {
            ApplyChange(section, change.key, change.value ? std::optional(to_lower_copy(*change.value)) : std::nullopt);
        }

        return true;
    }

    void FileConfigProvider::ApplyChange(const std::string& section, const std::string& key, std::optional<std::string> value)
    {
        std::string normalized_key = to_lower_copy(key);
        if (value)
        {
            key_value_sections_[section][normalized_key] = std::move(*value);
        }
        else
        {
            auto values = key_value_sections_.find(section);
            if (values != key_value_sections_.end())
            {
                values->second.erase(normalized_key);
            }
        }
    }
} // namespace nitro_utils
