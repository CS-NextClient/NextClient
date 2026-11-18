#pragma once

#include <bit>
#include <cstdint>

#include <goldsrc/cstrike/hud_weapon.h>
#include <ncl_utils/scope_exit.h>

namespace ammo
{
    template <typename Draw>
    int DrawWithHiddenAmmo(goldsrc::cstrike::WEAPON*& active, Draw draw)
    {
        // The menu and pickup history use the original inventory entries. Only the ammo row reads its types from this pointer.
        goldsrc::cstrike::WEAPON display = *active;
        display.iAmmoType = 0;
        display.iAmmo2Type = 0;
        goldsrc::cstrike::WEAPON* original = active;
        active = &display;
        auto restore = ncl_utils::MakeScopeExit([&] { active = original; });
        return draw();
    }

    template <typename Draw>
    int DrawStock(
        goldsrc::cstrike::WEAPON*& active,
        bool replace_row,
        goldsrc::cstrike::WEAPON* weapons,
        uint32_t large_clips,
        uint32_t owned,
        Draw draw
    )
    {
        auto draw_original = [&] { return replace_row ? DrawWithHiddenAmmo(active, draw) : draw(); };
        uint32_t mask = large_clips & owned;
        if (!mask || !weapons)
        {
            return draw_original();
        }

        // Both stock clients inline HasAmmo in the weapon menu and read the real inventory entries.
        uint32_t changed = 0;
        for (uint32_t bits = mask; bits; bits &= bits - 1)
        {
            int id = std::countr_zero(bits);
            if (!(weapons[id].iFlags & goldsrc::cstrike::WEAPON_FLAGS_SELECTONEMPTY))
            {
                weapons[id].iFlags |= goldsrc::cstrike::WEAPON_FLAGS_SELECTONEMPTY;
                changed |= 1u << id;
            }
        }
        auto restore = ncl_utils::MakeScopeExit([&] {
            for (uint32_t bits = changed; bits; bits &= bits - 1)
            {
                weapons[std::countr_zero(bits)].iFlags &= ~goldsrc::cstrike::WEAPON_FLAGS_SELECTONEMPTY;
            }
        });
        return draw_original();
    }
} // namespace ammo
