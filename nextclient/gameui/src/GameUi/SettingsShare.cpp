#include "SettingsShare.h"

#include <cstdio>
#include <string>

#include <crosshair/crosshair.h>
#include <tier1/strtools.h>
#include <vgui/ISystem.h>
#include <vgui_controls/Controls.h>

#include "GameUi.h"

using namespace settings_code;

namespace settings_share
{
    namespace
    {
        constexpr uint8_t kRadarMask = 1 << kRadar;

        void WriteNumber(const char* name, float number)
        {
            // %g drops the float noise of the step arithmetic.
            char value[32];
            V_sprintf_safe(value, "%g", number);
            engine->Cvar_Set(name, value);
        }

        void OnCmdExport()
        {
            uint8_t sections = 0;

            for (int i = 1; i < engine->Cmd_Argc(); i++)
            {
                int section = SectionByName(engine->Cmd_Argv(i));
                if (section < 0)
                {
                    engine->Con_Printf("Unknown section \"%s\". Sections:", engine->Cmd_Argv(i));
                    for (const char* name : kSectionNames)
                    {
                        engine->Con_Printf(" %s", name);
                    }
                    engine->Con_Printf("\n");

                    return;
                }

                sections |= 1 << section;
            }

            if (sections == 0)
            {
                sections = kAllSections;
            }

            std::string code = Encode(ReadCvars(sections), sections);
            vgui2::system()->SetClipboardText(code.c_str(), static_cast<int>(code.size()));

            engine->Con_Printf("%s\n(copied to the clipboard)\n", code.c_str());
        }

        void OnCmdImport()
        {
            if (engine->Cmd_Argc() != 2)
            {
                engine->Con_Printf("Usage: ncl_settings_import <code>\n");
                return;
            }

            std::optional<Decoded> decoded = Decode(engine->Cmd_Argv(1));
            if (!decoded)
            {
                engine->Con_Printf("Not a settings code, or one from a newer NextClient\n");
                return;
            }

            WriteCvars(*decoded);
            engine->Con_Printf("Settings applied\n");
        }
    }

    Values RadarSettings::Read() const
    {
        Values values = ReadCvars(kRadarMask);
        if (!pending_)
        {
            return values;
        }

        // Edits made in the separate radar dialog after import take precedence.
        for (int i = 0; i < kFieldCount; i++)
        {
            if (kFields[i].section == kRadar && values[i] == pending_->original[i])
            {
                values[i] = pending_->imported[i];
            }
        }

        return values;
    }

    void RadarSettings::Import(const Values& values)
    {
        pending_ = Pending{ReadCvars(kRadarMask), values};
    }

    void RadarSettings::Apply()
    {
        if (!pending_)
        {
            return;
        }

        for (int i = 0; i < kFieldCount; i++)
        {
            const Field& field = kFields[i];
            if (field.section == kRadar && engine->pfnGetCvarFloat(field.cvar) == pending_->original[i])
            {
                WriteNumber(field.cvar, pending_->imported[i]);
            }
        }

        Reset();
    }

    void RadarSettings::Reset()
    {
        pending_.reset();
    }

    void StoreHud(Values& values, ncl_math::Color color, hud::BlendMode blend)
    {
        values[kHudColorR] = color.r;
        values[kHudColorG] = color.g;
        values[kHudColorB] = color.b;
        values[kHudColorA] = color.a;
        values[kHudColorBlend] = static_cast<float>(blend);
    }

    ncl_math::Color GetHudColor(const Values& values)
    {
        return {
            static_cast<int>(values[kHudColorR]),
            static_cast<int>(values[kHudColorG]),
            static_cast<int>(values[kHudColorB]),
            static_cast<int>(values[kHudColorA])
        };
    }

    ncl_math::Color ReadHudColor()
    {
        const char* color = engine->pfnGetCvarString(cvars::kHudColor.name);
        return hud::ColorFromValue(color ? color : "");
    }

    void WriteHudColor(ncl_math::Color color)
    {
        char rgba[16];
        V_sprintf_safe(rgba, "%d %d %d %d", color.r, color.g, color.b, color.a);
        engine->Cvar_Set(cvars::kHudColor.name, rgba);
    }

    Values ReadCvars(uint8_t sections)
    {
        Values values{};

        for (int i = 0; i < kFieldCount; i++)
        {
            const Field& field = kFields[i];
            if (field.section != kHud && ((sections >> field.section) & 1))
            {
                values[i] = engine->pfnGetCvarFloat(field.cvar);
            }
        }

        if (sections & (1 << kCrosshair))
        {
            values[kCrosshairSize] = static_cast<float>(crosshair::SizeIndex(engine->pfnGetCvarString(cvars::kCrosshairSize.name)));

            int r = 0, g = 0, b = 0;
            sscanf(engine->pfnGetCvarString(cvars::kCrosshairColor.name), "%d %d %d", &r, &g, &b);
            values[kCrosshairColorR] = static_cast<float>(r);
            values[kCrosshairColorG] = static_cast<float>(g);
            values[kCrosshairColorB] = static_cast<float>(b);
        }

        if (sections & (1 << kHud))
        {
            hud::BlendMode blend = hud::BlendModeFromValue(engine->pfnGetCvarFloat(cvars::kHudColorBlend.name));
            StoreHud(values, ReadHudColor(), blend);
        }

        return values;
    }

    void WriteCvars(const Decoded& decoded)
    {
        const Values& values = decoded.values;
        char value[32];

        for (int i = 0; i < kFieldCount; i++)
        {
            if (!((decoded.sections >> kFields[i].section) & 1))
            {
                continue;
            }

            switch (i)
            {
            case kCrosshairSize:
                engine->Cvar_Set(kFields[i].cvar, crosshair::kSizes[static_cast<int>(values[i])].name);
                break;

            case kCrosshairColorR:
                V_snprintf(value, sizeof(value), "%d %d %d",
                    static_cast<int>(values[kCrosshairColorR]), static_cast<int>(values[kCrosshairColorG]), static_cast<int>(values[kCrosshairColorB]));
                engine->Cvar_Set(kFields[i].cvar, value);
                break;

            case kHudColorR:
                WriteHudColor(GetHudColor(values));
                break;

            case kCrosshairColorG:
            case kCrosshairColorB:
            case kHudColorG:
            case kHudColorB:
            case kHudColorA:
                break;

            default:
                WriteNumber(kFields[i].cvar, values[i]);
                break;
            }
        }
    }

    int SectionByName(const char* name)
    {
        for (int i = 0; i < kSectionCount; i++)
        {
            if (V_stricmp(name, kSectionNames[i]) == 0)
            {
                return i;
            }
        }

        return -1;
    }

    void RegisterCommands()
    {
        engine->pfnAddCommand("ncl_settings_export", OnCmdExport);
        engine->pfnAddCommand("ncl_settings_import", OnCmdImport);
    }
}
