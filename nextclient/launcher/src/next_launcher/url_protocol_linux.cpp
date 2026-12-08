#include "url_protocol.h"

#include <cstdlib>
#include <utility>

#include <connect_link/connect_link.h>

namespace
{
    constexpr const char* kMessageLocaleVariables[] = {"LC_ALL", "LC_MESSAGES", "LANG"};

    std::string BuildCommandLineString(int argc, char** argv)
    {
        std::string result;
        for (int i = 0; i < argc; ++i)
        {
            if (i > 0)
            {
                result += ' ';
            }

            std::string_view argument = argv[i];
            if (argument.find(' ') != std::string_view::npos)
            {
                result += '"' + std::string(argument) + '"';
            }
            else
            {
                result += argument;
            }
        }

        return result;
    }
} // namespace

namespace url_protocol
{
    std::optional<LaunchArguments> ParseLaunchArguments(int argc, char** argv)
    {
        if (argc < 2)
        {
            return LaunchArguments{BuildCommandLineString(argc, argv), std::nullopt};
        }

        std::string_view first_argument = argv[1];
        std::wstring url(first_argument.begin(), first_argument.end());
        if (!connect_link::FindLaunchUrl(url))
        {
            return LaunchArguments{BuildCommandLineString(argc, argv), std::nullopt};
        }

        if (url == connect_link::kLaunchSwitch && argc == 3)
        {
            std::string_view argument = argv[2];
            url.assign(argument.begin(), argument.end());
        }
        else if (argc != 2)
        {
            return std::nullopt;
        }

        std::optional<std::string> address = connect_link::ParseConnectUrl(url);
        if (!address)
        {
            return std::nullopt;
        }

        return LaunchArguments{BuildCommandLineString(1, argv), std::move(address)};
    }

    std::string_view GetMessageLanguage()
    {
        for (const char* variable : kMessageLocaleVariables)
        {
            const char* value = std::getenv(variable);
            if (value != nullptr && value[0] != '\0')
            {
                std::string_view locale(value);
                return locale.substr(0, locale.find_first_of("_.@")) == "ru" ? "russian" : "english";
            }
        }

        return "english";
    }
} // namespace url_protocol
