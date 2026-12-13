#pragma once

#include <goldsrc/client_api.h>

#include "HudBase.h"
#include "HudBaseHelper.h"

class HudAppearance;

class HudHealth : public HudBase, public HudBaseHelper
{
    HudAppearance& appearance_;
    int sprite_cross_width_, sprite_cross_height_;
    goldsrc::HSPRITE_t sprite_cross_handle_;

    float& m_fFade;
    int& m_iHealth;

public:
    HudHealth(nitroapi::NitroApiInterface* nitro_api, HudAppearance& appearance);
    ~HudHealth() override;

    void Init() override;
    void VidInit() override;
    void Draw(float flTime) override;;
};
