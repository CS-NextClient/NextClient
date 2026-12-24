#pragma once

#include <goldsrc/cvar.h>

namespace render
{
    struct RenderConfig
    {
        goldsrc::cvar_t* debug_output;
        goldsrc::cvar_t* test_quad;
    };

    extern RenderConfig g_RenderCfg;

    void Config_Init();
} // namespace render
