#include "hud/account_layout.h"

#include <algorithm>

#include "hud/ammo_layout.h"

namespace account_layout
{
    int AmmoTop(
        int screen_height,
        int font_height,
        std::optional<int> primary_icon_height,
        std::optional<int> secondary_icon_height,
        std::optional<int> panel_icon_height,
        int row_shift
    )
    {
        int top = screen_height;
        int primary_y = screen_height - font_height - font_height / 2 - row_shift;

        if (primary_icon_height)
        {
            top = primary_y - *primary_icon_height / 8;
        }

        if (secondary_icon_height)
        {
            int secondary_y = primary_y - font_height - font_height / 4;
            top = std::min(top, secondary_y - *secondary_icon_height / 8);
        }

        if (panel_icon_height)
        {
            // SecAmmoVal uses its own panel above the weapon counters.
            top = std::min(top, ammo::CalculateSecondaryPanelTop(screen_height, font_height, *panel_icon_height));
        }

        return top;
    }

    int ExtraDigits(int value)
    {
        int digits = 0;

        for (value /= 100000; value != 0; value /= 10)
        {
            ++digits;
        }

        return digits;
    }
} // namespace account_layout
