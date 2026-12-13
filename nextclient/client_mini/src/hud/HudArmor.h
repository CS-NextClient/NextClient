#pragma once

#include "hud/HudBase.h"
#include "hud/HudBaseHelper.h"

class HudAppearance;

class HudArmor : public HudBase, public HudBaseHelper
{
    HudAppearance& appearance_;
    int stopwatch_width_{};

public:
    HudArmor(nitroapi::NitroApiInterface* nitro_api, HudAppearance& appearance);
    ~HudArmor() override;

    void Init() override;
    void VidInit() override;
    void InitHUDData() override;

private:
    bool DrawArmor(goldsrc::cstrike::CHudBattery& hud);
};
