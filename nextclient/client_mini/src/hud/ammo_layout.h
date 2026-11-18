#pragma once

#include <optional>

#include <goldsrc/fwd.h>

namespace ammo
{
    struct Row
    {
        int left{};
        int separator_x{};
        int reserve_x{};
        int icon_x{};
        bool extended{};
    };

    constexpr int CalculateSecondaryPanelTop(int screen_height, int font_height, int icon_height)
    {
        return screen_height - 4 * font_height + icon_height;
    }

    Row LayoutRow(int screen_width, int digit_width, int icon_width, int clip, int reserve);
    int PrimaryRowShift(
        const goldsrc::SCREENINFO& screen,
        int font_height,
        int engine_font_height,
        int digit_width,
        const Row& row,
        int icon_height,
        std::optional<int> panel_height
    );
} // namespace ammo
