#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace url_protocol
{
    struct LaunchArguments
    {
        std::string command_line;
        std::optional<std::string> connect_address;
    };

    std::optional<LaunchArguments> ParseLaunchArguments(std::wstring_view arguments);
    std::optional<LaunchArguments> ParseLaunchArguments(int argc, char** argv);
    std::string_view GetMessageLanguage();
    void RegisterLauncher();
} // namespace url_protocol
