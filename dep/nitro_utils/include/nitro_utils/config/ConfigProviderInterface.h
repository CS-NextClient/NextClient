#pragma once
#include <stdexcept>
#include <string>
#include <vector>
#include <optional>

#include <nitro_utils/transparent_string_lookup.h>

namespace nitro_utils
{
    class ConfigProviderInterface
    {
    public:
        [[nodiscard]] virtual std::optional<std::vector<std::string>> GetList(const std::string& list_section) = 0;
        [[nodiscard]] virtual std::optional<std::string> GetValue(const std::string& key_value_section, const std::string& key) = 0;
        [[nodiscard]] virtual std::optional<transparent_string_map<std::string>> GetAllValues(const std::string& key_value_section) = 0;

        [[nodiscard]] std::string GetValueString(
            const std::string& key_value_section,
            const std::string& key,
            const std::string& default_value
        )
        {
            auto option = GetValue(key_value_section, key);
            if (option)
            {
                return *option;
            }

            return default_value;
        }

        [[nodiscard]] std::string GetValueString(const std::string& key, const std::string& default_value)
        {
            return GetValueString("", key, default_value);
        }

        [[nodiscard]] int32_t GetValueInt(const std::string& key_value_section, const std::string& key, int32_t default_value)
        {
            int32_t value = default_value;

            auto option = GetValue(key_value_section, key);
            if (option)
            {
                try
                {
                    value = std::stoi(*option);
                }
                catch (const std::out_of_range& e)
                {}
                catch (const std::invalid_argument& e)
                {}
            }

            return value;
        }

        [[nodiscard]] int32_t GetValueInt(const std::string& key, int32_t default_value)
        {
            return GetValueInt("", key, default_value);
        }
    };
} // namespace nitro_utils
