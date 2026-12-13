#pragma once

#include <ncl_math/color.h>

#include "hud/ExtendedAmmo.h"
#include "hud/HudBase.h"
#include "hud/HudBaseHelper.h"
#include "hud/ammo_layout.h"

class HudAppearance;

class HudAmmo : public HudBase, public HudBaseHelper
{
    HudAppearance& appearance_;
    ammo::State state_;

public:
    HudAmmo(nitroapi::NitroApiInterface* nitro_api, HudAppearance& appearance);
    ~HudAmmo() override;

    void Init() override;
    void InitHUDData() override;
    void UpdateContext();
    int GetAmmoTop(int right);

private:
    ammo::HudContext GetContext();
    const ammo::Snapshot* FindWeaponSnapshot(int player);
    std::optional<int> GetPanelIcon();
    int GetPrimaryShift(const goldsrc::SCREENINFO& screen, int digit_width, const ammo::Row& row, int icon_height);
    int DrawAccount(
        goldsrc::cstrike::CHudAccountBalance* hud,
        float time,
        nitroapi::NextHandlerInterface<int, goldsrc::cstrike::CHudAccountBalance*, float>* next
    );
    int DrawAmmo(
        goldsrc::cstrike::CHudAmmo* hud,
        float time,
        nitroapi::NextHandlerInterface<int, goldsrc::cstrike::CHudAmmo*, float>* next
    );
    void DrawRow(
        const ammo::Row& row,
        int digit_width,
        int y,
        int clip,
        int reserve,
        goldsrc::HSPRITE_t sprite,
        const goldsrc::wrect_t& rect,
        int alpha
    );
    void DrawNumber(int x, int y, int number, int digit_width, ncl_math::Color color);
    static void AmmoXHook(const char* name, int size, void* data);
    static ammo::HudContext GetMessageContext();
};
