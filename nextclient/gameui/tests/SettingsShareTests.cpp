#include <gtest/gtest.h>

#include <cstdlib>
#include <string>
#include <unordered_map>

#include <goldsrc/client_api.h>
#include <hud/radar_cvars.h>

#include "GameUi/SettingsShare.h"

using namespace settings_code;

namespace
{
    goldsrc::cl_enginefunc_t g_Engine{};
    std::unordered_map<std::string, std::string> g_Cvars;

    class SettingsShareTest : public testing::Test
    {
    protected:
        void SetUp() override
        {
            g_Cvars.clear();
            g_Engine.pfnGetCvarFloat = ReadNumber;
            g_Engine.pfnGetCvarString = ReadString;
            g_Engine.Cvar_Set = WriteString;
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
            g_Cvars[name] = value;
        }
    };
} // namespace

goldsrc::cl_enginefunc_t* engine = &g_Engine;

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
