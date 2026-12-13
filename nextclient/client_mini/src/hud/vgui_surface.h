#pragma once

#include <interface.h>

namespace nitroapi
{
    struct EngineData;
}

namespace vgui2
{
    class ISurface;
}

namespace hud
{
    struct VguiSurface
    {
        CreateInterfaceFn factory{};
        vgui2::ISurface* surface{};
    };

    VguiSurface FindVguiSurface(const nitroapi::EngineData& engine);
} // namespace hud
