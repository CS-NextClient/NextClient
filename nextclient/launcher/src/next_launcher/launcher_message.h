#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace next_launcher
{
    struct LauncherMessage
    {
        const char* token;
        const char* fallback;
    };

    std::string LoadLauncherMessage(
        const std::filesystem::path& resource_directory,
        std::string_view language,
        const LauncherMessage& message
    );
} // namespace next_launcher
