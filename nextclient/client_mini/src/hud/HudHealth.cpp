#include "HudHealth.h"

#include <algorithm>
#include <string_view>

#include "main.h"

#include <data_types/MessageReader.h>
#include <ncl_math/color.h>
#include <goldsrc/client_api.h>
#include <goldsrc/cstrike/game.h>
#include <goldsrc/cstrike/hud.h>
#include <goldsrc/cstrike/hud_elements.h>

#include "hud/DrawUtils.h"
#include "hud/HudAppearance.h"
#include "hud/vitals.h"

HudHealth::HudHealth(nitroapi::NitroApiInterface* nitro_api, HudAppearance& appearance) :
    HudBaseHelper(nitro_api),
    appearance_(appearance),
    m_fFade(gHUD()->m_Health->m_fFade),
    m_iHealth(gHUD()->m_Health->m_iHealth)
{
    DeferUnsub(cl()->CHudHealth__Draw |= [](goldsrc::cstrike::CHudHealth*, float, const auto&) { return 1; });
}

HudHealth::~HudHealth() {}

void HudHealth::Draw(float flTime) {
	if (m_iHideHUDDisplay & goldsrc::cstrike::HIDEHUD_HEALTH || cl_enginefunc()->IsSpectateOnly())
		return;

    if (m_fPlayerDead || ~m_iWeaponBits & (1 << (goldsrc::cstrike::WEAPON_SUIT))) 
		return;

    int health = std::clamp(m_iHealth, 0, vitals::kMaxAmount);

    int width;
    int height;
    GetScreenResolution(width, height);

    int x = vitals::kHealthX;
    int y = vitals::HealthY(height, m_iFontHeight);

    int a;
    ncl_math::Color color;

	if (health > 25)
		color = DrawUtils::UnpackRGB(goldsrc::cstrike::RGB_YELLOWISH);
	else {
		color = {255, 0, 0, 255};
	}

	if (m_fFade) {
		m_fFade -= (m_flTimeDelta * 20);
		if (m_fFade <= 0) {
			a = goldsrc::cstrike::MIN_ALPHA;
			m_fFade = 0;
		}
		a = goldsrc::cstrike::MIN_ALPHA + (m_fFade / goldsrc::cstrike::FADE_TIME) * 128;
	}
	else
		a = goldsrc::cstrike::MIN_ALPHA;

	color = DrawUtils::ScaleColors(color, a);

    appearance_.DrawSprite(
        gHUD()->GetSprite(sprite_cross_handle_),
        x,
        y + abs(m_iFontHeight - sprite_cross_height_) / 2,
        gHUD()->GetSpriteRect(sprite_cross_handle_),
        color
    );

    x += sprite_cross_width_ + vitals::kHealthIconSpacing;
    vitals::Number number(health);
    std::string_view digits = number.get_text();
    int digit_zero = *gHUD()->m_HUD_number_0;
    int digit_width = gHUD()->GetSpriteWidth(digit_zero);

    // The depleted value keeps its unpadded position and dim tint.
    if (health == 0)
    {
        color = ncl_math::Color{100, 100, 100};
    }
    else
    {
        x += digit_width * std::max(0, 3 - static_cast<int>(digits.size()));
    }

    for (char digit : digits)
    {
        int index = digit_zero + (digit - '0');
        appearance_.DrawSprite(gHUD()->GetSprite(index), x, y, gHUD()->GetSpriteRect(index), color);
        x += digit_width;
    }
}

void HudHealth::VidInit() {
	sprite_cross_handle_ = gHUD()->m_Health->m_HUD_cross;
   	sprite_cross_width_ = gHUD()->GetSpriteWidth(sprite_cross_handle_);
    sprite_cross_height_ = gHUD()->GetSpriteHeight(sprite_cross_handle_);
}

static int MsgFunc_HealthNext(const char* pszName, int iSize, void* pbuf) {
	MessageReader reader(pbuf, iSize);
	int health = reader.ReadLong();

	gHUD->m_Health->m_iFlags |= 1u;
	if (health != gHUD->m_Health->m_iHealth) {
		gHUD->m_Health->m_fFade = goldsrc::cstrike::FADE_TIME;
		gHUD->m_Health->m_iHealth = health;
	}

	return 1;
}

void HudHealth::Init() {
	gEngfuncs.pfnHookUserMsg("HealthNEx", MsgFunc_HealthNext);
}
