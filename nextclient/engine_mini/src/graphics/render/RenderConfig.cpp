#include "RenderConfig.h"

#include <next_engine_mini/render_cvars.h>

#include "engine.h"
#include "common/cvar.h"
#include "render_debug.h"

namespace render
{
    RenderConfig g_RenderCfg;

    namespace
    {
        // A name missing from the shared table yields a null name here and fails the build,
        // instead of silently registering a wrong default at runtime.
        constexpr cvars::CvarDefinition kDebugOutputDef = render::FindCvar("gl_debug_output");
        static_assert(kDebugOutputDef.name != nullptr);

        constexpr cvars::CvarDefinition kTestQuadDef = render::FindCvar("r_test_quad");
        static_assert(kTestQuadDef.name != nullptr);

        // Flags come from the shared table with the name and the default, so a cvar that has to
        // survive a restart cannot be given the flag in one place and registered without it in
        // another.
        goldsrc::cvar_t g_DebugOutput = {kDebugOutputDef.name, const_cast<char*>(kDebugOutputDef.default_value), kDebugOutputDef.flags};
        goldsrc::cvar_t g_TestQuad = {kTestQuadDef.name, const_cast<char*>(kTestQuadDef.default_value), kTestQuadDef.flags};

        void OnDebugOutputChanged(goldsrc::cvar_t* cvar)
        {
            Debug_Apply();
        }

        cvarhook_t g_DebugOutputHook = {OnDebugOutputChanged, nullptr, nullptr};
    } // namespace

    void Config_Init()
    {
        Cvar_RegisterVariable(&g_DebugOutput);
        Cvar_RegisterVariable(&g_TestQuad);

        Cvar_HookVariable(g_DebugOutput.name, &g_DebugOutputHook);

        g_RenderCfg.debug_output = &g_DebugOutput;
        g_RenderCfg.test_quad = &g_TestQuad;
    }
} // namespace render
