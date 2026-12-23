#include "RadarHooks.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

#include <next_client_mini/client_mini.h>
#include <next_engine_mini/ClientStringsInterface.h>
#include <next_engine_mini/ShaderRendererInterface.h>
#include <data_types/MessageReader.h>
#include <goldsrc/client_api.h>
#include <goldsrc/cstrike/game.h>
#include <goldsrc/engine/client_state.h>
#include <goldsrc/event_api.h>
#include <vgui/IPanel.h>
#include <vgui/ISurface.h>
#include <vgui/IVGui.h>

#include "main.h"
#include "hlsdk/sys_dll.h"
#include "hud/radar/control/Control.h"
#include "hud/radar/markers/RadarBroadcast.h"
#include "RadarScoreboard.h"
#include "hud/radar/render/RadarView.h"
#include "hud/radar/render/text/HudTextBuffer.h"
#include "hud/radar/policy/SmokeRegistry.h"
#include "hud/vgui_surface.h"

namespace
{
    struct ScoreboardUi
    {
        vgui2::IPanel* panels{};
        vgui2::ISurface* surface{};
        vgui2::IVGui* vgui{};
        vgui2::VPANEL panel{};
        vgui2::VPANEL root{};
    };

    HudTextBuffer g_TextBuffer;
    goldsrc::cl_enginefunc_t g_OriginalTextTable;
    goldsrc::cl_enginefunc_t* g_PatchedEngTable;

    void SetEngineTextColor(int r, int g, int b)
    {
        g_NitroApi->GetEngineData()->VGUI2_Draw_SetTextColor(r, g, b);
    }

    void VGUI2_Draw_SetTextColorHandler(int r, int g, int b, nitroapi::NextHandlerInterface<void, int, int, int>* next)
    {
        g_TextBuffer.SetColor(r, g, b);
        next->Invoke(r, g, b);
    }

    int Hooked_DrawConsoleString(int x, int y, char* string)
    {
        return g_TextBuffer.DrawConsoleString(x, y, string);
    }

    int Hooked_DrawString(int x, int y, const char* string, int r, int g, int b)
    {
        return g_TextBuffer.DrawString(x, y, string, r, g, b);
    }

    int Hooked_DrawStringReverse(int x, int y, const char* string, int r, int g, int b)
    {
        return g_TextBuffer.DrawStringReverse(x, y, string, r, g, b);
    }

    int Hooked_DrawCharacter(int x, int y, int ch, int r, int g, int b)
    {
        return g_TextBuffer.DrawCharacter(x, y, ch, r, g, b);
    }

    int Hooked_VGUI2DrawCharacter(int x, int y, int ch, unsigned int font)
    {
        return g_TextBuffer.VGUI2DrawCharacter(x, y, ch, font);
    }

    int Hooked_VGUI2DrawCharacterAdd(int x, int y, int ch, int r, int g, int b, unsigned int font)
    {
        return g_TextBuffer.VGUI2DrawCharacterAdd(x, y, ch, r, g, b, font);
    }

    RadarSinks g_Sinks;
    ClientStringsInterface* g_Strings = nullptr;
    render::ShaderRendererInterface* g_ShaderRenderer = nullptr;
    void (*g_OrigCreatesmoke)(goldsrc::event_args_t*);

    double ControlTime()
    {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    radar::control::Recipient CurrentRecipient()
    {
        int index = eng()->client_state->playernum + 1;
        int team = index > 0 && index <= goldsrc::cstrike::MAX_PLAYERS ? client()->g_PlayerExtraInfo[index].teamnumber : 0;
        return {team, g_iUser1, gEngfuncs.IsSpectateOnly() != 0};
    }

    int HandleRadarControl(const char*, int size, void* data)
    {
        // The first snapshot can arrive during sign-on, before the first active HUD frame.
        if (g_Sinks.control && eng()->client_static->state >= goldsrc::ca_connected)
        {
            if (!g_ShaderRenderer->is_available())
            {
                g_Sinks.control->Invalidate(CurrentRecipient());
                return 1;
            }

            g_Sinks.control->Receive(
                CurrentRecipient(), data, size, ControlTime(), [](uint16_t id) { return g_Strings->Find(id); }, gEngfuncs.GetClientTime()
            );
        }

        return 1;
    }

    bool IsNonZero(const ncl_math::Vector3& v)
    {
        return std::fabs(v.x) > 1.0f || std::fabs(v.y) > 1.0f || std::fabs(v.z) > 1.0f;
    }

    void CreateSmoke_Hook(goldsrc::event_args_t* args)
    {
        // The exact center rides in angles for the per-second puffs and in origin for the
        // detonation, which is the event with iparam2 == 1.
        if (g_Sinks.smoke)
        {
            bool has_angles = IsNonZero(ncl_math::Vector3::Ref(args->angles));
            const float* exact = has_angles ? args->angles : args->origin;
            bool detonation = (args->iparam2 == 1);

            g_Sinks.smoke->OnSmoke(ncl_math::Vector3::Ref(exact), has_angles || detonation, gEngfuncs.GetClientTime());
        }

        if (g_OrigCreatesmoke)
        {
            g_OrigCreatesmoke(args);
        }
    }

    void CL_HookEventHandler(char* name, void (*cb)(goldsrc::event_args_t*), CL_HookEventNext next)
    {
        if (name && std::strstr(name, "createsmoke"))
        {
            g_OrigCreatesmoke = cb;
            next->Invoke(name, CreateSmoke_Hook);
            return;
        }

        next->Invoke(name, cb);
    }

    void SolvePanelTree(vgui2::IPanel& panels, vgui2::VPANEL panel)
    {
        panels.Solve(panel);
        int child_count = panels.GetChildCount(panel);
        for (int i = 0; i < child_count; i++)
        {
            SolvePanelTree(panels, panels.GetChild(panel, i));
        }
    }

    bool FindScoreboard(ScoreboardUi& ui, vgui2::HPanel tracked_panel = vgui2::INVALID_PANEL)
    {
        hud::VguiSurface vgui = hud::FindVguiSurface(*eng());
        if (!vgui.factory || !vgui.surface)
        {
            return false;
        }

        ui.surface = vgui.surface;
        ui.panels = static_cast<vgui2::IPanel*>(vgui.factory(VGUI_PANEL_INTERFACE_VERSION_GS, nullptr));
        ui.vgui = static_cast<vgui2::IVGui*>(vgui.factory(VGUI_IVGUI_INTERFACE_VERSION_GS, nullptr));
        if (!ui.panels || !ui.vgui)
        {
            return false;
        }
        ui.root = ui.surface->GetEmbeddedPanel();
        if (tracked_panel != vgui2::INVALID_PANEL)
        {
            ui.panel = ui.vgui->HandleToPanel(tracked_panel);
            if (ui.panel)
            {
                return true;
            }
        }
        int child_count = ui.panels->GetChildCount(ui.root);
        for (int i = 0; i < child_count; i++)
        {
            ui.panel = RadarScoreboard_FindVisiblePanel(*ui.panels, ui.panels->GetChild(ui.root, i));
            if (ui.panel)
            {
                return true;
            }
        }
        return false;
    }

    int UserMsg_RadarHandler(const char* name, int size, void* data, UserMsg_RadarMsgNext next)
    {
        MessageReader reader(data, size);
        int index = reader.ReadByte();
        float x = reader.ReadCoord();
        float y = reader.ReadCoord();
        float z = reader.ReadCoord();

        if (g_Sinks.broadcast)
        {
            g_Sinks.broadcast->SetPlayer(index, {x, y, z}, gEngfuncs.GetClientTime());
        }

        return next->Invoke(name, size, data);
    }

    int UserMsg_BombDropHandler(const char* name, int size, void* data, UserMsg_RadarMsgNext next)
    {
        MessageReader reader(data, size);
        float x = reader.ReadCoord();
        float y = reader.ReadCoord();
        float z = reader.ReadCoord();
        int planted = reader.ReadByte();

        ncl_math::Vector3 pos{x, y, z};
        float time = gEngfuncs.GetClientTime();

        if (g_Sinks.broadcast)
        {
            if (pos == ncl_math::Vector3{})
            {
                g_Sinks.broadcast->ClearBomb(time); // engine "hide" sentinel
            }
            else
            {
                g_Sinks.broadcast->SetBomb(pos, planted != 0, time);
            }
        }

        return next->Invoke(name, size, data);
    }

    int UserMsg_BombPickupHandler(const char* name, int size, void* data, UserMsg_RadarMsgNext next)
    {
        if (g_Sinks.broadcast)
        {
            g_Sinks.broadcast->ClearBomb(gEngfuncs.GetClientTime());
        }

        return next->Invoke(name, size, data);
    }

    int UserMsg_HostagePosHandler(const char* name, int size, void* data, UserMsg_RadarMsgNext next)
    {
        MessageReader reader(data, size);
        reader.ReadByte(); // 1 on the batch a spawning player gets, 0 on the periodic updates
        int index = reader.ReadByte();
        float x = reader.ReadCoord();
        float y = reader.ReadCoord();
        float z = reader.ReadCoord();

        if (g_Sinks.broadcast)
        {
            g_Sinks.broadcast->SetHostage(index, {x, y, z}, gEngfuncs.GetClientTime());
        }

        return next->Invoke(name, size, data);
    }

    int UserMsg_HostageKHandler(const char* name, int size, void* data, UserMsg_RadarMsgNext next)
    {
        MessageReader reader(data, size);
        int index = reader.ReadByte();

        if (g_Sinks.broadcast)
        {
            g_Sinks.broadcast->KillHostage(index);
        }

        return next->Invoke(name, size, data);
    }
} // namespace

// Patches client.dll's own copy of the engine table: the stock client copies the engine
// functions into it in Initialize and calls them through the copy, so patching the engine's
// table would not reach it. NextClient's HUD text uses the engine table and stays unshifted.
void RadarHooks_PatchHudText()
{
    goldsrc::cl_enginefunc_t* ef = g_NitroApi->GetClientData()->gEngfuncs;

    if (!ef || g_PatchedEngTable)
    {
        return;
    }

    g_OriginalTextTable = *ef;
    g_TextBuffer.Initialize(*ef, SetEngineTextColor);
    ef->pfnDrawConsoleString = Hooked_DrawConsoleString;
    ef->pfnDrawString = Hooked_DrawString;
    ef->pfnDrawStringReverse = Hooked_DrawStringReverse;
    ef->pfnDrawCharacter = Hooked_DrawCharacter;
    ef->pfnVGUI2DrawCharacter = Hooked_VGUI2DrawCharacter;
    ef->pfnVGUI2DrawCharacterAdd = Hooked_VGUI2DrawCharacterAdd;
    g_PatchedEngTable = ef;
}

void RadarHooks_UnpatchHudText()
{
    if (g_PatchedEngTable)
    {
        g_PatchedEngTable->pfnDrawConsoleString = g_OriginalTextTable.pfnDrawConsoleString;
        g_PatchedEngTable->pfnDrawString = g_OriginalTextTable.pfnDrawString;
        g_PatchedEngTable->pfnDrawStringReverse = g_OriginalTextTable.pfnDrawStringReverse;
        g_PatchedEngTable->pfnDrawCharacter = g_OriginalTextTable.pfnDrawCharacter;
        g_PatchedEngTable->pfnVGUI2DrawCharacter = g_OriginalTextTable.pfnVGUI2DrawCharacter;
        g_PatchedEngTable->pfnVGUI2DrawCharacterAdd = g_OriginalTextTable.pfnVGUI2DrawCharacterAdd;
    }

    g_TextBuffer.Reset();
    g_PatchedEngTable = nullptr;
}

void RadarHooks_InitControl()
{
    CreateInterfaceFn factory = Sys_GetFactory("next_engine_mini.dll");
    g_Strings = factory ? static_cast<ClientStringsInterface*>(factory(CLIENT_STRINGS_INTERFACE_VERSION, nullptr)) : nullptr;
    if (!g_Strings)
    {
        Sys_Error("next_engine_mini.dll requires " CLIENT_STRINGS_INTERFACE_VERSION);
    }
    g_ShaderRenderer = static_cast<render::ShaderRendererInterface*>(factory(SHADER_RENDERER_INTERFACE_VERSION, nullptr));
    if (!g_ShaderRenderer)
    {
        Sys_Error("next_engine_mini.dll requires " SHADER_RENDERER_INTERFACE_VERSION);
    }
    gEngfuncs.pfnHookUserMsg("ncl_radar_v1", HandleRadarControl);
}

void RadarHooks_PollControl()
{
    if (!g_Sinks.control || eng()->client_static->state != goldsrc::ca_active)
    {
        return;
    }

    std::string command = g_Sinks.control->Poll(CurrentRecipient(), ControlTime(), g_ShaderRenderer->is_available());
    if (!command.empty() && !eng()->client_static->demoplayback)
    {
        gEngfuncs.pfnServerCmd(command.c_str());
    }
}

void RadarHooks_SetSinks(const RadarSinks& sinks)
{
    g_Sinks = sinks;
}

const RadarSinks& RadarHooks_Sinks()
{
    return g_Sinks;
}

void RadarHooks_ClearSinks()
{
    g_Sinks = RadarSinks{};
    g_Strings = nullptr;
    g_ShaderRenderer = nullptr;
}

void RadarHooks_FlushText()
{
    g_TextBuffer.Flush();
}

void RadarHooks_InvalidateGlyphMetrics()
{
    g_TextBuffer.InvalidateGlyphMetrics();
}

bool RadarHooks_IsScoreboardVisible()
{
    ScoreboardUi ui;
    return FindScoreboard(ui);
}

void RadarHooks_UpdateScoreboard(RadarScoreboard& placement, const RadarBox* radar)
{
    if (!radar && !placement.is_shifted())
    {
        return;
    }
    ScoreboardUi ui;
    // The stock client has multiple scoreboard panels with the same name.
    // Restore the exact panel we moved, even after it becomes hidden.
    if (!FindScoreboard(ui, placement.is_shifted() ? placement.get_panel() : vgui2::INVALID_PANEL))
    {
        placement.Reset();
        return;
    }

    for (vgui2::VPANEL parent = ui.panel; parent && parent != ui.root; parent = ui.panels->GetParent(parent))
    {
        if (!ui.panels->IsVisible(parent))
        {
            radar = nullptr;
            break;
        }
    }

    int screen_w;
    int screen_h;
    int x;
    int y;
    int wide;
    int tall;
    int local_x;
    int local_y;
    ui.surface->GetScreenSize(screen_w, screen_h);
    ui.panels->Solve(ui.panel);
    ui.panels->GetAbsPos(ui.panel, x, y);
    ui.panels->GetSize(ui.panel, wide, tall);
    ui.panels->GetPos(ui.panel, local_x, local_y);

    ncl_math::Aabb2 radar_bounds{};
    if (radar)
    {
        // HUD coordinates can differ from VGUI pixels when the engine scales the HUD.
        float scale_x = (float)screen_w / radar->screen_w;
        float scale_y = (float)screen_h / radar->screen_h;
        radar_bounds = {{radar->x * scale_x, radar->y * scale_y}, {(radar->x + radar->size) * scale_x, (radar->y + radar->size) * scale_y}};
    }
    ncl_math::Vector2 pos = placement.Update(
        ui.vgui->PanelToHandle(ui.panel),
        {{(float)x, (float)y}, {(float)(x + wide), (float)(y + tall)}},
        {(float)screen_w, (float)screen_h},
        radar ? &radar_bounds : nullptr
    );
    if (pos.x != (float)x || pos.y != (float)y)
    {
        ui.panels->SetPos(ui.panel, local_x + (int)pos.x - x, local_y + (int)pos.y - y);
        // Child clip rectangles and hit regions must follow in this frame as well.
        SolvePanelTree(*ui.panels, ui.panel);
    }
}

void RadarHooks_Subscribe(nitroapi::NitroApiInterface* nitro_api, std::vector<std::shared_ptr<nitroapi::Unsubscriber>>& unsub)
{
    nitroapi::ClientData* client_data = nitro_api->GetClientData();
    unsub.emplace_back(nitro_api->GetEngineData()->VGUI2_Draw_SetTextColor |= VGUI2_Draw_SetTextColorHandler);
    unsub.emplace_back(nitro_api->GetEngineData()->CL_ClearState += [](goldsrc::qboolean) {
        if (g_Sinks.control)
        {
            if (eng()->client_static->state == goldsrc::ca_disconnected)
            {
                *g_Sinks.control = {};
            }
            else
            {
                g_Sinks.control->ResetMap();
            }
        }
    });
    unsub.emplace_back(nitro_api->GetEngineData()->CL_HookEvent |= CL_HookEventHandler);
    unsub.emplace_back(client_data->UserMsg_Radar |= UserMsg_RadarHandler);
    unsub.emplace_back(client_data->UserMsg_BombDrop |= UserMsg_BombDropHandler);
    unsub.emplace_back(client_data->UserMsg_BombPickup |= UserMsg_BombPickupHandler);
    unsub.emplace_back(client_data->UserMsg_HostagePos |= UserMsg_HostagePosHandler);
    unsub.emplace_back(client_data->UserMsg_HostageK |= UserMsg_HostageKHandler);
}
