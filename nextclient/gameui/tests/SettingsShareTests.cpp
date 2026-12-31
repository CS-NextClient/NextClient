#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include <goldsrc/client_api.h>
#include <gtest/gtest.h>
#include <hud/radar_cvars.h>

#include "GameUi/OptionsDialog/RadarPreview.h"
#include "GameUi/SettingsShare.h"

using namespace settings_code;

namespace
{
    goldsrc::cl_enginefunc_t g_Engine{};
    std::unordered_map<std::string, std::string> g_Cvars;
    std::unordered_set<std::string> g_Locked;
    std::string g_Code;
    std::string g_Output;
    void (*g_Import)();

    class SettingsShareTest : public testing::Test
    {
    protected:
        void SetUp() override
        {
            g_Cvars.clear();
            g_Locked.clear();
            g_Output.clear();
            g_Engine.pfnGetCvarFloat = ReadNumber;
            g_Engine.pfnGetCvarString = ReadString;
            g_Engine.Cvar_Set = WriteString;
            g_Engine.Cmd_Argc = [] { return 2; };
            g_Engine.Cmd_Argv = [](int) { return g_Code.data(); };
            g_Engine.Con_Printf = Print;
            g_Engine.pfnAddCommand = RegisterCommand;
            settings_share::RegisterCommands();
        }

    private:
        static float ReadNumber(const char* name)
        {
            return std::strtof(g_Cvars[name].c_str(), nullptr);
        }

        static char* ReadString(const char* name)
        {
            return g_Cvars[name].data();
        }

        static void WriteString(const char* name, const char* value)
        {
            if (!g_Locked.contains(name))
            {
                g_Cvars[name] = value;
            }
        }

        static int RegisterCommand(const char* name, void (*command)())
        {
            if (std::string_view(name) == "ncl_settings_import")
            {
                g_Import = command;
            }
            return 1;
        }

        static void Print(const char* format, ...)
        {
            char text[1024];
            va_list args;
            va_start(args, format);
            std::vsnprintf(text, sizeof(text), format, args);
            va_end(args);
            g_Output += text;
        }
    };
} // namespace

goldsrc::cl_enginefunc_t* engine = &g_Engine;

bool settings_share::IsServerControlledCvar(const char* name)
{
    return g_Locked.contains(name);
}

TEST_F(SettingsShareTest, HudCodeRestoresFourChannelsAndBlendOnly)
{
    g_Cvars["hud_color"] = "51 102 153 0";
    g_Cvars["hud_color_blend"] = "1";
    Values values = settings_share::ReadCvars();
    std::optional<Decoded> decoded = Decode(Encode(values, 1 << kHud));
    ASSERT_TRUE(decoded);

    g_Cvars.clear();
    settings_share::WriteCvars(*decoded);

    EXPECT_EQ(g_Cvars.size(), 2u);
    EXPECT_EQ(g_Cvars["hud_color"], "51 102 153 0");
    EXPECT_EQ(g_Cvars["hud_color_blend"], "1");
}

TEST_F(SettingsShareTest, InvalidHudSettingsExportAsDisplayed)
{
    g_Cvars["hud_color"] = "1 2 3";
    g_Cvars["hud_color_blend"] = "2";
    Values values = settings_share::ReadCvars();

    EXPECT_EQ(values[kHudColorR], 255);
    EXPECT_EQ(values[kHudColorG], 160);
    EXPECT_EQ(values[kHudColorB], 0);
    EXPECT_EQ(values[kHudColorA], 255);
    EXPECT_EQ(values[kHudColorBlend], 0);
}

TEST_F(SettingsShareTest, LockedHudImportReportsBothSkippedSettingsAndCanBeRetried)
{
    g_Cvars["hud_color"] = "51 102 153 0";
    g_Cvars["hud_color_blend"] = "1";
    g_Code = Encode(settings_share::ReadCvars(1 << kHud), 1 << kHud);
    g_Cvars["hud_color"] = "1 2 3 4";
    g_Cvars["hud_color_blend"] = "0";
    g_Locked = {"hud_color", "hud_color_blend"};
    ASSERT_NE(g_Import, nullptr);
    g_Import();

    EXPECT_EQ(g_Output, "Skipped settings: hud_color, hud_color_blend\n");
    EXPECT_EQ(g_Cvars["hud_color"], "1 2 3 4");
    EXPECT_EQ(g_Cvars["hud_color_blend"], "0");

    g_Locked.clear();
    g_Output.clear();
    g_Import();

    EXPECT_EQ(g_Output, "Settings applied\n");
    EXPECT_EQ(g_Cvars["hud_color"], "51 102 153 0");
    EXPECT_EQ(g_Cvars["hud_color_blend"], "1");
}

TEST_F(SettingsShareTest, LockedHudImportRejectsEvenTheCurrentServerValues)
{
    g_Cvars["hud_color"] = "51 102 153 0";
    g_Cvars["hud_color_blend"] = "1";
    g_Locked = {"hud_color", "hud_color_blend"};
    g_Code = Encode(settings_share::ReadCvars(1 << kHud), 1 << kHud);
    ASSERT_NE(g_Import, nullptr);
    g_Import();

    EXPECT_EQ(g_Output, "Skipped settings: hud_color, hud_color_blend\n");
}

TEST_F(SettingsShareTest, PartialImportKeepsAcceptedValuesAndNamesEachRejectedCvarOnce)
{
    g_Locked = {"cl_crosshair_color", "hud_color_blend"};
    g_Cvars["hud_color_blend"] = "0";
    g_Cvars["cl_crosshair_color"] = "1 2 3";
    Decoded decoded{(1 << kCrosshair) | (1 << kHud), {}};
    settings_share::StoreHud(decoded.values, {4, 5, 6, 7}, hud::BlendMode::Alpha);

    EXPECT_EQ(settings_share::WriteCvars(decoded), "cl_crosshair_color, hud_color_blend");
    EXPECT_EQ(g_Cvars["hud_color"], "4 5 6 7");
    EXPECT_EQ(g_Cvars["hud_color_blend"], "0");
    EXPECT_EQ(g_Cvars["cl_crosshair_color"], "1 2 3");
}

TEST_F(SettingsShareTest, FractionalViewAndCrosshairTogglesFollowTheirConsumers)
{
    g_Cvars["cl_bob_camera"] = "-0.25";
    g_Cvars["cl_dynamiccrosshair"] = "0.25";
    g_Cvars["cl_crosshair_translucent"] = "0.25";
    g_Cvars["viewmodel_disable_shift"] = "0.75";
    std::optional<Decoded> decoded = Decode(Encode(settings_share::ReadCvars(), (1 << kCamera) | (1 << kModel) | (1 << kCrosshair)));
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->values[kBobCamera], 1);
    EXPECT_EQ(decoded->values[kDynamicCrosshair], 1);
    EXPECT_EQ(decoded->values[kCrosshairTranslucent], 1);
    EXPECT_EQ(decoded->values[kViewmodelDisableShift], 0);

    g_Cvars["viewmodel_disable_shift"] = "1.25";
    EXPECT_EQ(settings_share::ReadCvars()[kViewmodelDisableShift], 1);
    g_Cvars["viewmodel_disable_shift"] = "2";
    EXPECT_EQ(settings_share::ReadCvars()[kViewmodelDisableShift], 0);
}

TEST_F(SettingsShareTest, FractionalRadarTogglesExportAccordingToTheirConsumers)
{
    g_Cvars["hud_radar_names"] = "0.25";
    g_Cvars["hud_radar_map_shift"] = "-0.25";
    g_Cvars["hud_radar_mode"] = "0.75";
    g_Cvars["hud_radar_map_mode"] = "6";
    g_Cvars["hud_radar_opacity"] = "0.25";
    std::optional<Decoded> decoded = Decode(Encode(settings_share::ReadCvars(), 1 << kRadar));
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->values[kRadarNames], 1);
    EXPECT_EQ(decoded->values[kRadarMapShift], 1);
    EXPECT_EQ(decoded->values[kRadarMode], 0);
    EXPECT_EQ(decoded->values[kRadarMapMode], 6);
    EXPECT_FLOAT_EQ(decoded->values[kRadarOpacity], 0.25f);
}

TEST_F(SettingsShareTest, RadarCodeRestoresAllArchivedRadarSettingsOnly)
{
    for (const cvars::CvarDefinition& definition : radar::kCvarDefinitions)
    {
        g_Cvars[definition.name] = definition.default_value;
    }
    g_Cvars["hud_radar_map_mode"] = "6";
    g_Cvars["hud_radar_opacity"] = "31.87";
    g_Cvars["hud_radar_allies"] = "0";

    Values values = settings_share::ReadCvars();
    std::optional<Decoded> decoded = Decode(Encode(values, 1 << kRadar));
    ASSERT_TRUE(decoded);

    g_Cvars.clear();
    settings_share::WriteCvars(*decoded);

    EXPECT_EQ(g_Cvars.size(), std::size(radar::kCvarDefinitions));
    for (const cvars::CvarDefinition& definition : radar::kCvarDefinitions)
    {
        EXPECT_TRUE(g_Cvars.contains(definition.name)) << definition.name;
    }
    EXPECT_EQ(g_Cvars["hud_radar_map_mode"], "6");
    EXPECT_EQ(g_Cvars["hud_radar_opacity"], "31.87");
    EXPECT_EQ(g_Cvars["hud_radar_allies"], "0");
}

TEST_F(SettingsShareTest, PendingRadarImportCanBeSharedAndCanceledWithoutWritingCvars)
{
    g_Cvars["hud_radar_scale"] = "1.25";
    Values imported{};
    imported[kRadarScale] = 2.75f;

    settings_share::RadarSettings radar_settings;
    radar_settings.Import(imported);
    EXPECT_FLOAT_EQ(radar_settings.Read()[kRadarScale], 2.75f);
    EXPECT_EQ(g_Cvars["hud_radar_scale"], "1.25");

    radar_settings.Reset();
    radar_settings.Apply();
    EXPECT_FLOAT_EQ(radar_settings.Read()[kRadarScale], 1.25f);
}

TEST_F(SettingsShareTest, ApplyPreservesLaterRadarEditsAndConsumesTheImport)
{
    g_Cvars["hud_radar_scale"] = "1.25";
    g_Cvars["hud_radar_map_scale"] = "1";
    Values imported{};
    imported[kRadarScale] = 2.75f;
    imported[kRadarMapScale] = 0.75f;

    settings_share::RadarSettings radar_settings;
    radar_settings.Import(imported);
    g_Cvars["hud_radar_map_scale"] = "1.543219";
    EXPECT_FLOAT_EQ(radar_settings.Read()[kRadarMapScale], 1.543219f);

    radar_settings.Apply();
    EXPECT_EQ(g_Cvars["hud_radar_scale"], "2.75");
    EXPECT_EQ(g_Cvars["hud_radar_map_scale"], "1.543219");

    g_Cvars["hud_radar_scale"] = "1.25";
    radar_settings.Apply();
    EXPECT_EQ(g_Cvars["hud_radar_scale"], "1.25");
}

TEST_F(SettingsShareTest, ConfirmedRadarDefaultOverridesImportEvenWhenItMatchesTheOriginal)
{
    g_Cvars["hud_radar_names"] = "0";
    Values imported{};
    imported[kRadarNames] = 1;
    imported[kRadarAllies] = 1;
    settings_share::RadarSettings radar_settings;
    radar_settings.Import(imported);
    EXPECT_EQ(radar_settings.Read()[kRadarNames], 1);

    settings_share::RadarPreview preview;
    preview.Set(kRadarNames, 0);
    preview.Confirm(kRadarNames, &radar_settings);
    preview.Restore();

    std::optional<Decoded> exported = Decode(Encode(radar_settings.Read(), 1 << kRadar));
    ASSERT_TRUE(exported);
    EXPECT_EQ(exported->values[kRadarNames], 0);
    EXPECT_EQ(exported->values[kRadarAllies], 1);
    radar_settings.Apply();
    EXPECT_EQ(g_Cvars["hud_radar_names"], "0");
    EXPECT_EQ(g_Cvars["hud_radar_allies"], "1");
}

TEST_F(SettingsShareTest, RadarApplyThenDiscardLeavesImportedModePendingAndKeepsConfirmedNames)
{
    g_Cvars["hud_radar_map_mode"] = "3";
    g_Cvars["hud_radar_names"] = "0";
    Values imported{};
    imported[kRadarMapMode] = 6;
    settings_share::RadarSettings radar_settings;
    radar_settings.Import(imported);

    settings_share::RadarPreview preview;
    Values initial = radar_settings.Read();
    EXPECT_EQ(radar::MapModeFromCvar(initial[kRadarMapMode]), radar::MapMode::SliceFlat);
    preview.Set(kRadarMapMode, initial[kRadarMapMode]);
    preview.Set(kRadarNames, 1);
    preview.Confirm(kRadarNames, &radar_settings);
    preview.Set(kRadarNames, 0);
    preview.Set(kRadarMapMode, 5);
    preview.Restore();

    EXPECT_EQ(g_Cvars["hud_radar_names"], "1");
    EXPECT_EQ(g_Cvars["hud_radar_map_mode"], "3");
    EXPECT_EQ(radar_settings.Read()[kRadarMapMode], 6);
    radar_settings.Apply();
    EXPECT_EQ(g_Cvars["hud_radar_map_mode"], "6");
    EXPECT_EQ(g_Cvars["hud_radar_names"], "1");
}

TEST_F(SettingsShareTest, CancelRadarPreviewAndOuterImportPreservesExactOriginalValues)
{
    g_Cvars["hud_radar_scale"] = "1.543219";
    Values imported{};
    imported[kRadarScale] = 2.75f;
    settings_share::RadarSettings radar_settings;
    radar_settings.Import(imported);

    settings_share::RadarPreview preview;
    preview.Set(kRadarScale, radar_settings.Read()[kRadarScale]);
    preview.Set(kRadarScale, 1.5f);
    preview.Restore();
    EXPECT_EQ(g_Cvars["hud_radar_scale"], "1.543219");
    EXPECT_FLOAT_EQ(radar_settings.Read()[kRadarScale], 2.75f);
    radar_settings.Reset();
    radar_settings.Apply();
    EXPECT_EQ(g_Cvars["hud_radar_scale"], "1.543219");
}

TEST_F(SettingsShareTest, OldCodeLeavesHudAndRadarUntouched)
{
    std::optional<Decoded> decoded = Decode("NCL-H_P8AgGlRrRqBCisfgA9dS4lMNLFQP0");
    ASSERT_TRUE(decoded);

    settings_share::WriteCvars(*decoded);

    EXPECT_FALSE(g_Cvars.contains("hud_color"));
    EXPECT_FALSE(g_Cvars.contains("hud_color_blend"));
    for (const cvars::CvarDefinition& definition : radar::kCvarDefinitions)
    {
        EXPECT_FALSE(g_Cvars.contains(definition.name)) << definition.name;
    }
}

TEST_F(SettingsShareTest, ConsoleSectionNamesAcceptEitherCase)
{
    EXPECT_EQ(settings_share::SectionByName("Radar"), kRadar);
    EXPECT_EQ(settings_share::SectionByName("HUD"), kHud);
}
