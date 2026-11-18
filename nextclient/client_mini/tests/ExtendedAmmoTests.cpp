#include <array>
#include <memory>
#include <string_view>

#include <gtest/gtest.h>
#include <goldsrc/client_api.h>
#include <goldsrc/cstrike/game.h>
#include <goldsrc/engine/client_state.h>
#include <goldsrc/pmove.h>
#include <ncl_utils/scope_exit.h>

#include "hud/ExtendedAmmo.h"
#include "hud/ammo_layout.h"
#include "hud/account_layout.h"
#include "hud/stock_ammo.h"
#include "hud/vitals.h"

namespace
{
    // Player 2, AK-47, two ammo types, clip 999999, primary 876543, secondary 100000.
    constexpr std::array<unsigned char, 20> kPacket{2, 28, 4, 5, 0x3f, 0x42, 0x0f, 0, 0xff, 0x5f, 0x0d, 0, 0xa0, 0x86, 1, 0, 0, 0, 0, 0x10};

    ammo::HudContext g_Context;
    goldsrc::pfnUserMsgHook g_AmmoMessage{};

    ammo::HudContext GetContext()
    {
        return g_Context;
    }

    int HookUserMessage(const char* name, goldsrc::pfnUserMsgHook handler)
    {
        if (std::string_view(name) == "ncl_ammo_v1")
        {
            g_AmmoMessage = handler;
        }
        return 1;
    }
} // namespace

TEST(AccountLayout, KeepsWideBalanceAndChangeInsideStockRightMargin)
{
    for (int width : {320, 640, 1280})
    {
        goldsrc::SCREENINFO screen{};
        screen.iWidth = width;
        screen.iHeight = 480;
        for (int digit : {8, 16, 20})
        {
            for (int balance : {99999, 100000, 999999})
            {
                for (int delta : {0, -1000000})
                {
                    int columns = delta ? 7 : (balance >= 100000 ? 6 : 5);
                    int result = account_layout::DrawStock(screen, digit, balance, delta, 440, 480, 4, [&] {
                        int origin = screen.iWidth - (screen.iWidth > 639 ? 16 : 12) - 5 * digit;
                        EXPECT_EQ(origin + columns * digit, width - (width > 639 ? 16 : 12));
                        EXPECT_EQ(screen.iHeight, 480);
                        return 7;
                    });
                    EXPECT_EQ(result, 7);
                    EXPECT_EQ(screen.iWidth, width);
                }
            }
        }
    }
}

TEST(AccountLayout, MovesBothMoneyRowsAboveAmmoAndRestoresScreen)
{
    goldsrc::SCREENINFO screen{};
    screen.iWidth = 1280;
    screen.iHeight = 960;
    account_layout::DrawStock(screen, 16, 999999, 0, 920, 900, 4, [&] {
        EXPECT_EQ(920 - (960 - screen.iHeight), 896);
        EXPECT_EQ(screen.iWidth, 1264);
        return 1;
    });
    EXPECT_EQ(screen.iWidth, 1280);
    EXPECT_EQ(screen.iHeight, 960);
}

TEST(AccountLayout, ProtectsBothWeaponCountersAndTheSeparateSecondaryAmmoPanel)
{
    for (int height : {480, 720, 960})
    {
        for (int font : {12, 20, 25})
        {
            int primary_y = height - font - font / 2;
            int secondary_y = primary_y - font - font / 4;
            EXPECT_EQ(account_layout::AmmoTop(height, font, {}, {}, {}), height);
            EXPECT_EQ(account_layout::AmmoTop(height, font, 16, {}, {}), primary_y - 2);
            EXPECT_EQ(account_layout::AmmoTop(height, font, 16, 32, {}), secondary_y - 4);
            EXPECT_EQ(account_layout::AmmoTop(height, font, 16, 32, 8), std::min(secondary_y - 4, height - 4 * font + 8));
        }
    }
}

TEST(ExtendedAmmo, WideAmmoClearsRoundTimerAndActiveSecondaryPanel)
{
    constexpr int digit = 20, font = 24, icon_height = 24;
    goldsrc::SCREENINFO screen{};
    screen.iWidth = 640;
    screen.iHeight = 480;
    screen.charWidths[':'] = 6;
    int base = screen.iHeight - font - font / 2;
    auto shift = [&](int clip, int reserve, std::optional<int> panel) {
        ammo::Row row = ammo::LayoutRow(screen.iWidth, digit, 24, clip, reserve);
        return ammo::PrimaryRowShift(screen, font, 27, digit, row, icon_height, panel);
    };

    EXPECT_EQ(shift(106, 200, 24), 0);
    int without_panel = shift(999999, 999999, {});
    EXPECT_LE(base - without_panel + font + 4, base - 2);
    int with_panel = shift(999999, 999999, 24);
    EXPECT_LE(base - with_panel + font + 4, screen.iHeight - 4 * font + 24);
    int secondary_y = base - with_panel - font - font / 4;
    EXPECT_EQ(account_layout::AmmoTop(480, font, icon_height, 32, 24, with_panel), secondary_y - 4);

    int ammo_top = account_layout::AmmoTop(480, font, icon_height, 32, 24, with_panel);
    account_layout::DrawStock(screen, digit, 999999, -900000, 432, ammo_top, 4, [&] {
        EXPECT_LE(432 - (480 - screen.iHeight) + 4, ammo_top);
        return 1;
    });

    // A wide weapon icon on the 320 HUD can put the raised magazine into the eight-digit armor column.
    goldsrc::SCREENINFO small{};
    small.iWidth = 320;
    small.iHeight = 240;
    ammo::Row short_row = ammo::LayoutRow(320, 12, 48, 106, 200);
    EXPECT_EQ(ammo::PrimaryRowShift(small, 16, 20, 12, short_row, 16, 16), 0);
    ammo::Row small_row = ammo::LayoutRow(320, 12, 48, 999999, 999999);
    ASSERT_LT(small_row.left, vitals::kHealthX + 16 + 8 * 12 + 4);
    int small_shift = ammo::PrimaryRowShift(small, 16, 20, 12, small_row, 16, 16);
    int small_top = account_layout::AmmoTop(240, 16, 16, {}, 16, small_shift);
    vitals::ArmorRow armor = vitals::PlaceArmorRow(320, 240, 16, 20, 16, 16, 16, true, small_top);
    EXPECT_LE(std::max(armor.digits_y, armor.icon_y) + 16 + 4, small_top);

    screen.iWidth = 1280;
    EXPECT_EQ(shift(999999, 999999, 24), 0);
}

TEST(ExtendedAmmo, RegisteredUserMessageAcceptsAndClearsAmmoWithoutNegotiation)
{
    ammo::State state;
    g_Context = {&state, 2, 2, 28, false};
    g_AmmoMessage = nullptr;
    auto clear_hooks = ncl_utils::MakeScopeExit([] {
        g_Context = {};
        g_AmmoMessage = nullptr;
    });

    ammo::HookUserMessage<GetContext>(HookUserMessage);
    ASSERT_NE(g_AmmoMessage, nullptr);

    std::array<unsigned char, 20> packet = kPacket;
    EXPECT_FALSE(state.has_snapshot());
    g_AmmoMessage("ncl_ammo_v1", 19, packet.data());
    EXPECT_FALSE(state.has_snapshot());
    g_AmmoMessage("ncl_ammo_v1", 20, packet.data());
    ASSERT_NE(state.Find(2, 28), nullptr);
    EXPECT_EQ(state.Find(2, 28)->clip, 999999);
    EXPECT_EQ(state.InventoryMask(2), 1u << 28);

    std::array<unsigned char, 20> reset{};
    g_AmmoMessage("ncl_ammo_v1", reset.size(), reset.data());
    EXPECT_EQ(state.Find(2, 28), nullptr);
    EXPECT_EQ(state.InventoryMask(2), 0u);

    g_AmmoMessage("ncl_ammo_v1", packet.size(), packet.data());
    ASSERT_NE(state.Find(2, 28), nullptr);
    state.UpdateContext(3, 28, false);
    EXPECT_FALSE(state.has_snapshot());
    g_Context = {};
    g_AmmoMessage("ncl_ammo_v1", 20, packet.data());
    EXPECT_FALSE(state.has_snapshot());
}

TEST(ExtendedAmmo, DecodesCompleteCountsAndBindsPlayerAndWeapon)
{
    ammo::State state;
    ASSERT_TRUE(state.Receive(kPacket.data(), kPacket.size(), 2));
    EXPECT_EQ(state.Find(1, 28), nullptr);
    EXPECT_EQ(state.Find(2, 16), nullptr);
    const ammo::Snapshot* snapshot = state.Find(2, 28);
    ASSERT_NE(snapshot, nullptr);
    EXPECT_EQ(snapshot->clip, 999999);
    EXPECT_EQ(snapshot->primary, 876543);
    EXPECT_EQ(snapshot->secondary, 100000);
    EXPECT_EQ(snapshot->primary_type, 4);
    EXPECT_EQ(snapshot->secondary_type, 5);
}

TEST(ExtendedAmmo, RejectsMalformedPacketsWithoutChangingValidCounts)
{
    ammo::State state;
    ASSERT_TRUE(state.Receive(kPacket.data(), kPacket.size(), 2));
    EXPECT_FALSE(state.Receive(kPacket.data(), 19, 2));
    EXPECT_FALSE(state.Receive(kPacket.data(), 21, 2));
    EXPECT_FALSE(state.Receive(nullptr, 20, 2));
    for (auto [offset, invalid] :
         std::array<std::pair<int, int>, 10>{{{0, 33}, {0, 0}, {1, 0}, {1, 32}, {2, 32}, {3, 32}, {2, 0}, {3, 0}, {7, 0x80}, {15, 1}}})
    {
        auto packet = kPacket;
        packet[offset] = static_cast<unsigned char>(invalid);
        EXPECT_FALSE(state.Receive(packet.data(), packet.size(), 2)) << offset;
    }

    auto too_large = kPacket;
    too_large[4] = 0x40;
    EXPECT_FALSE(state.Receive(too_large.data(), too_large.size(), 2));
    ASSERT_NE(state.Find(2, 28), nullptr);
    EXPECT_EQ(state.Find(2, 28)->clip, 999999);
}

TEST(ExtendedAmmo, ClearsOnResetOrAfterBoundPlayerOrWeaponChanges)
{
    ammo::State state;
    ASSERT_TRUE(state.Receive(kPacket.data(), kPacket.size(), 2));
    state.UpdateContext(1, 28, false);
    state.UpdateContext(2, 28, false);
    ASSERT_NE(state.Find(2, 28), nullptr);
    state.UpdateContext(3, 28, false);
    state.UpdateContext(2, 28, false);
    EXPECT_EQ(state.Find(2, 28), nullptr);

    ASSERT_TRUE(state.Receive(kPacket.data(), kPacket.size(), 2));
    state.UpdateContext(2, 28, false);
    state.UpdateContext(2, 16, false);
    EXPECT_EQ(state.Find(2, 28), nullptr);

    ASSERT_TRUE(state.Receive(kPacket.data(), kPacket.size(), 2));
    std::array<unsigned char, 20> reset{};
    ASSERT_TRUE(state.Receive(reset.data(), reset.size(), 2));
    EXPECT_EQ(state.Find(2, 28), nullptr);
}

TEST(ExtendedAmmo, PreservesClipSentinelAndZeroReserve)
{
    ammo::State state;
    constexpr std::array<unsigned char, 20> grenade{2, 4, 12, 0, 255, 255, 255, 255};
    ASSERT_TRUE(state.Receive(grenade.data(), grenade.size(), 2));
    ASSERT_NE(state.Find(2, 4), nullptr);
    EXPECT_EQ(state.Find(2, 4)->clip, -1);
    EXPECT_EQ(state.Find(2, 4)->primary, 0);
}

TEST(ExtendedAmmo, KeepsStockAnchorsAndExpandsBothNumbersToTheLeft)
{
    ammo::Row small = ammo::LayoutRow(640, 20, 12, 4, 90);
    EXPECT_EQ(small.left, 508);
    EXPECT_EQ(small.separator_x, 538);
    EXPECT_EQ(small.reserve_x, 570);
    EXPECT_EQ(small.icon_x, 610);

    ammo::Row large = ammo::LayoutRow(640, 20, 12, 999999, 876543);
    EXPECT_EQ(large.left, 348);
    EXPECT_EQ(large.separator_x, 478);
    EXPECT_EQ(large.reserve_x, 490);
    EXPECT_EQ(large.icon_x, 610);
    ammo::Row reserve_only = ammo::LayoutRow(640, 20, 12, -1, 100000);
    EXPECT_EQ(reserve_only.reserve_x, 488);
    EXPECT_EQ(reserve_only.icon_x, 608);
}

TEST(ExtendedAmmo, StockDrawReceivesOriginalWeaponIdAndKeepsInventoryAvailable)
{
    goldsrc::cstrike::WEAPON inventory{};
    inventory.iId = 28;
    inventory.iAmmoType = 4;
    inventory.iAmmo2Type = 5;
    inventory.iClip = 1;
    auto* active = &inventory;
    int calls = 0;
    int result = ammo::DrawWithHiddenAmmo(active, [&] {
        ++calls;
        EXPECT_EQ(active->iId, 28);
        EXPECT_EQ(active->iAmmoType, 0);
        EXPECT_EQ(active->iAmmo2Type, 0);
        EXPECT_EQ(inventory.iAmmoType, 4);
        EXPECT_EQ(inventory.iAmmo2Type, 5);
        EXPECT_GT(inventory.iClip, 0);
        return 7;
    });
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(result, 7);
    EXPECT_EQ(active, &inventory);

    EXPECT_EQ(ammo::DrawWithHiddenAmmo(active, [] { return 0; }), 0);
    EXPECT_EQ(active, &inventory);
}

TEST(ExtendedAmmo, InEyeUsesTargetsAmmoWhenGameDllHidesObserversOwnWeapons)
{
    auto client = std::make_unique<goldsrc::client_state_t>();
    constexpr unsigned suit = 1u << goldsrc::cstrike::WEAPON_SUIT;
    EXPECT_TRUE(ammo::IsHudVisible(goldsrc::OBS_IN_EYE, goldsrc::cstrike::HIDEHUD_WEAPONS, 0, *client));
    EXPECT_FALSE(ammo::IsHudVisible(goldsrc::OBS_ROAMING, 0, suit, *client));
    EXPECT_FALSE(ammo::IsHudVisible(goldsrc::OBS_IN_EYE, goldsrc::cstrike::HIDEHUD_ALL, suit, *client));
    EXPECT_TRUE(ammo::IsHudVisible(goldsrc::OBS_NONE, 0, suit, *client));
    EXPECT_FALSE(ammo::IsHudVisible(goldsrc::OBS_NONE, goldsrc::cstrike::HIDEHUD_WEAPONS, suit, *client));
    EXPECT_FALSE(ammo::IsHudVisible(goldsrc::OBS_NONE, 0, 0, *client));
}

TEST(ExtendedAmmo, ActiveWeaponRowFollowsEngineIntermission)
{
    auto client = std::make_unique<goldsrc::client_state_t>();
    constexpr unsigned suit = 1u << goldsrc::cstrike::WEAPON_SUIT;

    EXPECT_TRUE(ammo::IsHudVisible(goldsrc::OBS_NONE, 0, suit, *client));
    client->intermission = 1;
    EXPECT_FALSE(ammo::IsHudVisible(goldsrc::OBS_NONE, 0, suit, *client));
    EXPECT_FALSE(ammo::IsHudVisible(goldsrc::OBS_IN_EYE, 0, suit, *client));
    client->intermission = 0;
    EXPECT_TRUE(ammo::IsHudVisible(goldsrc::OBS_NONE, 0, suit, *client));
}

TEST(ExtendedAmmo, InventoryMaskOutlivesActiveWeaponAndClearsWithOwner)
{
    ammo::State state;
    ASSERT_TRUE(state.Receive(kPacket.data(), kPacket.size(), 2));
    state.UpdateContext(2, 28, false);
    EXPECT_EQ(state.InventoryMask(2), 1u << 28);
    EXPECT_EQ(state.InventoryMask(3), 0u);
    state.UpdateContext(2, 16, false);
    EXPECT_EQ(state.Find(2, 28), nullptr);
    EXPECT_EQ(state.InventoryMask(2), 1u << 28);
    state.UpdateContext(3, 16, false);
    state.UpdateContext(2, 28, false);
    EXPECT_EQ(state.InventoryMask(2), 0u);
}

TEST(ExtendedAmmo, InventoryWithoutActiveWeaponCorrectsOnlyOwnedMenuEntriesDuringStockDraw)
{
    // Bits 1, 4, and 28 are set. The local client's weapon bits only contain 1 and 28.
    std::array<unsigned char, 20> packet{2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x12, 0, 0, 0x10};
    ammo::State state;
    ASSERT_TRUE(state.Receive(packet.data(), packet.size(), 2));
    state.UpdateContext(2, 0, false);
    ASSERT_EQ(state.Find(2, 0), nullptr);
    goldsrc::cstrike::WEAPON weapons[32]{};
    weapons[1].iFlags = 9;
    weapons[4].iFlags = 4;
    weapons[28].iFlags = 8;
    unsigned owned = (1u << 1) | (1u << 28);
    int calls = 0;
    goldsrc::cstrike::WEAPON* active = nullptr;
    int result = ammo::DrawStock(active, state.Find(2, 0) != nullptr, weapons, state.InventoryMask(2), owned, [&] {
        ++calls;
        EXPECT_EQ(active, nullptr);
        EXPECT_EQ(weapons[1].iFlags, 9);
        EXPECT_EQ(weapons[4].iFlags, 4);
        EXPECT_EQ(weapons[28].iFlags, 9);
        EXPECT_EQ(weapons[28].iClip, 0);
        return 7;
    });
    EXPECT_EQ(result, 7);
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(weapons[1].iFlags, 9);
    EXPECT_EQ(weapons[4].iFlags, 4);
    EXPECT_EQ(weapons[28].iFlags, 8);
    state.Reset();
    EXPECT_EQ(state.InventoryMask(2), 0u);
}

TEST(ExtendedAmmo, RejectsReservedInventoryBitsAndWeaponlessCounts)
{
    ammo::State state;
    auto packet = kPacket;
    packet[16] = 1;
    EXPECT_FALSE(state.Receive(packet.data(), packet.size(), 2));
    packet[16] = 0;
    packet[19] = 128;
    EXPECT_FALSE(state.Receive(packet.data(), packet.size(), 2));
    packet = kPacket;
    packet[1] = 0;
    EXPECT_FALSE(state.Receive(packet.data(), packet.size(), 2));
    packet = {};
    packet[16] = 2;
    EXPECT_FALSE(state.Receive(packet.data(), packet.size(), 2));
}

TEST(ExtendedAmmo, ObserverCanReceiveOnlyTargetsActiveCounts)
{
    ammo::State state;
    auto packet = kPacket;
    EXPECT_FALSE(state.Receive(packet.data(), packet.size(), 1));
    packet[19] = 0;
    ASSERT_TRUE(state.Receive(packet.data(), packet.size(), 1));
    state.UpdateContext(2, 28, true);
    EXPECT_NE(state.Find(2, 28), nullptr);
    EXPECT_EQ(state.InventoryMask(1), 0u);

    ASSERT_TRUE(state.Receive(kPacket.data(), kPacket.size(), 2));
    state.UpdateContext(2, 28, false);
    state.UpdateContext(2, 28, true);
    state.UpdateContext(2, 28, false);
    EXPECT_EQ(state.InventoryMask(2), 0u);
}
