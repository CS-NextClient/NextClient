#include <next_launcher/video_settings.h>

#include <optional>

#include <iregistry.h>
#include <nitro_utils/config/FileConfigProvider.h>

namespace video_settings
{
    namespace
    {
        constexpr char kEngineLevelKey[] = "vid_level";
    } // namespace

    bool RestoreLegacyVideoLevel(nitro_utils::FileConfigProvider& config, IRegistry& registry, ScreenMode mode)
    {
        int pending_level = config.GetValueInt(kLegacyWindowedLevelKey, -1);
        int saved_level = config.GetValueInt(kLegacyBorderlessLevelKey, -1);
        if (pending_level < 0 && saved_level < 0)
        {
            return true;
        }

        int level = mode == ScreenMode::Borderless ? saved_level : pending_level;
        if (level >= 0)
        {
            int target = level > 0 ? 1 : 0;
            registry.WriteInt(kEngineLevelKey, target);
            if (registry.ReadInt(kEngineLevelKey, -1) != target)
            {
                return false;
            }
        }

        return config.SaveValues("", {{kLegacyBorderlessLevelKey, std::nullopt}, {kLegacyWindowedLevelKey, std::nullopt}});
    }
} // namespace video_settings
