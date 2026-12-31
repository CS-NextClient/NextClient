#include "SettingsShare.h"

#include <cstdio>
#include <string>

#include <crosshair/crosshair.h>
#include <tier1/strtools.h>
#include <vgui/ISystem.h>
#include <vgui_controls/Controls.h>

#include "GameUi.h"
#include "OptionsDialog/RadarPreview.h"

using namespace settings_code;

namespace settings_share
{
    namespace
    {
        constexpr uint8_t kRadarMask = 1 << kRadar;

        bool WriteString(const char* name, const char* value)
        {
            if (IsServerControlledCvar(name))
            {
                return false;
            }

            engine->Cvar_Set(name, value);
            const char* actual = engine->pfnGetCvarString(name);
            return actual && V_strcmp(actual, value) == 0;
        }

        bool WriteNumber(const char* name, float number)
        {
            // %g drops the float noise of the step arithmetic.
            char value[32];
            V_sprintf_safe(value, "%g", number);
            return WriteString(name, value);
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

            std::string skipped = WriteCvars(*decoded);
            if (skipped.empty())
            {
                engine->Con_Printf("Settings applied\n");
            }
            else
            {
                engine->Con_Printf("Skipped settings: %s\n", skipped.c_str());
            }
        }
    }

    Values RadarSettings::Read() const
    {
        Values values = ReadCvars(kRadarMask);
        for (int i = 0; i < kFieldCount; i++)
        {
            if (pending_[i] && engine->pfnGetCvarFloat(kFields[i].cvar) == pending_[i]->original)
            {
                values[i] = pending_[i]->imported;
            }
        }

        return values;
    }

    void RadarSettings::Import(const Values& values)
    {
        for (int i = 0; i < kFieldCount; i++)
        {
            if (kFields[i].section == kRadar)
            {
                pending_[i] = Pending{engine->pfnGetCvarFloat(kFields[i].cvar), values[i]};
            }
        }
    }

    void RadarSettings::Confirm(FieldId field)
    {
        pending_[field].reset();
    }

    void RadarSettings::Apply()
    {
        for (int i = 0; i < kFieldCount; i++)
        {
            // A console edit after import also supersedes the pending value.
            if (pending_[i] && engine->pfnGetCvarFloat(kFields[i].cvar) == pending_[i]->original)
            {
                WriteNumber(kFields[i].cvar, pending_[i]->imported);
            }
        }

        Reset();
    }

    void RadarSettings::Reset()
    {
        pending_.fill(std::nullopt);
    }

    void RadarPreview::Set(FieldId field, float value)
    {
        const char* name = kFields[field].cvar;
        if (!originals_[field])
        {
            originals_[field] = engine->pfnGetCvarString(name);
        }

        WriteNumber(name, value);
    }

    void RadarPreview::Confirm(FieldId field, RadarSettings* settings)
    {
        originals_[field].reset();
        if (settings)
        {
            settings->Confirm(field);
        }
    }

    void RadarPreview::Restore()
    {
        for (int i = 0; i < kFieldCount; i++)
        {
            if (originals_[i])
            {
                engine->Cvar_Set(kFields[i].cvar, originals_[i]->c_str());
                originals_[i].reset();
            }
        }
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

    bool WriteHudColor(ncl_math::Color color)
    {
        char rgba[16];
        V_sprintf_safe(rgba, "%d %d %d %d", color.r, color.g, color.b, color.a);
        return WriteString(cvars::kHudColor.name, rgba);
    }

    bool WriteHudBlend(hud::BlendMode blend)
    {
        return WriteNumber(cvars::kHudColorBlend.name, static_cast<float>(blend));
    }

    bool ReadToggle(FieldId id)
    {
        float value = engine->pfnGetCvarFloat(kFields[id].cvar);
        switch (id)
        {
            case kRadarMode:
                return value >= 1.0f;

            case kViewmodelDisableShift:
                return value >= 1.0f && value < 2.0f;

            case kCrosshairTranslucent:
                return value > 0.0f;

            default:
                return value != 0.0f;
        }
    }

    Values ReadCvars(uint8_t sections)
    {
        Values values{};

        for (int i = 0; i < kFieldCount; i++)
        {
            const Field& field = kFields[i];
            if (field.section != kHud && ((sections >> field.section) & 1))
            {
                bool toggle = field.min == 0 && field.max == 1 && field.step == 1;
                values[i] = toggle ? static_cast<float>(ReadToggle(static_cast<FieldId>(i))) : engine->pfnGetCvarFloat(field.cvar);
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

    std::string WriteCvars(const Decoded& decoded)
    {
        const Values& values = decoded.values;
        std::string skipped;
        char value[32];

        for (int i = 0; i < kFieldCount; i++)
        {
            if (!((decoded.sections >> kFields[i].section) & 1))
            {
                continue;
            }

            bool accepted = false;
            switch (i)
            {
            case kCrosshairSize:
                accepted = WriteString(kFields[i].cvar, crosshair::kSizes[static_cast<int>(values[i])].name);
                break;

            case kCrosshairColorR:
                V_snprintf(value, sizeof(value), "%d %d %d",
                    static_cast<int>(values[kCrosshairColorR]), static_cast<int>(values[kCrosshairColorG]), static_cast<int>(values[kCrosshairColorB]));
                accepted = WriteString(kFields[i].cvar, value);
                break;

            case kHudColorR:
                accepted = WriteHudColor(GetHudColor(values));
                break;

            case kHudColorBlend:
                accepted = WriteHudBlend(hud::BlendModeFromValue(values[i]));
                break;

            case kCrosshairColorG:
            case kCrosshairColorB:
            case kHudColorG:
            case kHudColorB:
            case kHudColorA:
                continue;

            default:
                accepted = WriteNumber(kFields[i].cvar, values[i]);
                break;
            }

            if (!accepted)
            {
                if (!skipped.empty())
                {
                    skipped += ", ";
                }
                skipped += kFields[i].cvar;
            }
        }

        return skipped;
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
