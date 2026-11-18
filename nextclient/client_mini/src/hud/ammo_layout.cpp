#include "hud/ammo_layout.h"

#include <algorithm>

#include <goldsrc/client_api.h>

namespace
{
    int Digits(int value)
    {
        int digits = 1;
        while (value >= 10)
        {
            value /= 10;
            ++digits;
        }
        return digits;
    }
} // namespace

namespace ammo
{
    int PrimaryRowShift(
        const goldsrc::SCREENINFO& screen,
        int font_height,
        int engine_font_height,
        int digit_width,
        const Row& row,
        int icon_height,
        std::optional<int> panel_height
    )
    {
        // The stock timer centers a four- or five-cell field. Up to three minute digits precede the text colon and two seconds digits.
        int timer_x = (screen.iWidth - (screen.iWidth >= 640 ? 4 : 5) * digit_width) / 2;
        int timer_right = timer_x + 5 * digit_width + screen.charWidths[':'];
        if (!row.extended || row.left >= timer_right + 4)
        {
            return 0;
        }

        int base = screen.iHeight - font_height - font_height / 2;
        int ceiling = std::min(base, base - (engine_font_height - font_height) / 2 - 1);
        if (panel_height)
        {
            ceiling = std::min(ceiling, CalculateSecondaryPanelTop(screen.iHeight, font_height, *panel_height));
        }

        int row_bottom = std::max(font_height, icon_height - icon_height / 8);
        return base + row_bottom + 4 - ceiling;
    }

    Row LayoutRow(int screen_width, int digit_width, int icon_width, int clip, int reserve)
    {
        Row row;
        row.extended = clip > 999 || reserve > 999;
        row.icon_x = screen_width - icon_width - digit_width;
        if (clip >= 0)
        {
            // Stock reserves eight digit cells and inserts a bar between the two three-cell counters.
            row.icon_x += 2 * (digit_width / 2) + digit_width / 10 - digit_width;
        }
        int reserve_digits = Digits(reserve);
        row.reserve_x = row.icon_x - reserve_digits * digit_width;
        row.separator_x = row.icon_x - std::max(3, reserve_digits) * digit_width - digit_width / 2 - digit_width / 10;
        row.left = clip >= 0 ? row.separator_x - digit_width / 2 - Digits(clip) * digit_width : row.reserve_x;

        return row;
    }
} // namespace ammo
