#include "HudAmmo.h"

#include <algorithm>
#include <charconv>
#include <optional>

#include <data_types/MessageReader.h>
#include <data_types/MessageWriter.h>
#include <goldsrc/cstrike/hud_elements.h>
#include <goldsrc/cstrike/hud_weapon.h>

#include "main.h"
#include "hud/DrawUtils.h"
#include "hud/HudAppearance.h"
#include "hud/account_layout.h"
#include "hud/stock_ammo.h"
#include "hud/vitals.h"

namespace
{
    constexpr int kHudActive = 1;
}

HudAmmo::HudAmmo(nitroapi::NitroApiInterface* nitro_api, HudAppearance& appearance) :
    HudBaseHelper(nitro_api),
    appearance_(appearance)
{
    DeferUnsub(cl()->UserMsg_AmmoX |= [](const char* name, int size, void* data, const auto& next) {
        AmmoXHook(name, size, data);
        return next->Invoke(name, size, data);
    });
    DeferUnsub(cl()->CHudAmmo__Draw |= [this](goldsrc::cstrike::CHudAmmo* hud, float time, const auto& next) {
        return DrawAmmo(hud, time, next);
    });
    DeferUnsub(cl()->CHudAccountBalance__Draw |= [this](goldsrc::cstrike::CHudAccountBalance* hud, float time, const auto& next) {
        return DrawAccount(hud, time, next);
    });
    DeferUnsub(cl()->UserMsg_ResetHUD += [this](const char*, int, void*, int) { InitHUDData(); });
    DeferUnsub(eng()->CL_ClearState += [this](goldsrc::qboolean) { InitHUDData(); });
}

HudAmmo::~HudAmmo()
{
    UnsubscribeAll();
}

void HudAmmo::Init()
{
    ammo::HookUserMessage<GetMessageContext>(cl_enginefunc()->pfnHookUserMsg);
}

void HudAmmo::InitHUDData()
{
    state_.Reset();
}

ammo::HudContext HudAmmo::GetMessageContext()
{
    return g_GameHud ? g_GameHud->get_ammo().GetContext() : ammo::HudContext{};
}

ammo::HudContext HudAmmo::GetContext()
{
    const goldsrc::cl_entity_t* local = cl_enginefunc()->GetLocalPlayer();
    int local_player = local ? local->index : 0;
    bool observing = g_iUser1 != goldsrc::OBS_NONE || cl_enginefunc()->IsSpectateOnly();
    int player = local_player;
    if (observing)
    {
        player = g_iUser1 == goldsrc::OBS_IN_EYE ? g_iUser2 : 0;
    }
    return {&state_, local_player, player, g_CurrentWeaponId, observing};
}

void HudAmmo::UpdateContext()
{
    if (!state_.has_snapshot())
    {
        return;
    }

    ammo::HudContext context = GetContext();
    state_.UpdateContext(context.player, context.weapon, context.observing);
}

const ammo::Snapshot* HudAmmo::FindWeaponSnapshot(int player)
{
    const ammo::Snapshot* snapshot = state_.Find(player, g_CurrentWeaponId);
    const goldsrc::cstrike::WEAPON* weapon = gHUD()->m_Ammo->m_pWeapon;
    if (snapshot && weapon && snapshot->weapon == weapon->iId && snapshot->primary_type == std::max(0, weapon->iAmmoType) &&
        snapshot->secondary_type == std::max(0, weapon->iAmmo2Type))
    {
        return snapshot;
    }
    return nullptr;
}

std::optional<int> HudAmmo::GetPanelIcon()
{
    const goldsrc::cstrike::CHudAmmoSecondary& panel = *gHUD()->m_AmmoSecondary;
    if (!(panel.m_iFlags & kHudActive))
    {
        return {};
    }
    return panel.m_HUD_ammoicon > 0 ? panel.m_HUD_ammoicon : *gHUD()->m_HUD_number_0;
}

int HudAmmo::GetPrimaryShift(const goldsrc::SCREENINFO& screen, int digit_width, const ammo::Row& row, int icon_height)
{
    std::optional<int> panel_icon = GetPanelIcon();
    return ammo::PrimaryRowShift(
        screen, m_iFontHeight, *gHUD()->m_iFontEngineHeight, digit_width, row, icon_height,
        panel_icon ? std::optional<int>(gHUD()->GetSpriteHeight(*panel_icon)) : std::nullopt
    );
}

int HudAmmo::GetAmmoTop(int right)
{
    const goldsrc::SCREENINFO& screen = *gHUD()->m_scrinfo;
    if (m_iHideHUDDisplay & (goldsrc::cstrike::HIDEHUD_WEAPONS | goldsrc::cstrike::HIDEHUD_ALL))
    {
        return screen.iHeight;
    }

    int digit_width = gHUD()->GetSpriteWidth(*gHUD()->m_HUD_number_0);
    std::optional<int> panel_height;
    if (std::optional<int> icon = GetPanelIcon())
    {
        int height = gHUD()->GetSpriteHeight(*icon);
        if (vitals::AmmoPanelCeiling(
                screen.iWidth, screen.iHeight, digit_width, m_iFontHeight, gHUD()->GetSpriteWidth(*icon), height,
                gHUD()->m_AmmoSecondary->m_iAmmoAmounts, right
            ))
        {
            panel_height = height;
        }
    }

    std::optional<int> primary_height;
    std::optional<int> secondary_height;
    int shift = 0;
    const goldsrc::cstrike::CHudAmmo* hud = gHUD()->m_Ammo;
    const goldsrc::cstrike::WEAPON* weapon = hud->m_pWeapon;
    if (weapon && (hud->m_iFlags & kHudActive) && (m_iWeaponBits & (1u << goldsrc::cstrike::WEAPON_SUIT)))
    {
        const ammo::Snapshot* snapshot = state_.has_snapshot() ? FindWeaponSnapshot(GetContext().player) : nullptr;
        if (weapon->iAmmoType > 0)
        {
            int clip = snapshot ? snapshot->clip : weapon->iClip;
            ammo::Row row = ammo::LayoutRow(
                screen.iWidth, digit_width, weapon->rcAmmo.right - weapon->rcAmmo.left, clip, snapshot ? snapshot->primary : 999
            );
            int icon_height = weapon->rcAmmo.bottom - weapon->rcAmmo.top;
            if (snapshot)
            {
                shift = GetPrimaryShift(screen, digit_width, row, icon_height);
            }
            if (right + 4 > row.left)
            {
                primary_height = icon_height;
            }
        }
        if (weapon->iAmmo2Type > 0 && (!snapshot || snapshot->secondary > 0))
        {
            ammo::Row row = ammo::LayoutRow(
                screen.iWidth, digit_width, weapon->rcAmmo2.right - weapon->rcAmmo2.left, -1, snapshot ? snapshot->secondary : 999
            );
            if (right + 4 > row.left)
            {
                secondary_height = weapon->rcAmmo2.bottom - weapon->rcAmmo2.top;
            }
        }
    }
    return account_layout::AmmoTop(screen.iHeight, m_iFontHeight, primary_height, secondary_height, panel_height, shift);
}

int HudAmmo::DrawAccount(
    goldsrc::cstrike::CHudAccountBalance* hud,
    float time,
    nitroapi::NextHandlerInterface<int, goldsrc::cstrike::CHudAccountBalance*, float>* next
)
{
    auto draw = [&] { return next->Invoke(hud, time); };
    if ((m_iHideHUDDisplay & goldsrc::cstrike::HIDEHUD_MONEY) || g_iUser1 || cl_enginefunc()->IsSpectateOnly())
    {
        return draw();
    }

    goldsrc::SCREENINFO& screen = *gHUD()->m_scrinfo;
    bool has_suit = (m_iWeaponBits & (1u << goldsrc::cstrike::WEAPON_SUIT)) != 0;
    int y = screen.iHeight - (has_suit ? 3 : 5) * m_iFontHeight;
    int digit_width = gHUD()->GetSpriteWidth(*gHUD()->m_HUD_number_0);
    int bottom = y + m_iFontHeight;
    if (hud->m_HUD_dollar >= 0)
    {
        bottom = std::max(bottom, y + gHUD()->GetSpriteHeight(hud->m_HUD_dollar));
    }
    int delta = hud->m_bShowDelta ? hud->m_iAccountDelta : 0;
    if (hud->m_bShowDelta)
    {
        int sign = delta < 0 ? hud->m_HUD_minus : hud->m_HUD_plus;
        if (sign >= 0)
        {
            bottom = std::max(bottom, y - m_iFontHeight - m_iFontHeight / 2 + gHUD()->GetSpriteHeight(sign));
        }
    }
    return account_layout::DrawStock(
        screen, digit_width, hud->m_iAccount, delta, bottom, GetAmmoTop(screen.iWidth), m_iFontHeight / 4, draw
    );
}

int HudAmmo::DrawAmmo(
    goldsrc::cstrike::CHudAmmo* hud,
    float time,
    nitroapi::NextHandlerInterface<int, goldsrc::cstrike::CHudAmmo*, float>* next
)
{
    if (!state_.has_snapshot())
    {
        return next->Invoke(hud, time);
    }

    int player = GetContext().player;
    uint32_t menu_mask = g_iUser1 == goldsrc::OBS_NONE ? state_.InventoryMask(player) : 0;
    const ammo::Snapshot* snapshot = FindWeaponSnapshot(player);
    bool replace_row = snapshot && (snapshot->primary_type || snapshot->secondary_type) &&
                       ammo::IsHudVisible(g_iUser1, m_iHideHUDDisplay, m_iWeaponBits, *client_state());
    int alpha = std::max(goldsrc::cstrike::MIN_ALPHA, static_cast<int>(hud->m_fFade));
    const goldsrc::cstrike::WEAPON* weapon = hud->m_pWeapon;
    int result =
        ammo::DrawStock(hud->m_pWeapon, replace_row, cl()->hud_weapons, menu_mask, m_iWeaponBits, [&] { return next->Invoke(hud, time); });
    if (!replace_row || !result)
    {
        return result;
    }

    goldsrc::SCREENINFO screen{sizeof(screen)};
    cl_enginefunc()->pfnGetScreenInfo(&screen);
    int digit_width = gHUD()->GetSpriteWidth(*gHUD()->m_HUD_number_0);
    int y = screen.iHeight - m_iFontHeight - m_iFontHeight / 2;
    if (snapshot->primary_type > 0)
    {
        const goldsrc::wrect_t& icon = weapon->rcAmmo;
        ammo::Row row = ammo::LayoutRow(screen.iWidth, digit_width, icon.right - icon.left, snapshot->clip, snapshot->primary);
        y -= GetPrimaryShift(screen, digit_width, row, icon.bottom - icon.top);
        DrawRow(row, digit_width, y, snapshot->clip, snapshot->primary, weapon->hAmmo, icon, alpha);
    }
    if (snapshot->secondary_type > 0 && snapshot->secondary > 0)
    {
        y -= m_iFontHeight + m_iFontHeight / 4;
        const goldsrc::wrect_t& icon = weapon->rcAmmo2;
        ammo::Row row = ammo::LayoutRow(screen.iWidth, digit_width, icon.right - icon.left, -1, snapshot->secondary);
        DrawRow(row, digit_width, y, -1, snapshot->secondary, weapon->hAmmo2, icon, alpha);
    }
    return result;
}

void HudAmmo::DrawRow(
    const ammo::Row& row,
    int digit_width,
    int y,
    int clip,
    int reserve,
    goldsrc::HSPRITE_t sprite,
    const goldsrc::wrect_t& rect,
    int alpha
)
{
    ncl_math::Color base = DrawUtils::UnpackRGB(goldsrc::cstrike::RGB_YELLOWISH);
    ncl_math::Color color = DrawUtils::ScaleColors(base, alpha);

    if (clip >= 0)
    {
        DrawNumber(row.left, y, clip, digit_width, color);
        appearance_.Fill(row.separator_x, y, digit_width / 10, m_iFontHeight, base.WithAlpha(alpha));
    }

    DrawNumber(row.reserve_x, y, reserve, digit_width, color);
    appearance_.DrawSprite(sprite, row.icon_x, y - (rect.bottom - rect.top) / 8, rect, color);
}

void HudAmmo::DrawNumber(int x, int y, int number, int digit_width, ncl_math::Color color)
{
    char digits[6];
    const char* end = std::to_chars(digits, digits + sizeof(digits), number).ptr;
    for (const char* digit = digits; digit != end; ++digit)
    {
        int index = *gHUD()->m_HUD_number_0 + (*digit - '0');
        appearance_.DrawSprite(gHUD()->GetSprite(index), x, y, gHUD()->GetSpriteRect(index), color);
        x += digit_width;
    }
}

void HudAmmo::AmmoXHook(const char* name, int size, void* data)
{
    MessageReader reader(data, size);
    int ammoid = reader.ReadByte();
    int amount = reader.ReadByte();

    // fix invalid ammoid value, the original client.dll accesses the gWR.rgWeapons by this index without checking
    if (ammoid < 0 || ammoid > 31)
    {
        MessageWriter writer(data, size);
        writer.WriteByte(0);
        writer.WriteByte(amount);
    }
}
