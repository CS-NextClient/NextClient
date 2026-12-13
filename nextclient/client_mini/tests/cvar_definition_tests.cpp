#include <string_view>

#include <gtest/gtest.h>

#include <cvars/CvarDefinition.h>
#include <cvars/cvar_defaults.h>
#include <goldsrc/cvar.h>
#include <hud/hud_color.h>
#include <hud/radar_cvars.h>

namespace
{
    constexpr cvars::CvarDefinition kDefinitions[] = {
        {"test_scale", "1.5", -2.0f, 3.0f, 8},
        {"test_scale_max", "2", 0.0f, 4.0f, 16},
    };

    constexpr cvars::CvarDefinition kCompileTime = cvars::FindDefinition(kDefinitions, "test_scale");
    static_assert(kCompileTime.flags == 8);
    static_assert(cvars::FindDefinition(kDefinitions, "unknown").name == nullptr);
} // namespace

TEST(CvarDefinition, LookupPreservesTheWholeOwnerDefinition)
{
    cvars::CvarDefinition definition = cvars::FindDefinition(kDefinitions, "test_scale_max");

    ASSERT_NE(definition.name, nullptr);
    EXPECT_STREQ(definition.default_value, "2");
    EXPECT_FLOAT_EQ(definition.min_value, 0.0f);
    EXPECT_FLOAT_EQ(definition.max_value, 4.0f);
    EXPECT_EQ(definition.flags, 16);
}

TEST(CvarDefinition, LookupUsesTheExactViewLength)
{
    std::string_view name = "test_scale_max";
    cvars::CvarDefinition definition = cvars::FindDefinition(kDefinitions, name.substr(0, 10));

    EXPECT_STREQ(definition.name, "test_scale");
    EXPECT_EQ(cvars::FindDefinition(kDefinitions, "test_scal").name, nullptr);
    EXPECT_EQ(cvars::FindDefinition(kDefinitions, "TEST_SCALE").name, nullptr);
}

TEST(CvarDefinition, MissingNameHasNoDefaultRangeOrFlags)
{
    cvars::CvarDefinition definition = cvars::FindDefinition(kDefinitions, "missing");

    EXPECT_EQ(definition.name, nullptr);
    EXPECT_EQ(definition.default_value, nullptr);
    EXPECT_FLOAT_EQ(definition.min_value, 0.0f);
    EXPECT_FLOAT_EQ(definition.max_value, 0.0f);
    EXPECT_EQ(definition.flags, 0);
}

TEST(CvarDefinition, GameplayDefaultsUseTheSameLookupContract)
{
    EXPECT_STREQ(cvars::FindDefault("viewmodel_fov"), "90.000000");
    EXPECT_EQ(cvars::FindDefault("viewmodel_fov_extra"), nullptr);
}

TEST(CvarDefinition, RadarSettingsRemainArchived)
{
    for (const cvars::CvarDefinition& definition : radar::kCvarDefinitions)
    {
        SCOPED_TRACE(definition.name);
        EXPECT_NE(radar::FindCvar(definition.name).flags & goldsrc::FCVAR_ARCHIVE, 0);
    }
}

TEST(HudColor, DistinguishesBlackAndTransparentFromTheStockSetting)
{
    EXPECT_EQ(hud::ParseColor("0 0 0 255"), ncl_math::Color(0, 0, 0, 255));
    EXPECT_EQ(hud::ParseColor(" 50 150 250\t0 "), ncl_math::Color(50, 150, 250, 0));
    EXPECT_EQ(hud::ParseColor("default"), std::nullopt);
}

TEST(HudColor, DefaultsToStandardBlendingAndFullStrengthOrange)
{
    EXPECT_STREQ(cvars::kHudColorBlend.value, "0");
    EXPECT_EQ(hud::BlendModeFromValue(0), hud::BlendMode::Additive);
    EXPECT_EQ(hud::BlendModeFromValue(1), hud::BlendMode::Alpha);
    EXPECT_EQ(hud::BlendModeFromValue(-1), hud::BlendMode::Additive);
    EXPECT_EQ(hud::ColorFromValue(cvars::kHudColor.value), ncl_math::Color(255, 160, 0, 255));
    EXPECT_EQ(hud::ColorFromValue("default"), ncl_math::Color(255, 160, 0, 255));
}

TEST(HudColor, AdditiveTintKeepsChangesInStockBrightnessAndScalesTheirStrength)
{
    ncl_math::Color tint{70, 255, 0, 255};
    ncl_math::Color idle{100, 62, 0};
    ncl_math::Color flash{200, 125, 0};

    EXPECT_EQ(hud::TintAdditiveSprite(tint, idle), ncl_math::Color(27, 100, 0));
    EXPECT_EQ(hud::TintAdditiveSprite(tint, flash), ncl_math::Color(54, 200, 0));
    EXPECT_EQ(hud::TintAdditiveSprite(tint.WithAlpha(128), flash), ncl_math::Color(27, 100, 0));
    EXPECT_EQ(hud::TintAdditiveSprite(tint.WithAlpha(0), flash), ncl_math::Color(0, 0, 0));
}

TEST(HudColor, RejectsInvalidAndIncompleteChannels)
{
    EXPECT_EQ(hud::ParseColor("0 0 0"), std::nullopt);
    EXPECT_EQ(hud::ParseColor("0 0 0 256"), std::nullopt);
    EXPECT_EQ(hud::ParseColor("0 -1 0 255"), std::nullopt);
    EXPECT_EQ(hud::ParseColor("0 0 0 250x"), std::nullopt);
    EXPECT_EQ(hud::ParseColor("0 0 0 255 1"), std::nullopt);
}
