#include "VideoSettings.h"

#include <optional>
#include <string>
#include <vector>

#include <nitro_utils/config/FileConfigProvider.h>

namespace video_options
{
    SaveResult VideoSettings::SaveChanges(nitro_utils::FileConfigProvider& config, VideoSettings selected, bool sliders_modified)
    {
        if (selected.vid_level != 0)
        {
            selected.msaa_samples = msaa_samples;
        }

        std::vector<nitro_utils::FileConfigProvider::ValueChange> values;
        if (selected.screen_mode != screen_mode)
        {
            values.emplace_back(video_settings::kScreenModeKey, std::to_string(static_cast<int>(selected.screen_mode)));
        }

        if (selected.disable_multitexture != disable_multitexture)
        {
            values.emplace_back("disable_multitexture", std::to_string(selected.disable_multitexture));
        }

        if (selected.stretch_aspect != stretch_aspect)
        {
            values.emplace_back("stretch_aspect", std::to_string(selected.stretch_aspect));
        }

        if (selected.msaa_samples != msaa_samples)
        {
            values.emplace_back(video_settings::kMsaaSamplesKey, std::to_string(selected.msaa_samples));
        }

        bool restart = selected != *this || sliders_modified;
        if (restart)
        {
            // A failed startup migration must not override the new detail level on restart.
            for (const char* key : {video_settings::kLegacyBorderlessLevelKey, video_settings::kLegacyWindowedLevelKey})
            {
                if (config.GetValueInt(key, -1) >= 0)
                {
                    values.emplace_back(key, std::nullopt);
                }
            }
        }

        if (!config.SaveValues("", values))
        {
            return SaveResult::Failed;
        }

        *this = selected;
        return restart ? SaveResult::RestartRequired : SaveResult::Applied;
    }
} // namespace video_options
