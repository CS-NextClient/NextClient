#pragma once

#include <optional>
#include <string>
#include <string_view>

#include <next_launcher/video_settings.h>
#include <nitro_utils/config/FileConfigProvider.h>

namespace video_settings
{
    class BorderlessRecovery
    {
    public:
        enum class ModeStatus
        {
            Unobserved,
            SettingMode,
            DesktopFullscreen,
            Unavailable
        };

    private:
        nitro_utils::FileConfigProvider& config_;
        ModeStatus mode_status_ = ModeStatus::Unobserved;
        int pending_level_;
        bool command_sent_{};
        bool clear_pending_{};

    public:
        explicit BorderlessRecovery(nitro_utils::FileConfigProvider& config) :
            config_(config),
            pending_level_(config.GetValueInt(kPendingVideoLevelKey, -1))
        {}

        void BeginModeSetup()
        {
            mode_status_ = ModeStatus::SettingMode;
        }

        void FinishModeSetup(bool desktop_fullscreen)
        {
            mode_status_ = desktop_fullscreen ? ModeStatus::DesktopFullscreen : ModeStatus::Unavailable;
        }

        ModeStatus get_mode_status() const
        {
            return mode_status_;
        }

        bool IsFramebufferError(std::string_view error) const
        {
            return mode_status_ == ModeStatus::SettingMode && error == "Error initializing Main frame buffer\n";
        }

        bool SaveWindowedModeForNextLaunch()
        {
            return SaveWindowedMode(config_.GetValueInt(kBorderlessVideoLevelKey, -1));
        }

        bool SaveWindowedMode()
        {
            return SaveWindowedMode(-1);
        }

        bool is_level_pending() const
        {
            return pending_level_ >= 0;
        }

        bool IsStartupVideoReady(ScreenMode mode, bool restore_windowed_level) const;

        const char* OnWindowedFrame(int current_level)
        {
            if (!is_level_pending())
            {
                return nullptr;
            }

            if ((current_level > 0) == (pending_level_ > 0))
            {
                clear_pending_ = true;
                ClearAppliedLevel();
                pending_level_ = -1;

                return command_sent_ ? "_restart\n" : nullptr;
            }

            if (command_sent_)
            {
                return nullptr;
            }

            command_sent_ = true;
            return pending_level_ ? "_set_vid_level 1\n" : "_set_vid_level 0\n";
        }

        bool ClearAppliedLevel()
        {
            if (clear_pending_)
            {
                clear_pending_ = !config_.SaveValues("", {{kPendingVideoLevelKey, std::nullopt}});
            }

            return !clear_pending_;
        }

    private:
        bool SaveWindowedMode(int pending_level)
        {
            std::optional<std::string> level;
            if (pending_level >= 0)
            {
                level = std::to_string(pending_level);
            }

            return config_.SaveValues(
                "",
                {
                    {kScreenModeKey, std::to_string(static_cast<int>(ScreenMode::Windowed))},
                    {kPendingVideoLevelKey, level},
                }
            );
        }
    };
} // namespace video_settings
