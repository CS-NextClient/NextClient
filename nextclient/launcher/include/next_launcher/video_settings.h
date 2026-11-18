#pragma once

#include <icommandline.h>

namespace video_settings
{
    inline constexpr char kMsaaSamplesKey[] = "msaa_samples";
    inline constexpr int kDefaultMsaaSamples = -1;
    inline constexpr char kScreenModeKey[] = "screen_mode";
    inline constexpr char kBorderlessVideoLevelKey[] = "borderless_saved_vid_level";
    // An early video failure can end a launch before GoldSrc can execute _set_vid_level.
    inline constexpr char kPendingVideoLevelKey[] = "pending_windowed_vid_level";

    enum class ScreenMode
    {
        Automatic = -1,
        Fullscreen,
        Borderless,
        Windowed
    };

    constexpr ScreenMode ReadScreenMode(int value)
    {
        if (value < static_cast<int>(ScreenMode::Fullscreen) || value > static_cast<int>(ScreenMode::Windowed))
        {
            return ScreenMode::Automatic;
        }

        return static_cast<ScreenMode>(value);
    }

    constexpr ScreenMode ResolveScreenMode(ScreenMode stored, bool windowed)
    {
        if (stored == ScreenMode::Automatic)
        {
            return windowed ? ScreenMode::Windowed : ScreenMode::Fullscreen;
        }

        return stored;
    }

    constexpr int NormalizeMsaaMode(int samples)
    {
        return samples == 0 || samples == 4 ? samples : kDefaultMsaaSamples;
    }

    inline void PrepareEngineCommandLine(
        ICommandLine& session,
        const ICommandLine& source,
        int msaa_samples,
        ScreenMode mode = ScreenMode::Automatic,
        bool stretch_aspect = false)
    {
        session.CreateCmdLine(source.GetCmdLine());

        if (mode != ScreenMode::Automatic)
        {
            const char* mode_flags[] = {"-sw", "-startwindowed", "-windowed", "-window", "-full", "-fullscreen", "-noborder"};
            for (const char* flag : mode_flags)
            {
                session.RemoveParm(flag);
            }

            session.AppendParm(mode == ScreenMode::Windowed ? "-windowed" : "-fullscreen", nullptr);
            if (mode == ScreenMode::Borderless)
            {
                // GoldSrc uses the desktop mode when it can scale its offscreen framebuffer.
                session.RemoveParm("-nofbo");
                session.RemoveParm("-freq");
                session.AppendParm("-noontop", nullptr);
            }
        }

        if (stretch_aspect || mode == ScreenMode::Borderless)
        {
            session.AppendParm("-stretchaspect", nullptr);
        }

        switch (NormalizeMsaaMode(msaa_samples))
        {
            case 0:
                session.AppendParm("-nomsaa", nullptr);
                break;

            case 4:
                session.RemoveParm("-nomsaa");
                session.RemoveParm("-nofbo");
                break;
        }
    }
} // namespace video_settings
