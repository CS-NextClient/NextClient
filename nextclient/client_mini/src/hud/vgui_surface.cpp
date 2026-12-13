#include "hud/vgui_surface.h"

#include <vgui/ISurfaceNext.h>

#include <nitroapi/modules/engine/EngineData.h>

hud::VguiSurface hud::FindVguiSurface([[maybe_unused]] const nitroapi::EngineData& engine)
{
#ifdef _WIN32
    CreateInterfaceFn factory = Sys_GetFactory("vgui2.dll");
    vgui2::ISurface* surface = engine.vgui2_surface ? static_cast<vgui2::ISurface*>(*engine.vgui2_surface) : nullptr;
#else
    CreateInterfaceFn factory = Sys_GetFactory("vgui2.so");
    vgui2::ISurface* surface = factory ? static_cast<vgui2::ISurfaceNext*>(factory(VGUI_SURFACE_NEXT_INTERFACE_VERSION, nullptr)) : nullptr;
#endif

    return {factory, surface};
}
