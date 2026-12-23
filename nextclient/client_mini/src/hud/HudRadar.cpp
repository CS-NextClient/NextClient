#include "HudRadar.h"

#include <goldsrc/client_api.h>
#include <goldsrc/cstrike/game.h>
#include <goldsrc/cstrike/hud_elements.h>

HudRadar::HudRadar(nitroapi::NitroApiInterface* nitro_api) :
    HudBaseHelper(nitro_api),
    m_bDrawRadar(gHUD()->m_Health->m_bDrawRadar)
{}

void HudRadar::Draw(float flTime)
{
    if (m_iHideHUDDisplay & goldsrc::cstrike::HIDEHUD_HEALTH || cl_enginefunc()->IsSpectateOnly())
    {
        return;
    }

    GetAllPlayersInfo();

    if (!m_fPlayerDead && m_bDrawRadar)
    {
        cl()->CHudHealth__DrawRadar(gHUD()->m_Health, flTime);
    }
}
