#pragma once

#include <array>
#include <optional>
#include <string_view>

namespace vitals
{
    inline constexpr int kMaxAmount = 99999999;
    inline constexpr int kHealthX = 10;
    inline constexpr int kHealthIconSpacing = 2;

    class Number
    {
        std::array<char, 8> digits_{};
        int length_{};

    public:
        explicit Number(int amount);

        std::string_view get_text() const;
    };

    struct Armor
    {
        int amount{};
        int type{};
    };

    struct ArmorRow
    {
        int digits_y{};
        int icon_y{};
        int x{};
    };

    std::optional<Armor> ReadArmor(const void* data, int size);

    int ArmorCrop(int sprite_height, int amount);

    std::optional<int> AmmoPanelCeiling(
        int width,
        int height,
        int digit_width,
        int font_height,
        int icon_width,
        int icon_height,
        const int (&amounts)[4],
        int armor_right
    );

    int HealthY(int height, int font_height);

    ArmorRow PlaceArmorRow(
        int width,
        int height,
        int font_height,
        int engine_font_height,
        int digit_height,
        int outline_height,
        int fill_height,
        bool upper,
        std::optional<int> panel_top = {}
    );

    bool UseUpperArmorRow(
        int width,
        int digit_width,
        int cross_width,
        int suit_width,
        int watch_width,
        int health_digits,
        int armor_digits
    );
} // namespace vitals
