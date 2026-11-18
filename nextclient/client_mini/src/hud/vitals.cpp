#include "hud/vitals.h"

#include <algorithm>
#include <charconv>

#include <data_types/MessageReader.h>

#include "hud/ammo_layout.h"

namespace vitals
{
    Number::Number(int amount)
    {
        std::to_chars_result result = std::to_chars(
            digits_.data(),
            digits_.data() + digits_.size(),
            std::clamp(amount, 0, kMaxAmount)
        );
        length_ = static_cast<int>(result.ptr - digits_.data());
    }

    std::string_view Number::get_text() const
    {
        return {digits_.data(), static_cast<size_t>(length_)};
    }

    std::optional<Armor> ReadArmor(const void* data, int size)
    {
        if (!data || size != 5)
        {
            return std::nullopt;
        }

        MessageReader reader(data, size);
        Armor armor{reader.ReadLong(), reader.ReadByte()};

        if (armor.amount < 0 || armor.amount > kMaxAmount || armor.type > 1)
        {
            return std::nullopt;
        }

        return armor;
    }

    int ArmorCrop(int sprite_height, int amount)
    {
        return sprite_height * (100 - std::clamp(amount, 0, 100)) / 100;
    }

    std::optional<int> AmmoPanelCeiling(
        int width,
        int height,
        int digit_width,
        int font_height,
        int icon_width,
        int icon_height,
        const int (&amounts)[4],
        int armor_right
    )
    {
        int x = width - digit_width - icon_width;

        for (int slot = 3; slot >= 0; --slot)
        {
            if (amounts[slot] >= 0)
            {
                int digits = amounts[slot] >= 100 ? 3 : amounts[slot] >= 10 ? 2 : 1;
                x -= digit_width / 2 + digits * digit_width;
                if (slot > 0)
                {
                    x -= digit_width / 2;
                }
            }
        }

        if (armor_right + 4 <= x)
        {
            return std::nullopt;
        }

        return ammo::CalculateSecondaryPanelTop(height, font_height, icon_height);
    }

    int HealthY(int height, int font_height)
    {
        return height - 15 - font_height;
    }

    ArmorRow PlaceArmorRow(
        int width,
        int height,
        int font_height,
        int engine_font_height,
        int digit_height,
        int outline_height,
        int fill_height,
        bool upper,
        std::optional<int> panel_top
    )
    {
        int y = height - font_height - font_height / 2;
        int icon_offset = (width > 639 ? 4 : 1) - outline_height / 6;

        if (upper)
        {
            int timer_text_y = y - (engine_font_height - font_height) / 2 - 1;
            int lower_top = std::min({HealthY(height, font_height), y, timer_text_y, panel_top.value_or(height)});
            int bottom = std::max(digit_height, icon_offset + std::max(outline_height, fill_height));
            y = lower_top - 4 - bottom;
        }

        return {y, y + icon_offset, upper ? kHealthX : width / 5};
    }

    bool UseUpperArmorRow(
        int width,
        int digit_width,
        int cross_width,
        int suit_width,
        int watch_width,
        int health_digits,
        int armor_digits
    )
    {
        int health_right = kHealthX + cross_width + kHealthIconSpacing + digit_width * std::max(3, health_digits);
        int armor_x = width / 5;
        int armor_right = armor_x + suit_width + digit_width * std::max(3, armor_digits);
        int timer_left = (width - digit_width * (width > 639 ? 4 : 5)) / 2 - (width > 399 ? watch_width : 0);

        return health_right + 2 > armor_x || armor_right + 2 > timer_left;
    }
} // namespace vitals
