#pragma once

#include <chrono>
#include <cstdint>
#include <span>
#include <unordered_map>

#include <goldsrc/engine/client_state.h>

namespace hud
{
    class AvatarRequests
    {
        using Clock = std::chrono::steady_clock;

        struct Request
        {
            Clock::time_point retry_at;
            bool retry;
        };

        std::unordered_map<uint64_t, Request> requests_;
        Clock::time_point next_check_ = Clock::time_point::min();
        Clock::time_point friends_retry_at_ = Clock::time_point::min();
        bool players_changed_{};

    public:
        void PlayersChanged();
        void Reset();

        template <class GetFriends>
        void Update(bool visible, std::span<const goldsrc::player_info_t> players, Clock::time_point now, GetFriends get_friends);

    private:
        void TrackDepartures(std::span<const goldsrc::player_info_t> players);
    };
} // namespace hud

#include "AvatarRequests.tpp"
