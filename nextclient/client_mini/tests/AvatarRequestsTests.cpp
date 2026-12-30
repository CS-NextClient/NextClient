#include <array>
#include <chrono>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>
#include <goldsrc/engine/client_state.h>
#include <steam/steam_api.h>

#include "hud/AvatarRequests.h"

namespace
{
    using namespace std::chrono_literals;

    struct Friends
    {
        int handle{};
        bool fetching = true;
        std::vector<uint64_t> requests;

        int GetMediumFriendAvatar(CSteamID) const
        {
            return handle;
        }

        bool RequestUserInformation(CSteamID user, bool name_only)
        {
            EXPECT_FALSE(name_only);
            requests.push_back(user.ConvertToUint64());
            return fetching;
        }
    };

    class AvatarRequestsTest : public testing::Test
    {
    protected:
        hud::AvatarRequests avatars;
        std::array<goldsrc::player_info_t, 4> players{};
        Friends friends;
        bool available = true;
        int acquisitions{};

        void Update(std::chrono::milliseconds elapsed, bool visible = true)
        {
            avatars.Update(visible, players, std::chrono::steady_clock::time_point{} + elapsed, [this] {
                ++acquisitions;
                return available ? &friends : nullptr;
            });
        }
    };

    uint64_t PlayerId(unsigned account, unsigned instance = 1)
    {
        return CSteamID(account, instance, k_EUniversePublic, k_EAccountTypeIndividual).ConvertToUint64();
    }

    goldsrc::player_info_t Player(uint64_t id)
    {
        return goldsrc::player_info_t{.name = "A", .m_nSteamID = id};
    }
} // namespace

TEST_F(AvatarRequestsTest, WaitsForVisibleScoreboardAndCoalescesUpdates)
{
    players[0] = Player(PlayerId(1));
    avatars.PlayersChanged();
    Update(0s, false);
    EXPECT_EQ(acquisitions, 0);

    players[0] = Player(PlayerId(2));
    avatars.PlayersChanged();
    avatars.PlayersChanged();
    Update(1s);
    Update(2s);

    EXPECT_EQ(acquisitions, 1);
    EXPECT_EQ(friends.requests, std::vector<uint64_t>{PlayerId(2)});
}

TEST_F(AvatarRequestsTest, SkipsVacantSlotsBotsInvalidInstancesAndNonPlayers)
{
    players[0].m_nSteamID = PlayerId(1);
    players[1] = Player(0);
    players[2] = Player(PlayerId(2, 5));
    players[3] = Player(CSteamID(3, 0, k_EUniversePublic, k_EAccountTypeGameServer).ConvertToUint64());

    Update(0s);

    EXPECT_TRUE(friends.requests.empty());
}

TEST_F(AvatarRequestsTest, RetriesWhenSteamBecomesAvailable)
{
    players.back() = Player(PlayerId(7));
    available = false;
    Update(0s);
    Update(0s);
    EXPECT_EQ(acquisitions, 1);

    available = true;
    Update(1s);
    EXPECT_EQ(friends.requests, std::vector<uint64_t>{PlayerId(7)});
}

TEST_F(AvatarRequestsTest, RosterChangesDoNotShortenTheSteamRetryDelay)
{
    available = false;

    for (int i = 0; i < 100; ++i)
    {
        avatars.PlayersChanged();
        Update(i * 10ms);
    }

    EXPECT_EQ(acquisitions, 1);
    EXPECT_TRUE(friends.requests.empty());

    players[0] = Player(PlayerId(7));
    available = true;
    Update(1s);

    EXPECT_EQ(acquisitions, 2);
    EXPECT_EQ(friends.requests, std::vector<uint64_t>{PlayerId(7)});
}

TEST_F(AvatarRequestsTest, ReopeningTheScoreboardKeepsTheSteamRetryDelay)
{
    available = false;
    Update(0s);
    Update(500ms, false);

    available = true;
    Update(999ms);
    EXPECT_EQ(acquisitions, 1);

    Update(1s);
    EXPECT_EQ(acquisitions, 2);
}

TEST_F(AvatarRequestsTest, NewConnectionDropsTheSteamRetryDelay)
{
    available = false;
    Update(0s);

    avatars.Reset();
    available = true;
    players[0] = Player(PlayerId(7));
    Update(100ms);

    EXPECT_EQ(friends.requests, std::vector<uint64_t>{PlayerId(7)});
}

TEST_F(AvatarRequestsTest, RequestsProfileEvenWhenSteamHasCachedAPlaceholder)
{
    players[0] = Player(PlayerId(42));
    friends.handle = 2;
    Update(0s);

    avatars.PlayersChanged();
    Update(1s);

    EXPECT_EQ(friends.requests, std::vector<uint64_t>{PlayerId(42)});
}

TEST_F(AvatarRequestsTest, RetriesPendingProfileWhileSteamReturnsAPlaceholder)
{
    players[0] = Player(PlayerId(42));
    Update(0s);

    friends.handle = 2;
    Update(29s);
    EXPECT_EQ(friends.requests.size(), 1u);

    friends.fetching = false;
    Update(30s);
    Update(60s);
    EXPECT_EQ(friends.requests, (std::vector<uint64_t>{PlayerId(42), PlayerId(42)}));
}

TEST_F(AvatarRequestsTest, RetriesInterruptedRequestAfterSteamReconnects)
{
    players[0] = Player(PlayerId(42));
    Update(0s);
    Update(1s, false);

    available = false;
    Update(2s);
    EXPECT_EQ(friends.requests.size(), 1u);

    available = true;
    Update(3s);
    EXPECT_EQ(friends.requests.size(), 2u);
}

TEST_F(AvatarRequestsTest, LimitsBySteamIdAcrossSlotChangesAndHiddenFrames)
{
    players[0] = players[1] = Player(PlayerId(1));
    Update(0s);

    players[0] = Player(PlayerId(2));
    avatars.PlayersChanged();
    Update(1s);
    Update(29s);
    Update(30s, false);

    EXPECT_EQ(friends.requests, (std::vector<uint64_t>{PlayerId(1), PlayerId(2)}));

    Update(30s);
    EXPECT_EQ(friends.requests, (std::vector<uint64_t>{PlayerId(1), PlayerId(2), PlayerId(1)}));

    friends.fetching = false;
    Update(31s);
    Update(60s);
    Update(90s);
    EXPECT_EQ(friends.requests.size(), 5u);
}

TEST_F(AvatarRequestsTest, DoesNotPollAnAlreadyKnownProfileWithoutAnAvatar)
{
    players[0] = Player(PlayerId(1));
    friends.fetching = false;
    Update(0s);
    Update(30s);

    avatars.PlayersChanged();
    Update(60s);

    EXPECT_EQ(friends.requests.size(), 1u);
}

TEST_F(AvatarRequestsTest, NewConnectionDropsThePreviousCooldown)
{
    players[0] = Player(PlayerId(1));
    Update(0s);

    avatars.Reset();
    Update(1s);

    EXPECT_EQ(friends.requests.size(), 2u);
}

TEST_F(AvatarRequestsTest, KeepsCooldownWhenAPlayerLeavesAndQuicklyRejoins)
{
    for (bool fetching : {false, true})
    {
        SCOPED_TRACE(fetching);
        avatars.Reset();
        friends.fetching = fetching;
        friends.requests.clear();

        players[0] = Player(PlayerId(7));
        Update(0s);

        players[0] = goldsrc::player_info_t{};
        avatars.PlayersChanged();
        Update(1s);

        players[0] = Player(PlayerId(7));
        avatars.PlayersChanged();
        Update(2s);

        EXPECT_EQ(friends.requests.size(), 1u);

        Update(30s);
        EXPECT_EQ(friends.requests.size(), 2u);
    }
}

TEST_F(AvatarRequestsTest, RechecksKnownProfileOnReturnAfterAnEarlyDeparture)
{
    for (bool visible : {true, false})
    {
        SCOPED_TRACE(visible);
        avatars.Reset();
        friends.fetching = false;
        friends.requests.clear();

        players[0] = Player(PlayerId(7));
        Update(0s);

        players[0] = goldsrc::player_info_t{};
        avatars.PlayersChanged();
        Update(1s, visible);
        EXPECT_EQ(friends.requests.size(), 1u);

        friends.fetching = true;
        players[0] = Player(PlayerId(7));
        avatars.PlayersChanged();
        Update(32s);

        EXPECT_EQ(friends.requests.size(), 2u);
    }
}

TEST_F(AvatarRequestsTest, ForgetsAnAbsentProfileAfterItsCooldown)
{
    friends.fetching = false;
    players[0] = Player(PlayerId(11));
    Update(0s);

    players[0] = goldsrc::player_info_t{};
    avatars.PlayersChanged();
    Update(31s);

    players[0] = Player(PlayerId(11));
    avatars.PlayersChanged();
    Update(32s);

    EXPECT_EQ(friends.requests.size(), 2u);
}
