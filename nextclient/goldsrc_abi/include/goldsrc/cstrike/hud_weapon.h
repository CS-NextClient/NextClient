#pragma once

#include <cstddef>

#include <goldsrc/client_api.h>

namespace goldsrc::cstrike
{
    inline constexpr int WEAPON_FLAGS_SELECTONEMPTY = 1;

    struct WEAPON
    {
        char szName[128];
        int iAmmoType;
        int iAmmo2Type;
        int iMax1;
        int iMax2;
        int iSlot;
        int iSlotPos;
        int iFlags;
        int iId;
        int iClip;
        int iCount;
        HSPRITE_t hActive;
        wrect_t rcActive;
        HSPRITE_t hInactive;
        wrect_t rcInactive;
        HSPRITE_t hAmmo;
        wrect_t rcAmmo;
        HSPRITE_t hAmmo2;
        wrect_t rcAmmo2;
        unsigned char unmodelled_[328 - 248];
    };

    static_assert(sizeof(WEAPON) == 328);
    static_assert(alignof(WEAPON) == 4);
    static_assert(offsetof(WEAPON, iAmmoType) == 128);
    static_assert(offsetof(WEAPON, iAmmo2Type) == 132);
    static_assert(offsetof(WEAPON, iFlags) == 152);
    static_assert(offsetof(WEAPON, iId) == 156);
    static_assert(offsetof(WEAPON, hAmmo) == 208);
    static_assert(offsetof(WEAPON, rcAmmo) == 212);
    static_assert(offsetof(WEAPON, hAmmo2) == 228);
    static_assert(offsetof(WEAPON, rcAmmo2) == 232);
} // namespace goldsrc::cstrike
