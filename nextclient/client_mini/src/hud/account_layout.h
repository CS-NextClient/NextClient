#pragma once

#include <algorithm>
#include <optional>

#include <goldsrc/client_api.h>
#include <ncl_utils/scope_exit.h>

namespace account_layout
{
    int AmmoTop(
        int screen_height,
        int font_height,
        std::optional<int> primary_icon_height,
        std::optional<int> secondary_icon_height,
        std::optional<int> panel_icon_height,
        int row_shift = 0
    );

    int ExtraDigits(int value);

    template <typename Draw>
    int DrawStock(goldsrc::SCREENINFO& screen, int digit_width, int balance, int delta, int bottom, int ammo_top, int gap, Draw draw)
    {
        int width = screen.iWidth;
        int height = screen.iHeight;
        auto restore = ncl_utils::MakeScopeExit([&screen, width, height] {
            screen.iWidth = width;
            screen.iHeight = height;
        });

        // The stock money renderer anchors both rows five digit cells from the right edge.
        screen.iWidth -= std::max(ExtraDigits(balance), ExtraDigits(delta)) * digit_width;
        if (width >= 640 && screen.iWidth < 640)
        {
            // Its right margin changes from 16 to 12 pixels below 640.
            screen.iWidth -= 4;
        }
        screen.iHeight -= std::max(0, bottom + gap - ammo_top);
        return draw();
    }
} // namespace account_layout
