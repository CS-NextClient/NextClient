#include "HudScoreboardAvatars.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <span>

#include <goldsrc/cvar.h>
#include <steam/steam_api.h>

HudScoreboardAvatars::HudScoreboardAvatars(nitroapi::NitroApiInterface* api) :
    NitroApiHelper(api)
{
    DeferUnsub(eng()->SVC_UpdateUserInfo += [this] { requests_.PlayersChanged(); });
    DeferUnsub(eng()->CL_ClearState += [this](goldsrc::qboolean) { requests_.Reset(); });
}

HudScoreboardAvatars::~HudScoreboardAvatars()
{
    UnsubscribeAll();
}

void HudScoreboardAvatars::Init()
{
    show_avatars_ = cl_enginefunc()->pfnGetCvarPointer("scoreboard_showavatars");
}

void HudScoreboardAvatars::InitHUDData()
{
    requests_.Reset();
}

void HudScoreboardAvatars::Update(hud::ScoreboardVisibility& scoreboard)
{
    bool enabled = (!show_avatars_ || show_avatars_->value != 0.0f) && cls()->state == goldsrc::ca_active;
    bool visible = scoreboard.CheckVisible(enabled);

    const goldsrc::client_state_t& client = *client_state();
    int count = std::clamp(client.maxclients, 0, static_cast<int>(std::size(client.players)));
    auto players = std::span(client.players).first(static_cast<size_t>(count));

    requests_.Update(visible, players, std::chrono::steady_clock::now(), [] {
        ISteamUser* user = SteamUser();
        return user && user->BLoggedOn() ? SteamFriends() : nullptr;
    });
}
