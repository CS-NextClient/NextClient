#pragma once

#include <optional>
#include <string>
#include <vector>

#include <nitro_utils/config/ConfigProviderInterface.h>
#include <nitro_utils/transparent_string_lookup.h>

namespace nitro_utils
{
    class FileConfigProvider : public ConfigProviderInterface
    {
    public:
        struct ValueChange
        {
            std::string key;
            std::optional<std::string> value;
        };

    private:
        transparent_string_map<transparent_string_map<std::string>> key_value_sections_;
        transparent_string_map<std::vector<std::string>> list_sections_;
        std::string file_path_;

    public:
        explicit FileConfigProvider(const std::string& file_path);

        void ReloadFromFile();
        [[nodiscard]] bool SaveValues(const std::string& section, const std::vector<ValueChange>& values);
        bool SetValue(const std::string& section, const std::string& key, const std::string& value, bool update_config_file = false);
        bool RemoveValue(const std::string& section, const std::string& key, bool update_config_file = false);

        [[nodiscard]] std::optional<std::vector<std::string>> GetList(const std::string& list_section) override;
        [[nodiscard]] std::optional<std::string> GetValue(const std::string& section, const std::string& key) override;
        [[nodiscard]] std::optional<transparent_string_map<std::string>> GetAllValues(const std::string& section) override;

        [[nodiscard]] std::string get_file_path() const
        {
            return file_path_;
        }

    private:
        void ApplyChange(const std::string& section, const std::string& key, std::optional<std::string> value);
    };
}
