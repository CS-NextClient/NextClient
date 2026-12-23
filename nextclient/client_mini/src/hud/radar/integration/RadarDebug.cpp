#include "RadarDebug.h"

#include <goldsrc/client_api.h>
#include <goldsrc/cvar.h>

#include "main.h"
#include "hud/radar/control/Control.h"
#include "RadarLayersDump.h"
#include "RadarHooks.h"
#include "hud/radar/layers/PlayersLayer.h"

namespace
{
    constexpr size_t kConsoleChunkSize = 512;
    goldsrc::cvar_t* g_Enabled{};
    bool g_LayersCommandRegistered{};

    void DumpControl()
    {
        const radar::control::Control* control = RadarHooks_Sinks().control;
        if (!control)
        {
            return;
        }

        const radar::control::State& state = control->get_state();
        gEngfuncs.Con_Printf(
            "radar: context=%u revision=%u round=%u recovery=%d names=%d span=%.2f..%.2f sites=%d sprites=%u cover=%d signal=%d "
            "border=%d self=%d alpha=%d fps=%.1f\n",
            control->get_context(),
            control->get_revision(),
            control->get_round(),
            (int)control->is_recovering(),
            (int)state.policy.names,
            state.policy.min_span,
            state.policy.max_span,
            state.sites ? (int)state.sites->size() : -1,
            (unsigned)state.sprites.size(),
            (int)state.cover.has_value(),
            (int)state.policy.signal,
            (int)(state.cover && state.cover->keep_border),
            (int)state.policy.show_self,
            state.cover ? state.cover->color.a : 0,
            state.cover ? state.cover->fps : 0.0f
        );
    }

    void DumpMarkers()
    {
        const PlayersLayer* players = RadarHooks_Sinks().players;
        if (players)
        {
            players->DumpMarkers();
        }
    }

    void DumpLayers()
    {
        const RadarSinks& sinks = RadarHooks_Sinks();
        std::string dump = RadarLayersDump_Format(
            sinks.map_layers,
            sinks.layer_selection,
            sinks.layer_cache,
            sinks.map_name ? sinks.map_name : "",
            sinks.correction_path ? sinks.correction_path : "",
            sinks.analysis_ms ? *sinks.analysis_ms : 0.0f,
            sinks.layer_lifecycle,
            sinks.layer_preparation,
            sinks.layer_image_waiting_reason
        );
        size_t start = 0;

        while (start < dump.size())
        {
            std::string chunk = dump.substr(start, kConsoleChunkSize);
            gEngfuncs.Con_Printf("%s", chunk.c_str());
            start += chunk.size();
        }
    }

} // namespace

void RadarDebug_Init()
{
    g_Enabled = gEngfuncs.pfnRegisterVariable("hud_radar_debug", "0", 0);

    if (!g_LayersCommandRegistered)
    {
        gEngfuncs.pfnAddCommand("radar_control_dump", DumpControl);
        gEngfuncs.pfnAddCommand("radar_layers_dump", DumpLayers);
        gEngfuncs.pfnAddCommand("radar_markers_dump", DumpMarkers);
        g_LayersCommandRegistered = true;
    }
}

bool RadarDebug_IsEnabled()
{
    return g_Enabled != nullptr && g_Enabled->value != 0.0f;
}
