#include "EngineSession.h"

#include <interface.h>
#include <utils/platform.h>

ClientLauncher::EngineSession::EngineSession(nitro_utils::FileConfigProvider& config, const ICommandLine& source, CSysModule* steam_proxy) :
    get_steam_apps_(reinterpret_cast<decltype(&SteamApps)>(Sys_GetProcAddress(steam_proxy, "SteamApps"))),
    recovery(config),
    msaa_samples(
        video_settings::NormalizeMsaaMode(config.GetValueInt(video_settings::kMsaaSamplesKey, video_settings::kDefaultMsaaSamples))
    ),
    screen_mode(
        video_settings::ReadScreenMode(
            config.GetValueInt(video_settings::kScreenModeKey, static_cast<int>(video_settings::ScreenMode::Automatic))
        )
    )
{
    bool stretch_aspect = config.GetValueInt("stretch_aspect", 0) != 0;
    video_settings::PrepareEngineCommandLine(command_line, source, msaa_samples, screen_mode, stretch_aspect);
}

bool ClientLauncher::EngineSession::IsReadyToConnect(nitroapi::IEngine& engine) const
{
    return engine.GetQuitting() == nitroapi::IEngine::QUIT_NOTQUITTING && !video_failure_result &&
           recovery.IsStartupVideoReady(screen_mode, restore_windowed_video_level);
}

std::string ClientLauncher::EngineSession::LoadMessage(const next_launcher::LauncherMessage& message) const
{
    ISteamApps* apps = get_steam_apps_ ? get_steam_apps_() : nullptr;
    const char* language = apps ? apps->GetCurrentGameLanguage() : nullptr;
    return next_launcher::LoadLauncherMessage(
        GetCurrentProcessDirectoryAbsoulute() / "cstrike/resource", language ? language : "english", message
    );
}

void ClientLauncher::EngineSession::Unsubscribe()
{
    for (auto& subscription : unsubscribers)
    {
        subscription->Unsubscribe();
    }

    unsubscribers.clear();
    connect_receiver.Stop();
}
