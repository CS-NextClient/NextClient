#include "AvatarRequests.h"

#include <algorithm>

void hud::AvatarRequests::PlayersChanged()
{
    players_changed_ = true;
    next_check_ = Clock::time_point::min();
}

void hud::AvatarRequests::Reset()
{
    requests_.clear();
    next_check_ = Clock::time_point::min();
    friends_retry_at_ = Clock::time_point::min();
    players_changed_ = false;
}

void hud::AvatarRequests::TrackDepartures(std::span<const goldsrc::player_info_t> players)
{
    for (auto& [id, request] : requests_)
    {
        if (request.retry)
        {
            continue;
        }

        // A departure invalidates the known profile but keeps its original retry deadline.
        request.retry =
            std::ranges::none_of(players, [id](const goldsrc::player_info_t& player) { return player.name[0] && player.m_nSteamID == id; });
    }
}
