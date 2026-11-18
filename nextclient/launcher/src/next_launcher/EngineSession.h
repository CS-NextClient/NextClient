#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nitroapi/chain/Unsubscriber.h>
#include <steam/steam_api.h>

#include "BorderlessRecovery.h"
#include "ClientLauncher.h"
#include "CommandLine.h"
#include "recovery_message.h"

struct ClientLauncher::EngineSession
{
private:
    decltype(&SteamApps) get_steam_apps_;

public:
    CCommandLine command_line;
    char post_restart_cmd_line[4096]{};
    video_settings::BorderlessRecovery recovery;
    int msaa_samples;
    video_settings::ScreenMode screen_mode;
    std::string recovery_message;
    std::optional<EngineSessionResult> video_failure_result;
    std::vector<std::shared_ptr<nitroapi::Unsubscriber>> unsubscribers;

    EngineSession(nitro_utils::FileConfigProvider& config, const ICommandLine& source, CSysModule* steam_proxy);

    void SetRecoveryMessage(const video_settings::RecoveryMessage& message);
    void Unsubscribe();
};
