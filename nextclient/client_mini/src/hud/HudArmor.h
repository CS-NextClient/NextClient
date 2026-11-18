#pragma once

#include "hud/HudBase.h"
#include "hud/HudBaseHelper.h"

class HudArmor : public HudBase, public HudBaseHelper
{
    int stopwatch_width_{};

public:
    explicit HudArmor(nitroapi::NitroApiInterface* nitro_api);
    ~HudArmor() override;

    void Init() override;
    void VidInit() override;
    void InitHUDData() override;

private:
    bool DrawArmor(goldsrc::cstrike::CHudBattery& hud);
};
