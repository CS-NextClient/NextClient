#pragma once

#include <algorithm>

#include <steam/steamclientpublic.h>

namespace hud
{
    template <class GetFriends>
    void AvatarRequests::Update(
        bool visible,
        std::span<const goldsrc::player_info_t> players,
        Clock::time_point now,
        GetFriends get_friends
    )
    {
        if (players_changed_)
        {
            TrackDepartures(players);
            players_changed_ = false;
        }

        if (!visible)
        {
            next_check_ = Clock::time_point::min();
            return;
        }

        if (now < next_check_ || now < friends_retry_at_)
        {
            return;
        }

        auto* friends = get_friends();
        if (!friends)
        {
            friends_retry_at_ = now + std::chrono::seconds(1);
            return;
        }

        std::erase_if(requests_, [now](const auto& entry) { return entry.second.retry && entry.second.retry_at <= now; });
        next_check_ = Clock::time_point::max();

        for (const goldsrc::player_info_t& player : players)
        {
            CSteamID user = player.m_nSteamID;
            if (!player.name[0] || !user.IsValid() || !user.BIndividualAccount())
            {
                continue;
            }

            auto entry = requests_.find(player.m_nSteamID);
            if (entry == requests_.end())
            {
                if (friends->GetMediumFriendAvatar(user) != 0)
                {
                    continue;
                }

                // Steam returns false for a known profile, including a player with no avatar.
                bool fetching = friends->RequestUserInformation(user, false);
                Request request = {now + std::chrono::seconds(30), fetching};
                entry = requests_.emplace(player.m_nSteamID, request).first;
            }

            if (entry->second.retry)
            {
                next_check_ = std::min(next_check_, entry->second.retry_at);
            }
        }
    }
} // namespace hud
