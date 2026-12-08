#include "BorderlessRecovery.h"

namespace video_settings
{
    bool BorderlessRecovery::IsStartupVideoReady(ScreenMode mode, bool restore_windowed_level) const
    {
        if (mode == ScreenMode::Borderless)
        {
            return mode_status_ == ModeStatus::DesktopFullscreen;
        }

        // Applying a different detail level requires a restart even after the setting is cleared.
        return !restore_windowed_level || (!is_level_pending() && !command_sent_);
    }
} // namespace video_settings
