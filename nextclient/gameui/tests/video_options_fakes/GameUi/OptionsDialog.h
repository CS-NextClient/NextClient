#pragma once

#include <string>
#include <vector>

#include "GameUi/OptionsDialog/OptionsSubVideo.h"

namespace video_options_test
{
    struct PropertyDialog
    {
        std::vector<std::string> forwarded_commands;
        bool apply_enabled{};
        int errors{};

        void EnableApplyButton(bool enabled)
        {
            apply_enabled = enabled;
        }

        void OnCommand(const char* command)
        {
            forwarded_commands.emplace_back(command);
        }
    };

    struct OptionsDialog : PropertyDialog
    {
        using BaseClass = PropertyDialog;

        VideoPage page;
        VideoPage* m_pOptionsSubVideo = &page;

        void OnCommand(const char* command);
    };
} // namespace video_options_test

using COptionsDialog = video_options_test::OptionsDialog;
