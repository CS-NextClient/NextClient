#pragma once

#include <next_launcher/video_settings.h>

namespace nitro_utils
{
    class FileConfigProvider;
}

namespace video_options
{
    enum class SaveResult
    {
        Failed,
        Applied,
        RestartRequired
    };

    struct VideoSettings
    {
        int w{};
        int h{};
        int bpp{};
        video_settings::ScreenMode screen_mode{};
        int hdmodels{};
        int addons_folder{};
        int vid_level{};
        int disable_multitexture{};
        int stretch_aspect{};
        int msaa_samples = video_settings::kDefaultMsaaSamples;
        char renderer[128]{};

        bool operator==(const VideoSettings&) const = default;
        SaveResult SaveChanges(nitro_utils::FileConfigProvider& config, VideoSettings selected, bool sliders_modified);
    };
} // namespace video_options
