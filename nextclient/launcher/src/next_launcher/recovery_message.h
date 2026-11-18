#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace video_settings
{
    struct RecoveryMessage
    {
        const char* token;
        const char* fallback;
    };

    std::string LoadRecoveryMessage(
        const std::filesystem::path& resource_directory,
        std::string_view language,
        const RecoveryMessage& message
    );
} // namespace video_settings
