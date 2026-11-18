#include <array>
#include <optional>
#include <string>

#include <gtest/gtest.h>

#include "hud/account_layout.h"
#include "hud/vitals.h"

TEST(HudArmor, UsesOnlyDigitSpritesForLargeValues)
{
    for (int amount : {0, 999, 1000, 1100, 32767, 32768, 65536, 99999999})
    {
        std::string digits;
        vitals::Number number(amount);
        for (char digit : number.get_text())
        {
            ASSERT_GE(digit, '0');
            ASSERT_LE(digit, '9');
            digits.push_back(digit);
        }
        EXPECT_EQ(digits, std::to_string(amount));
    }
    EXPECT_EQ(vitals::Number(100000000).get_text(), "99999999");
}

TEST(HudArmor, ReadsFullCountAndEquipmentTogether)
{
    using vitals::ReadArmor;
    std::array<unsigned char, 5> bytes{0, 0, 1, 0, 1};
    auto armor = ReadArmor(bytes.data(), bytes.size());
    ASSERT_TRUE(armor);
    EXPECT_EQ(armor->amount, 65536);
    EXPECT_EQ(armor->type, 1);
    EXPECT_FALSE(ReadArmor(bytes.data(), 4));
    EXPECT_FALSE(ReadArmor(bytes.data(), 6));
    bytes[4] = 2;
    EXPECT_FALSE(ReadArmor(bytes.data(), bytes.size()));
    bytes = {0xff, 0xe0, 0xf5, 0x05, 0};
    auto maximum = ReadArmor(bytes.data(), bytes.size());
    ASSERT_TRUE(maximum);
    EXPECT_EQ(maximum->amount, 99999999);
    bytes = {0, 0xe1, 0xf5, 0x05, 0};
    EXPECT_FALSE(ReadArmor(bytes.data(), bytes.size()));
    bytes = {0xff, 0xff, 0xff, 0xff, 1};
    EXPECT_FALSE(ReadArmor(bytes.data(), bytes.size()));
}

TEST(HudArmor, SeparatesLongHealthAndArmorFromTheRoundTimer)
{
    EXPECT_FALSE(vitals::UseUpperArmorRow(1280, 20, 24, 20, 24, 3, 4));
    EXPECT_TRUE(vitals::UseUpperArmorRow(640, 20, 24, 20, 24, 8, 4));
    EXPECT_TRUE(vitals::UseUpperArmorRow(640, 20, 24, 20, 24, 3, 8));
    EXPECT_FALSE(vitals::UseUpperArmorRow(1280, 20, 24, 20, 24, 8, 8));
}

TEST(HudArmor, FillsTheEquipmentIconWithinItsSpriteRectangle)
{
    EXPECT_EQ(vitals::ArmorCrop(20, -1), 20);
    EXPECT_EQ(vitals::ArmorCrop(20, 0), 20);
    EXPECT_EQ(vitals::ArmorCrop(20, 50), 10);
    EXPECT_EQ(vitals::ArmorCrop(20, 100), 0);
    EXPECT_EQ(vitals::ArmorCrop(20, 1100), 0);
    EXPECT_EQ(vitals::ArmorCrop(20, 99999999), 0);
}

TEST(HudArmor, LeavesFourPixelsAboveHealthAndTimerAtBothSpriteScales)
{
    auto check = [](int width, int height, int font_height, int digit_height, int outline, int fill) {
        int engine_font_height = font_height + 4;
        vitals::ArmorRow row = vitals::PlaceArmorRow(width, height, font_height, engine_font_height, digit_height, outline, fill, true);
        int health_top = height - 15 - font_height;
        int timer_y = height - font_height - font_height / 2;
        int timer_text_top = timer_y - (engine_font_height - font_height) / 2 - 1;
        for (int bottom : {row.digits_y + digit_height, row.icon_y + outline, row.icon_y + fill})
        {
            EXPECT_LE(bottom + 4, health_top);
            EXPECT_LE(bottom + 4, timer_y);
            EXPECT_LE(bottom + 4, timer_text_top);
        }
    };
    check(320, 240, 16, 16, 16, 16);
    check(640, 480, 24, 24, 24, 24);
    check(640, 480, 24, 27, 24, 32);
}

TEST(HudArmor, LeavesRoomForFourCountersAndMoneyOnThe320PixelHud)
{
    constexpr int width = 320, height = 240, digit_width = 12, font_height = 16;
    constexpr int armor_width = 16 + 8 * digit_width;
    int counters[4]{255, 255, 255, 255};
    std::optional<int> ceiling =
        vitals::AmmoPanelCeiling(width, height, digit_width, font_height, 16, 16, counters, vitals::kHealthX + armor_width);
    ASSERT_EQ(ceiling, 192);
    int panel_top = *ceiling;
    ASSERT_TRUE(vitals::UseUpperArmorRow(width, digit_width, 16, 16, 16, 8, 8));
    vitals::ArmorRow row = vitals::PlaceArmorRow(width, height, font_height, 20, 16, 16, 16, true, panel_top);
    int bottom = std::max(row.digits_y + font_height, row.icon_y + 16);
    EXPECT_LE(bottom + 4, panel_top);
    EXPECT_LE(bottom + 4, vitals::HealthY(height, font_height));

    for (int balance : {999999, 2147483647})
    {
        goldsrc::SCREENINFO screen{};
        screen.iWidth = width;
        screen.iHeight = height;
        account_layout::DrawStock(screen, digit_width, balance, -balance, height - 2 * font_height, panel_top, 4, [&] {
            int left = screen.iWidth - 12 - 5 * digit_width - 24;
            EXPECT_LE(row.x + armor_width + 4, left);
            return 1;
        });
    }
    int one_counter[4]{128, -1, -1, -1};
    EXPECT_FALSE(vitals::AmmoPanelCeiling(width, height, digit_width, font_height, 16, 16, one_counter, row.x + armor_width));
}
