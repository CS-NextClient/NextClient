#include "HudArmor.h"

#include <algorithm>
#include <optional>

#include <goldsrc/cstrike/hud_elements.h>
#include <goldsrc/pmove.h>

#include "main.h"
#include "hud/DrawUtils.h"
#include "hud/vitals.h"

namespace
{
    int HandleArmor(const char*, int size, void* data)
    {
        std::optional<vitals::Armor> armor = vitals::ReadArmor(data, size);
        if (armor && g_GameHud)
        {
            goldsrc::cstrike::CHudBattery& hud = *gHUD->m_Battery;
            hud.m_iFlags |= 1;
            if (hud.m_iBat != armor->amount)
            {
                hud.m_fFade = goldsrc::cstrike::FADE_TIME;
            }
            hud.m_iBat = armor->amount;
            hud.m_iArmorType = armor->type;
        }
        return 1;
    }
} // namespace

HudArmor::HudArmor(nitroapi::NitroApiInterface* nitro_api) :
    HudBaseHelper(nitro_api)
{
    DeferUnsub(cl()->CHudBattery__Draw |= [this](goldsrc::cstrike::CHudBattery* hud, float time, const auto& next) {
        if (DrawArmor(*hud))
        {
            return 1;
        }
        return next->Invoke(hud, time);
    });
    DeferUnsub(eng()->CL_ClearState += [this](goldsrc::qboolean) { InitHUDData(); });
}

HudArmor::~HudArmor()
{
    UnsubscribeAll();
}

void HudArmor::Init()
{
    cl_enginefunc()->pfnHookUserMsg("ncl_armor_v1", HandleArmor);
}

void HudArmor::VidInit()
{
    int stopwatch = gHUD()->GetSpriteIndex("stopwatch");
    stopwatch_width_ = stopwatch >= 0 ? gHUD()->GetSpriteWidth(stopwatch) : 0;
}

void HudArmor::InitHUDData()
{
    goldsrc::cstrike::CHudBattery& hud = *gHUD()->m_Battery;
    hud.m_iBat = 0;
    hud.m_fFade = 0;
    hud.m_iArmorType = 0;
    hud.m_iFlags &= ~1;
}

bool HudArmor::DrawArmor(goldsrc::cstrike::CHudBattery& hud)
{
    const goldsrc::cstrike::CHudHealth& health = *gHUD()->m_Health;
    if (hud.m_iBat <= 999 && health.m_iHealth <= 999)
    {
        return false;
    }
    if ((m_iHideHUDDisplay & goldsrc::cstrike::HIDEHUD_HEALTH) || g_iUser1 != goldsrc::OBS_NONE ||
        !(static_cast<unsigned>(m_iWeaponBits) & (1u << goldsrc::cstrike::WEAPON_SUIT)))
    {
        return true;
    }

    int width, height;
    GetScreenResolution(width, height);
    int empty = hud.m_iArmorType == 1 ? hud.m_HUD_suithelmet_empty : hud.m_HUD_suit_empty;
    int full = hud.m_iArmorType == 1 ? hud.m_HUD_suithelmet_full : hud.m_HUD_suit_full;
    int icon_width = gHUD()->GetSpriteWidth(empty);
    int digit_zero = *gHUD()->m_HUD_number_0;
    int digit_width = gHUD()->GetSpriteWidth(digit_zero);
    vitals::Number number(hud.m_iBat);
    int digits = static_cast<int>(number.get_text().size());
    bool upper = vitals::UseUpperArmorRow(
        width,
        digit_width,
        gHUD()->GetSpriteWidth(health.m_HUD_cross),
        icon_width,
        stopwatch_width_,
        static_cast<int>(vitals::Number(health.m_iHealth).get_text().size()),
        digits
    );
    if (!upper && hud.m_iBat <= 999)
    {
        return false;
    }

    float fade = std::min(hud.m_fFade, goldsrc::cstrike::FADE_TIME);
    hud.m_fFade = std::max(0.0f, static_cast<float>(fade - 20.0 * m_flTimeDelta));
    int alpha = goldsrc::cstrike::MIN_ALPHA + static_cast<int>(128 * hud.m_fFade / goldsrc::cstrike::FADE_TIME);
    ncl_math::Color color = DrawUtils::ScaleColors(DrawUtils::UnpackRGB(goldsrc::cstrike::RGB_YELLOWISH), alpha);

    const goldsrc::wrect_t& outline = gHUD()->GetSpriteRect(empty);
    goldsrc::wrect_t fill = gHUD()->GetSpriteRect(full);
    int digit_height = m_iFontHeight;
    std::optional<int> ammo_top;
    if (upper)
    {
        int armor_right = vitals::kHealthX + std::max(icon_width, fill.right - fill.left) + std::max(digits, 3) * digit_width;
        ammo_top = g_GameHud->get_ammo().GetAmmoTop(armor_right);

        for (char digit : number.get_text())
        {
            digit_height = std::max(digit_height, gHUD()->GetSpriteHeight(digit_zero + (digit - '0')));
        }
    }
    vitals::ArmorRow row = vitals::PlaceArmorRow(
        width,
        height,
        m_iFontHeight,
        *gHUD()->m_iFontEngineHeight,
        digit_height,
        outline.bottom - outline.top,
        fill.bottom - fill.top,
        upper,
        ammo_top
    );
    int x = row.x;
    SPR_Set(gHUD()->GetSprite(empty), color.r, color.g, color.b);
    SPR_DrawAdditive(0, x, row.icon_y, &outline);

    int crop = vitals::ArmorCrop(fill.bottom - fill.top, hud.m_iBat);
    fill.top += crop;
    if (fill.bottom > fill.top)
    {
        SPR_Set(gHUD()->GetSprite(full), color.r, color.g, color.b);
        SPR_DrawAdditive(0, x, row.icon_y + crop, &fill);
    }

    x += icon_width + digit_width * std::max(0, 3 - digits);
    for (char digit : number.get_text())
    {
        int index = digit_zero + (digit - '0');
        SPR_Set(gHUD()->GetSprite(index), color.r, color.g, color.b);
        SPR_DrawAdditive(0, x, row.digits_y, &gHUD()->GetSpriteRect(index));
        x += digit_width;
    }
    return true;
}
