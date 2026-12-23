#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "hud/radar/control/Control.h"

namespace
{
    using namespace radar::control;
    using Bytes_t = std::vector<uint8_t>;

    const std::string kMaxAsset(51, 'a');
    const std::string kLongAsset(52, 'a');
    const Bytes_t kDefault = {0, 0, 0, 0, 0, 0, 0};

    class RadarControlTest : public testing::Test
    {
    protected:
        Control control;
        Recipient player = {1, 0};

        void Send(const Bytes_t& packet, double now = 1)
        {
            control.Receive(player, packet.data(), (int)packet.size(), now, [](uint16_t id) {
                return id == 301 || id == 65535 ? "radar/dot" : id == 302 ? "../bad" : nullptr;
            });
        }
    };

    void Append(Bytes_t& bytes, float value)
    {
        std::array<uint8_t, 4> word = std::bit_cast<std::array<uint8_t, 4>>(value);
        bytes.insert(bytes.end(), word.begin(), word.end());
    }

    void AddSprite(Bytes_t& bytes, uint8_t id, int priority = 0, bool upper = false, bool round = false)
    {
        bytes.insert(bytes.end(), {id, 0, 0, 0, 3, 'd', 'o', 't'});
        Append(bytes, -100);
        Append(bytes, 126);
        Append(bytes, 64);
        bytes.push_back(0);
        Append(bytes, 512);
        Append(bytes, 256);
        bytes.insert(bytes.end(), {upper, (uint8_t)priority, (uint8_t)(priority >> 8), round});
    }

    Bytes_t Packet(const Bytes_t& body, uint8_t revision = 1, uint8_t base = 0, uint8_t round = 1, uint8_t context = 1)
    {
        Bytes_t packet = {(uint8_t)(base ? 2 : 1),
                          context,
                          0,
                          0,
                          0,
                          round,
                          0,
                          0,
                          0,
                          base,
                          0,
                          0,
                          0,
                          revision,
                          0,
                          0,
                          0,
                          0,
                          0,
                          1,
                          0,
                          (uint8_t)body.size(),
                          (uint8_t)(body.size() >> 8)};
        packet.insert(packet.end(), body.begin(), body.end());
        return packet;
    }

    Bytes_t Part(const Bytes_t& packet, int index, int split)
    {
        Bytes_t part(packet.begin(), packet.begin() + 23);
        part[17] = (uint8_t)index;
        part[19] = 2;
        part.insert(part.end(), packet.begin() + (index ? split : 23), index ? packet.end() : packet.begin() + split);
        return part;
    }
} // namespace

TEST(RadarControl, AcceptsFirstSnapshotBeforeFirstPoll)
{
    Control control;
    Bytes_t packet = Packet(kDefault);
    control.Receive({1, 0}, packet.data(), (int)packet.size(), 0);
    EXPECT_EQ(control.get_context(), 1u);
    EXPECT_EQ(control.get_revision(), 1u);
    EXPECT_TRUE(control.Poll({1, 0}, 4).empty());
}

TEST(RadarControl, StaysSilentWithoutRadarMessages)
{
    Control control;
    EXPECT_TRUE(control.Poll({}, 0).empty());
    EXPECT_TRUE(control.Poll({2, 0}, 4).empty());
    EXPECT_TRUE(control.Poll({3, 4}, 12).empty());
    EXPECT_FALSE(control.is_recovering());

    Bytes_t packet = Packet(kDefault);
    control.Receive({3, 4}, packet.data(), (int)packet.size(), 13);
    EXPECT_EQ(control.get_context(), 1u);
    control.ResetMap();
    EXPECT_TRUE(control.Poll({1, 0}, 21).empty());
    EXPECT_EQ(control.get_context(), 0u);
}

TEST_F(RadarControlTest, ClearsOverridesAndPartialSnapshotUntilRendererReturns)
{
    EXPECT_TRUE(control.Poll(player, 0, false).empty());
    EXPECT_TRUE(control.Poll(player, 1, true).empty());
    Send(Packet({2, 4, 0, 0, 0, 0, 0}));
    ASSERT_TRUE(control.get_state().OverridesStock());
    Send(Part(Packet(kDefault, 1, 0, 1, 2), 0, 26));

    EXPECT_TRUE(control.Poll(player, 2, false).empty());
    EXPECT_FALSE(control.get_state().OverridesStock());
    EXPECT_EQ(control.get_context(), 0u);
    EXPECT_TRUE(control.Poll(player, 6, false).empty());

    EXPECT_EQ(control.Poll(player, 7, true), "radar_req resync 0 0");
    Send(Packet(kDefault, 1, 0, 1, 2), 8);
    EXPECT_EQ(control.get_context(), 0u);
    Send(Packet(kDefault, 1, 0, 1, 3), 9);
    EXPECT_EQ(control.get_context(), 3u);
    EXPECT_TRUE(control.Poll(player, 10, true).empty());
}

TEST_F(RadarControlTest, RequestsRecoveryOnlyAfterAnIncompleteInitialSnapshot)
{
    Bytes_t packet = Packet(kDefault);
    Send(Part(packet, 0, 26));
    EXPECT_TRUE(control.Poll(player, 2).empty());
    EXPECT_EQ(control.Poll(player, 5), "radar_req resync 0 0");
    Send(packet, 6);
    EXPECT_EQ(control.get_context(), 1u);
    EXPECT_TRUE(control.Poll(player, 10).empty());
}

TEST_F(RadarControlTest, PublishedByteExamplesAndRoundTransition)
{
    Send({1, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 7, 0, 0, 0, 0, 0, 0, 0, 0});
    ASSERT_EQ(control.get_revision(), 1u);
    Send({2, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 1, 0, 9, 0, 1, 0, 5, 1, 0, 0, 0, 0, 1});
    ASSERT_TRUE(control.get_state().cover);
    EXPECT_EQ(control.get_state().cover->color, ncl_math::Color(0, 0, 0));
    Send(Packet({0, 0}, 3, 2, 2));
    EXPECT_FALSE(control.get_state().cover);
    EXPECT_EQ(control.get_round(), 2u);
    Send(Packet({0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, 4));
    EXPECT_FALSE(control.get_state().cover);
    EXPECT_EQ(control.get_revision(), 3u);
}

TEST_F(RadarControlTest, MultiPartSnapshotSortsSpritesAndOverridesNames)
{
    Bytes_t body = {2, 3};
    Append(body, 1024);
    Append(body, 2048);
    body.insert(body.end(), {0, 0, 5, 0});
    AddSprite(body, 5, -4, true);
    AddSprite(body, 4, 1);
    AddSprite(body, 3, 0);
    AddSprite(body, 2, -2, false, true);
    AddSprite(body, 1, 0);
    body.push_back(0);
    Bytes_t packet = Packet(body);
    Send(Part(packet, 0, 192));
    EXPECT_TRUE(control.get_state().sprites.empty());
    Send(Part(packet, 1, 192));
    const State& state = control.get_state();
    EXPECT_TRUE(state.policy.ShouldShowName(1, false));
    EXPECT_EQ(state.policy.min_span, 1024);
    EXPECT_EQ(state.policy.max_span, 2048);
    ASSERT_EQ(state.sprites.size(), 5u);
    EXPECT_EQ(state.sprites[0].id, 2u);
    EXPECT_EQ(state.sprites[1].id, 1u);
    EXPECT_EQ(state.sprites[2].id, 3u);
    EXPECT_EQ(state.sprites[3].id, 4u);
    EXPECT_EQ(state.sprites[4].id, 5u);

    Bytes_t update = {4, 0, 1, 1, 0, 3};
    AddSprite(update, 1, 30, true);
    update.insert(update.end(), {4, 3, 0, 0, 0, 4, 3, 0, 0, 0});
    Send(Packet(update, 2, 1, 2));
    EXPECT_FALSE(state.policy.ShouldShowName(1, true));
    ASSERT_EQ(state.sprites.size(), 3u);
    EXPECT_EQ(state.sprites.back().id, 1u);
    EXPECT_EQ(state.sprites.back().priority, 30);
}

TEST(RadarControl, IndividualVisibilitySuppressesStockButNeedsAMapForTheHudZone)
{
    State state;
    state.policy.player_visibility[3].name = Visibility::Hide;
    EXPECT_TRUE(state.OverridesStock());
    EXPECT_TRUE(state.is_map_required());

    state.policy.player_visibility[3].marker = Visibility::Hide;
    EXPECT_TRUE(state.OverridesStock());
    EXPECT_TRUE(state.is_map_required());

    state.cover.emplace().color.a = 90;
    EXPECT_FALSE(state.is_map_required());
    EXPECT_FALSE(state.ObscuresMap());

    state.cover.reset();
    state.policy.signal = Signal::HidePlayers;
    EXPECT_FALSE(state.is_map_required());
    EXPECT_FALSE(state.ObscuresMap());

    state.policy.signal = Signal::Interference;
    EXPECT_FALSE(state.is_map_required());
    EXPECT_TRUE(state.ObscuresMap());
}

TEST_F(RadarControlTest, PlayerOverridesAcceptANameWithoutRevealingAPosition)
{
    Send(Packet({0x81, 0, 1, 7, 8, 0, 0, 0, 0, 0}));
    ASSERT_EQ(control.get_revision(), 1u);
    EXPECT_TRUE(control.get_state().OverridesStock());
    const Policy& policy = control.get_state().policy;
    EXPECT_FALSE(policy.player_positions[7]);
    EXPECT_TRUE(policy.ShouldShowName(7, false));
    EXPECT_FALSE(policy.ShouldShowName(2, true));

    Send(Packet({1, 0, 1, 0x82, 0, 1, 7, 4}, 2, 1));
    EXPECT_FALSE(policy.ShouldShowName(7, true));
    EXPECT_TRUE(policy.ShouldShowName(2, false));

    Send(Packet({1, 0, 1, 0, 0}, 3, 2));
    EXPECT_FALSE(control.get_state().OverridesStock());
    EXPECT_TRUE(policy.ShouldShowName(7, true));
    EXPECT_FALSE(policy.ShouldShowName(7, false));
}

TEST_F(RadarControlTest, PlayerOverridesSurvivePositionUpdatesAndResetIndependently)
{
    Bytes_t body = {0x82, 128, 1, 3};
    Append(body, 12);
    Append(body, 42);
    Append(body, 1);
    body.insert(body.end(), {2, 3, 6, 32, 9, 0, 0, 0, 0, 0});
    Send(Packet(body));
    ASSERT_EQ(control.get_revision(), 1u);
    const Policy& policy = control.get_state().policy;
    ASSERT_TRUE(policy.player_positions[3]);
    EXPECT_EQ(policy.player_positions[3]->y, 42);
    EXPECT_FALSE(policy.is_player_hidden(3, 1));
    EXPECT_FALSE(policy.ShouldShowName(3, true));
    EXPECT_TRUE(policy.is_player_hidden(32, 1));
    EXPECT_FALSE(policy.is_player_hidden(32, 32));
    EXPECT_FALSE(policy.ShouldShowName(32, true));

    Send(Packet({1, 0, 7, 0}, 2, 1));
    ASSERT_EQ(control.get_revision(), 2u);
    EXPECT_FALSE(policy.player_positions[3]);
    EXPECT_FALSE(policy.ShouldShowName(3, true));
    EXPECT_TRUE(policy.is_player_hidden(32, 1));

    Send(Packet({1, 0, 1, 0x80, 0, 2, 3, 2, 32, 8}, 3, 2));
    ASSERT_EQ(control.get_revision(), 3u);
    EXPECT_TRUE(policy.ShouldShowName(3, true));
    EXPECT_FALSE(policy.is_player_hidden(32, 1));
    EXPECT_TRUE(policy.ShouldShowName(32, false));
}

TEST_F(RadarControlTest, AcceptsOverridesForEverySlot)
{
    Bytes_t body = {0x80, 0, kRadarMaxPlayers};
    for (uint8_t slot = 1; slot <= kRadarMaxPlayers; ++slot)
    {
        body.insert(body.end(), {slot, 5});
    }
    body.resize(body.size() + 5);
    Send(Packet(body));
    ASSERT_EQ(control.get_revision(), 1u);
    for (int slot = 1; slot <= kRadarMaxPlayers; ++slot)
    {
        EXPECT_TRUE(control.get_state().policy.is_player_hidden(slot, 0));
    }
}

TEST_F(RadarControlTest, UnknownGoalTypeAndEmptyListAreDistinctFromLocal)
{
    Send(Packet({0, 0, 2, 0, 1, 0, 1, 0, 0, 99, 0, 1, 0, 0, 0, 0, 0}));
    ASSERT_TRUE(control.get_state().sites);
    EXPECT_TRUE(control.get_state().sites->empty());

    Bytes_t update = {1, 0, 2, 1, 0, 1, 1, 0, 5, 0, 0, 0};
    Append(update, 42);
    Append(update, 14);
    Append(update, -2);
    update.insert(update.end(), {1, 'B'});
    Send(Packet(update, 2, 1));
    ASSERT_EQ(control.get_state().sites->size(), 1u);
    EXPECT_EQ(control.get_state().sites->front().label, "B");
    EXPECT_EQ(control.get_state().sites->front().position.x, 42);
    EXPECT_EQ(control.get_state().sites->front().position.y, 14);
    EXPECT_EQ(control.get_state().sites->front().position.z, -2);
    Send(Packet({1, 0, 2, 1, 0, 0}, 3, 2));
    EXPECT_FALSE(control.get_state().sites);
}

TEST_F(RadarControlTest, KeepsLastGoodStateOnGapAndWaitsForSnapshot)
{
    Send(Packet(kDefault));
    Send(Packet({1, 0, 5, 1, 20, 40, 60, 0, 0}, 3, 2));
    EXPECT_EQ(control.Poll(player, 1), "radar_req resync 1 1");
    Send(Packet({1, 0, 5, 1, 20, 40, 60, 0, 0}, 2, 1));
    EXPECT_TRUE(control.Poll(player, 2).empty());
    EXPECT_EQ(control.get_revision(), 1u);
    EXPECT_FALSE(control.get_state().cover);
    Send(Packet(kDefault, 3));
    Send(Packet({1, 0, 5, 1, 20, 40, 60, 0, 0}, 4, 3));
    ASSERT_TRUE(control.get_state().cover);
    Send(Packet({2, 0, 5, 0, 255}, 5, 4));
    EXPECT_EQ(control.get_revision(), 4u);
    EXPECT_TRUE(control.is_recovering());
    EXPECT_TRUE(control.get_state().cover);
}

TEST_F(RadarControlTest, SpriteUpdatesUnderCoverSurviveRemovalOfTheCover)
{
    Send(Packet({0, 0, 0, 0, 0, 0, 1, 200, 150, 100, 3, 'f', 'o', 'g', 0}));
    ASSERT_TRUE(control.get_state().cover);
    EXPECT_EQ(control.get_state().cover->asset, "fog");
    EXPECT_EQ(control.get_state().cover->color, ncl_math::Color(200, 150, 100));

    Bytes_t update = {2, 0, 3};
    AddSprite(update, 8);
    update.push_back(3);
    AddSprite(update, 8, 77, true);
    Send(Packet(update, 2, 1));
    ASSERT_TRUE(control.get_state().cover);
    Send(Packet({1, 0, 5, 0}, 3, 2));
    EXPECT_FALSE(control.get_state().cover);
    ASSERT_EQ(control.get_state().sprites.size(), 1u);
    EXPECT_EQ(control.get_state().sprites.front().priority, 77);
    EXPECT_TRUE(control.get_state().sprites.front().upper);
}

TEST(RadarControl, RestoresSignalUnderRoundCover)
{
    Control control;
    auto receive = [&](const Bytes_t& packet) { control.Receive({}, packet.data(), (int)packet.size(), 1); };
    const State& state = control.get_state();
    receive(Packet({2, 4, 0, 0, 0, 0, 0}));
    EXPECT_EQ(state.policy.signal, Signal::HidePlayers);
    EXPECT_TRUE(state.OverridesStock());
    EXPECT_FALSE(state.ObscuresMap());
    EXPECT_TRUE(state.policy.ShouldShowName(1, false));

    Bytes_t update = {1, 0, 1, 1, 11};
    Append(update, 1100);
    Append(update, 3200);
    receive(Packet(update, 2, 1));
    EXPECT_EQ(state.policy.signal, Signal::Interference);
    EXPECT_TRUE(state.ObscuresMap());
    EXPECT_EQ(state.policy.min_span, 1100);
    EXPECT_EQ(state.policy.max_span, 3200);

    receive(Packet({1, 0, 5, 2, 10, 20, 30, 0, 1}, 3, 2));
    ASSERT_TRUE(state.cover);
    EXPECT_TRUE(state.cover->keep_border);
    EXPECT_EQ(state.cover->color, ncl_math::Color(10, 20, 30));
    receive(Packet({1, 0, 1, 0, 0}, 4, 3));
    EXPECT_EQ(state.policy.signal, Signal::Normal);
    EXPECT_TRUE(state.ObscuresMap());
    receive(Packet({0, 0}, 5, 4, 2));
    EXPECT_FALSE(state.cover);
    EXPECT_FALSE(state.OverridesStock());
    EXPECT_FALSE(state.ObscuresMap());
}

TEST(RadarControl, ExtendedPolicyReplacesColorsAndCompositesAnimatedCover)
{
    Control control;
    auto receive = [&](const Bytes_t& packet) { control.Receive({}, packet.data(), (int)packet.size(), 1); };
    const State& state = control.get_state();
    receive(Packet({2, 56, 1, 1, 0, 87, 255, 0, 0, 0, 0, 4, 1, 2, 3, 128, 3, 'd', 'o', 't', 2, 0, 0, 32, 65}));
    ASSERT_TRUE(state.cover);
    EXPECT_EQ(state.cover->fps, 10.0f);
    EXPECT_EQ(state.cover->color, ncl_math::Color(1, 2, 3, 128));
    EXPECT_TRUE(state.cover->keep_border);
    EXPECT_FALSE(state.is_cover_opaque());
    EXPECT_TRUE(state.ObscuresMap());
    EXPECT_TRUE(state.policy.show_self);
    EXPECT_EQ(state.policy.colors[1], ncl_math::Color(0, 87, 255));
    EXPECT_FALSE(state.policy.colors[2]);

    receive(Packet({1, 0, 1, 2, 20}, 2, 1));
    EXPECT_EQ(state.policy.signal, Signal::HidePlayers);
    EXPECT_TRUE(state.policy.show_self);
    EXPECT_FALSE(state.ObscuresMap());
    EXPECT_FALSE(state.policy.colors[1]);
    receive(Packet({1, 0, 5, 3, 1, 2, 3, 0, 0, 0}, 3, 2));
    ASSERT_TRUE(state.cover);
    EXPECT_FALSE(state.cover->keep_border);
    EXPECT_EQ(state.cover->color.a, 0);
    EXPECT_EQ(state.cover->fps, 0.0f);
    receive(Packet({1, 0, 1, 0, 0}, 4, 3));
    EXPECT_FALSE(state.policy.show_self);
    EXPECT_FALSE(control.is_recovering());
}

TEST_F(RadarControlTest, SinglePlaybackKeepsItsStartThroughSnapshotsAndRestartsOnReassignment)
{
    Bytes_t body = {0, 0, 0, 0, 1, 0};
    AddSprite(body, 9);
    body.back() = 2 | 64;
    Append(body, 2.0f);
    body.insert(body.end(), {7, 0, 0, 0, 1, 20, 30, 40, 3, 'd', 'o', 't', 2 | 128});
    Append(body, 4.0f);
    body.insert(body.end(), {8, 0, 0, 0});
    auto receive = [&](int revision, float time) {
        Bytes_t packet = Packet(body, revision);
        control.Receive(player, packet.data(), (int)packet.size(), 1, nullptr, time);
    };
    receive(1, 10.0f);
    const State& state = control.get_state();
    ASSERT_EQ(state.sprites.size(), 1u);
    ASSERT_TRUE(state.cover);
    EXPECT_EQ(state.sprites[0].playback.mode, PlayMode::Once);
    EXPECT_EQ(state.cover->playback.mode, PlayMode::OnceHide);
    receive(2, 15.0f);
    EXPECT_EQ(state.sprites[0].playback.start, 10.0f);
    EXPECT_EQ(state.cover->playback.start, 10.0f);
    body[body.size() - 4] = 9;
    receive(3, 20.0f);
    EXPECT_EQ(state.sprites[0].playback.start, 10.0f);
    EXPECT_EQ(state.cover->playback.start, 20.0f);
    body[body.size() - 9] = 2 | 192;
    receive(4, 25.0f);
    EXPECT_TRUE(control.is_recovering());
    EXPECT_EQ(control.get_revision(), 3u);
}

TEST_F(RadarControlTest, ReadsScaleAfterPinnedSpriteYaw)
{
    Bytes_t body = {0, 0, 0, 0, 1, 0};
    AddSprite(body, 9);
    body.back() = 8 | 16 | 32;
    Append(body, 90);
    Append(body, 0.5f);
    body.push_back(0);
    Send(Packet(body));
    ASSERT_EQ(control.get_state().sprites.size(), 1u);
    EXPECT_EQ(control.get_state().sprites[0].yaw, 90);
    EXPECT_EQ(control.get_state().sprites[0].pin_scale, 0.5f);
    EXPECT_FALSE(control.is_recovering());
}

TEST_F(RadarControlTest, RejectsInvalidPinScale)
{
    for (float scale : {0.0f, -1.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN(), 1.0f})
    {
        Control receiver;
        Bytes_t body = {0, 0, 0, 0, 1, 0};
        AddSprite(body, 9);
        body.back() = scale == 1.0f ? 32 : 32 | 8;
        Append(body, scale);
        body.push_back(0);
        Bytes_t packet = Packet(body);
        receiver.Receive(player, packet.data(), (int)packet.size(), 1);
        EXPECT_TRUE(receiver.is_recovering());
        EXPECT_TRUE(receiver.get_state().sprites.empty());
    }
}

TEST_F(RadarControlTest, PreservesUnsignedFramesAndAssetIdsAndSignedPriority)
{
    Bytes_t body = {0, 0, 0, 0, 1, 0};
    AddSprite(body, 9, -32768);
    body.back() = 4;
    body.insert(body.end(), {0, 128, 1, 1, 2, 3, 3, 'd', 'o', 't', 4, 255, 255});
    Send(Packet(body));
    const State& state = control.get_state();
    ASSERT_EQ(state.sprites.size(), 1u);
    EXPECT_EQ(state.sprites[0].priority, -32768);
    EXPECT_EQ(state.sprites[0].frame, 32768);
    ASSERT_TRUE(state.cover);
    EXPECT_EQ(state.cover->frame, 65535);

    Send(Packet({0, 0, 0, 0, 0, 0, 1, 1, 2, 3, 255, 255, 255, 0}, 2));
    EXPECT_EQ(control.get_revision(), 2u);
    ASSERT_TRUE(state.cover);
    EXPECT_EQ(state.cover->asset, "radar/dot");
}

TEST_F(RadarControlTest, AssetNamesMustFitTheEngineSpritePath)
{
    for (bool registered : {false, true})
    {
        auto receive = [&](uint8_t length, uint8_t revision) {
            Bytes_t body = {1, 0, 5, 1, 10, 20, 30};
            if (registered)
            {
                body.insert(body.end(), {255, length, 0});
            }
            else
            {
                body.push_back(length);
                body.insert(body.end(), length, 'a');
            }
            body.push_back(0);

            Bytes_t packet = Packet(body, revision, revision - 1);
            control.Receive(player, packet.data(), (int)packet.size(), 1, [](uint16_t id) {
                return id == 51 ? kMaxAsset.c_str() : kLongAsset.c_str();
            });
        };

        control = {};
        Send(Packet(kDefault));
        receive(51, 2);
        ASSERT_TRUE(control.get_state().cover);
        ASSERT_EQ(control.get_state().cover->asset.size(), 51u);
        receive(52, 3);
        EXPECT_TRUE(control.is_recovering());
        EXPECT_EQ(control.get_revision(), 2u);
        ASSERT_TRUE(control.get_state().cover);
        EXPECT_EQ(control.get_state().cover->asset.size(), 51u);
    }
}

TEST_F(RadarControlTest, TrackingPreservesManualFieldsAndReplacesPlayerPositions)
{
    player = {3, 4};
    Bytes_t body = {0, 224, 1, 4, 9, 8, 7, 3, 0, 11, 12, 13, 1, 21, 22, 23, 2, 31, 32, 33, 1, 3};
    Append(body, 11);
    Append(body, 22);
    Append(body, 33);
    body.insert(body.end(), {0, 0, 1, 0});
    AddSprite(body, 9);
    body.back() = 28;
    body.insert(body.end(), {7, 0});
    Append(body, 90);
    body.insert(body.end(), {1, 1, 2, 3, 255, 45, 1, 4, 1, 0});
    Send(Packet(body));
    const State& state = control.get_state();
    ASSERT_EQ(state.sprites.size(), 1u);
    EXPECT_EQ(state.sprites[0].frame, 7);
    EXPECT_TRUE(state.sprites[0].pin_to_edge);
    EXPECT_EQ(state.sprites[0].pin_scale, 1.0f);
    EXPECT_EQ(state.sprites[0].yaw, 90);
    ASSERT_TRUE(state.cover);
    EXPECT_EQ(state.cover->frame, 1);
    EXPECT_EQ(state.cover->asset, "radar/dot");
    EXPECT_EQ(state.policy.MarkerColor(0, RadarTeam::Spectator, true), ncl_math::Color(11, 12, 13));
    EXPECT_EQ(state.policy.MarkerColor(3, RadarTeam::Terrorist, true), ncl_math::Color(11, 12, 13));
    EXPECT_EQ(state.policy.MarkerColor(3, RadarTeam::Terrorist, false), ncl_math::Color(21, 22, 23));
    EXPECT_EQ(state.policy.MarkerColor(2, RadarTeam::CounterTerrorist, false), ncl_math::Color(31, 32, 33));
    EXPECT_EQ(state.policy.MarkerColor(4, RadarTeam::CounterTerrorist, true), ncl_math::Color(9, 8, 7));
    ASSERT_TRUE(state.policy.player_positions[3]);
    EXPECT_EQ(state.policy.player_positions[3]->y, 22);
    Send(Packet({2, 0, 6, 9, 0, 0, 0, 2, 0, 0, 52, 67, 7, 0}, 2, 1));
    EXPECT_EQ(state.sprites[0].position.x, -100);
    EXPECT_EQ(state.sprites[0].yaw, 180);
    EXPECT_FALSE(state.policy.player_positions[3]);
    Bytes_t move = {1, 0, 6, 9, 0, 0, 0, 1};
    Append(move, 28);
    Append(move, 29);
    Append(move, 30);
    Send(Packet(move, 3, 2));
    EXPECT_EQ(state.sprites[0].position.z, 30);
    EXPECT_EQ(state.sprites[0].yaw, 180);
    move[7] = 3;
    Append(move, -45);
    Send(Packet(move, 4, 3));
    EXPECT_EQ(state.sprites[0].yaw, -45);
    move[7] = 4;
    Send(Packet(move, 5, 4));
    EXPECT_TRUE(control.is_recovering());
    EXPECT_EQ(control.get_revision(), 4u);
}

TEST_F(RadarControlTest, EnforcesSpriteCapacityAndAcceptsNewerReplacementDuringTransfer)
{
    Send(Part(Packet(kDefault), 0, 26));
    Send(Packet(kDefault, 2));
    ASSERT_EQ(control.get_revision(), 2u);
    for (uint8_t id = 1; id <= 65; ++id)
    {
        Bytes_t update = {1, 0, 3};
        AddSprite(update, id);
        Send(Packet(update, id + 2, id + 1));
        EXPECT_EQ(control.is_recovering(), id > 64);
    }
    EXPECT_EQ(control.get_state().sprites.size(), 64u);
    EXPECT_EQ(control.get_revision(), 66u);
}

TEST_F(RadarControlTest, RejectsInvalidTrackingFieldsAtomically)
{
    for (Bytes_t update : std::vector<Bytes_t>{
             {1, 0, 1, 0, 64, 1, 3, 1, 2, 3},
             {1, 0, 1, 0, 64, 2, 1, 1, 2, 3, 1, 4, 5, 6},
             {1, 0, 7, 1, 0},
             {1, 0, 5, 1, 1, 1, 1, 255, 46, 1, 0},
             {1, 0, 5, 1, 1, 1, 1, 255, 47, 1, 0},
             {1, 0, 5, 1, 1, 1, 1, 255, 45, 1, 6, 0, 0},
             {1, 0, 6, 7, 0, 0, 0, 1}
         })
    {
        Send(Packet(kDefault));
        Send(Packet(update, 2, 1));
        EXPECT_TRUE(control.is_recovering());
        EXPECT_EQ(control.get_revision(), 1u);
    }
}

TEST_F(RadarControlTest, AnimatedRoundSpriteExpiresAndInvalidAnimationIsRejected)
{
    Send(Packet(kDefault));
    Bytes_t body = {1, 0, 3};
    AddSprite(body, 3);
    body.back() = 3;
    Append(body, 12.5f);
    Send(Packet(body, 2, 1));
    ASSERT_EQ(control.get_state().sprites.size(), 1u);
    EXPECT_EQ(control.get_state().sprites.front().fps, 12.5f);
    Send(Packet({0, 0}, 3, 2, 2));
    EXPECT_TRUE(control.get_state().sprites.empty());
    body.resize(body.size() - 4);
    Append(body, std::numeric_limits<float>::infinity());
    Send(Packet(body, 4, 3, 2));
    EXPECT_TRUE(control.is_recovering());
    EXPECT_TRUE(control.get_state().sprites.empty());
}

TEST_F(RadarControlTest, RejectsBrokenSignalUpdatesAndRetainsLastSnapshot)
{
    Send(Packet({0, 8, 0, 0, 0, 0, 2, 12, 25, 45, 3, 'd', 'o', 't', 0}));
    ASSERT_TRUE(control.get_state().cover);
    EXPECT_TRUE(control.get_state().cover->keep_border);
    Bytes_t bad = {1, 0, 1, 1, 7};
    Append(bad, 2000);
    Append(bad, 1000);
    Send(Packet(bad, 2, 1));
    EXPECT_TRUE(control.is_recovering());
    EXPECT_EQ(control.get_state().policy.signal, Signal::Interference);
    Send(Packet({0, 4, 0, 0, 0, 0, 1, 12, 25, 45, 0, 0}, 2));
    ASSERT_TRUE(control.get_state().cover);
    EXPECT_FALSE(control.get_state().cover->keep_border);
    EXPECT_EQ(control.Poll({2, 0}, 2), "radar_req resync 0 0");
    EXPECT_FALSE(control.get_state().OverridesStock());
}

TEST_F(RadarControlTest, RejectsImpossibleHeadersAndTruncatedTransfers)
{
    for (auto [offset, value] :
         std::vector<std::pair<int, uint8_t>>{{0, 3}, {1, 0}, {5, 0}, {9, 1}, {13, 0}, {17, 1}, {19, 0}, {20, 5}, {21, 0}, {21, 8}})
    {
        Send(Packet(kDefault));
        Bytes_t bad = Packet(kDefault, 2);
        bad[offset] = value;
        Send(bad);
        EXPECT_TRUE(control.is_recovering()) << offset;
        EXPECT_EQ(control.get_revision(), 1u);
    }

    Send(Packet(kDefault));
    Send(Bytes_t(193));
    EXPECT_TRUE(control.is_recovering());
    Send(Packet(kDefault));
    Send(Packet({0, 0}, 2, 1, 3));
    EXPECT_TRUE(control.is_recovering());
    Send(Packet(kDefault));
    Send(Part(Packet(kDefault, 2), 0, 25));
    EXPECT_EQ(control.Poll(player, 5), "radar_req resync 1 1");
    EXPECT_TRUE(control.Poll(player, 6).empty());
    EXPECT_EQ(control.Poll(player, 9), "radar_req resync 1 1");
}

TEST_F(RadarControlTest, RejectsInvalidKnownFieldsTrailingBytesAndDuplicates)
{
    Bytes_t duplicate = {0, 0, 0, 0, 2, 0};
    AddSprite(duplicate, 1);
    AddSprite(duplicate, 1);
    duplicate.push_back(0);
    Bytes_t invalid_label = {0, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 0, 0};
    invalid_label.resize(25);
    invalid_label.insert(invalid_label.end(), {2, 0xc0, 0x80, 0, 0, 0});
    std::vector<Bytes_t> invalid = {
        duplicate,
        invalid_label,
        {0, 0, 0, 128, 0, 0, 0},
        {0, 0, 0, 0, 255, 255, 0},
        {0, 0, 1, 0, 1, 0, 1, 0, 128, 0, 0, 0},
        {3, 0, 0, 0, 0, 0, 0},
        {0x83, 0, 1, 1, 1, 0, 0, 0, 0, 0},
        {0x80, 0, 0, 0, 0, 0, 0, 0},
        {0x80, 0, kRadarMaxPlayers + 1, 1, 1, 0, 0, 0, 0, 0},
        {0x80, 0, 2, 1, 1, 1, 4, 0, 0, 0, 0, 0},
        {0x80, 0, 1, 0, 1, 0, 0, 0, 0, 0},
        {0x80, 0, 1, kRadarMaxPlayers + 1, 1, 0, 0, 0, 0, 0},
        {0x80, 0, 1, 1, 0, 0, 0, 0, 0, 0},
        {0x80, 0, 1, 1, 3, 0, 0, 0, 0, 0},
        {0x80, 0, 1, 1, 12, 0, 0, 0, 0, 0},
        {0x80, 0, 1, 1, 16, 0, 0, 0, 0, 0},
        {0x80, 0, 1, 1},
        {0, 12, 0, 0, 0, 0, 0},
        {0, 16, 0, 0, 0, 0, 0},
        {0, 64, 0, 0, 0, 0, 0},
        {0, 32, 1, 0, 10, 20, 30, 0, 0, 0, 0, 0},
        {0, 32, 2, 1, 10, 20, 30, 1, 3, 2, 1, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 5, 1, 2, 3, 128, 0, 0},
        {0, 0, 0, 0, 0, 0, 3, 10, 20, 30, 0, 0},
        {0, 0, 2, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 2, '/', '.', 1},
        {0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0}
    };
    for (float value : {0.0f, -1.0f, 501.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
    {
        Bytes_t policy = {1, 3};
        Append(policy, value);
        Append(policy, 500);
        policy.resize(15);
        invalid.push_back(policy);
    }
    for (const Bytes_t& body : invalid)
    {
        SCOPED_TRACE(testing::PrintToString(body));
        Send(Packet(kDefault));
        ASSERT_FALSE(control.is_recovering());
        Send(Packet(body, 2));
        EXPECT_TRUE(control.is_recovering());
        EXPECT_EQ(control.get_revision(), 1u);
    }
}

TEST_F(RadarControlTest, RetiresTeamObserverAndMapContextsIncludingPartialData)
{
    Send(Packet(kDefault));
    Send(Part(Packet(kDefault, 1, 0, 1, 2), 0, 26));
    player = {2, 0};
    EXPECT_EQ(control.Poll(player, 2), "radar_req resync 0 0");
    Send(Packet(kDefault, 1, 0, 1, 2));
    EXPECT_EQ(control.get_context(), 0u);
    Send(Packet(kDefault, 1, 0, 1, 3));
    ASSERT_EQ(control.get_context(), 3u);
    player = {2, 4};
    EXPECT_EQ(control.Poll(player, 3), "radar_req resync 0 0");
    EXPECT_EQ(control.get_context(), 0u);
    Send(Packet(kDefault, 1, 0, 1, 4));
    control.ResetMap();
    EXPECT_TRUE(control.Poll(player, 4).empty());
    Send(Packet(kDefault, 1, 0, 1, 4));
    EXPECT_EQ(control.get_context(), 0u);
    Send(Packet(kDefault, 1, 0, 1, 5));
    EXPECT_EQ(control.get_context(), 5u);
}

TEST_F(RadarControlTest, RejectsWrongPartLengthOrderHeaderAndLateCompletion)
{
    Bytes_t packet = Packet(kDefault);
    Send(Part(packet, 1, 25));
    EXPECT_TRUE(control.is_recovering());
    Send(Part(packet, 0, 25));
    Send(Part(packet, 1, 26));
    EXPECT_EQ(control.get_revision(), 0u);
    Send(packet);
    Send(Part(Packet(kDefault, 2), 0, 25));
    Send(Part(Packet(kDefault, 3), 1, 25));
    EXPECT_TRUE(control.is_recovering());
    Send(packet);
    Send(Part(Packet(kDefault, 2), 0, 25));
    Send(Part(Packet(kDefault, 2), 1, 25), 6);
    EXPECT_EQ(control.Poll(player, 6), "radar_req resync 1 1");
    EXPECT_EQ(control.get_revision(), 1u);
}
