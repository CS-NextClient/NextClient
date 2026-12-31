#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "hud/radar/map/MapObjectives.h"
#include "hud/radar/map/MapOverrides.h"
#include "hud/radar/markers/RadarLayerMarker.h"
#include "hud/radar/map/layers/RadarLayerContext.h"
#include "RadarMapLayerFixtures.h"

TEST(MapOverrides, AcceptsLayersAndSiteLabelsInEitherOrder)
{
    std::vector<std::string> tokens{"radar", "{", "layers", "{"};
    tokens.insert(tokens.end(), {"layer", "{", "name", "Upper", "min_z", "128", "max_z", "256", "}"});
    tokens.insert(tokens.end(), {"hide", "{", "mins", "0 0 300", "maxs", "64 64 310", "}", "}", "}"});

    for (bool labels_first : {false, true})
    {
        std::vector<std::string> input = tokens;
        input.insert(labels_first ? input.begin() + 2 : input.end() - 1, {"bomb_sites", "BA"});

        RadarMapOverrides parsed;
        std::string error;
        ASSERT_TRUE(MapOverrides_Parse(input, parsed, error)) << error;
        ASSERT_TRUE(parsed.layers);
        ASSERT_EQ(parsed.layers->layers.size(), 1u);
        EXPECT_EQ(parsed.layers->layers.front().name, "Upper");
        EXPECT_EQ(parsed.layers->hides.size(), 1u);
        EXPECT_EQ(parsed.bomb_sites, "BA");
    }
}

TEST(MapOverrides, OptionalSectionsDoNotCarryOverBetweenMaps)
{
    RadarMapOverrides parsed;
    std::string error;
    std::vector<std::string> legacy{"radar_layers", "{", "hide", "{", "mins", "0 0 0", "maxs", "1 1 1", "}", "}"};
    ASSERT_TRUE(MapOverrides_Parse(legacy, parsed, error)) << error;
    ASSERT_TRUE(parsed.layers);
    EXPECT_EQ(parsed.layers->hides.size(), 1u);

    std::vector<std::string> labels{"radar", "{", "bomb_sites", "BA", "}"};
    ASSERT_TRUE(MapOverrides_Parse(labels, parsed, error)) << error;
    EXPECT_FALSE(parsed.layers);
    EXPECT_EQ(parsed.bomb_sites, "BA");

    std::vector<std::string> layers{"radar", "{", "layers", "{", "hide", "{", "mins", "0 0 0", "maxs", "1 1 1", "}", "}", "}"};
    ASSERT_TRUE(MapOverrides_Parse(layers, parsed, error)) << error;
    ASSERT_TRUE(parsed.layers);
    EXPECT_EQ(parsed.layers->hides.size(), 1u);
    EXPECT_TRUE(parsed.bomb_sites.empty());
}

TEST(MapOverrides, MalformedFileCannotApplyPartialOverrides)
{
    std::vector<std::vector<std::string>> invalid{
        {},
        {"radar", "{", "bomb_sites", "}"},
        {"radar", "{", "bomb_sites", "", "}"},
        {"radar", "{", "bomb_sites", "", "BA", "}"},
        {"radar", "{", "bomb_sites", "ABCDA", "}"},
        {"radar", "{", "bomb_sites", "b1", "}"},
        {"radar", "{", "bomb_sites", "AB", "bomb_sites", "BA", "}"},
        {"radar", "{", "layers", "{", "}", "layers", "{", "}", "}"},
        {"radar", "{", "bomb_sites", "AB", "layers", "{", "layer", "{", "}", "}", "}"},
        {"radar", "{", "layers", "{", "hide", "{", "mins", "0 0 0", "maxs", "1 1 1", "}", "}"},
        {"radar", "{", "layers", "{", "hide", "{", "mins", "0 0 0", "maxs", "1 1 1", "}", "}", "trailing", "}"},
        {"radar", "{", "unknown", "AB", "}"},
        {"radar", "{", "}", "}"}
    };

    RadarMapOverrides parsed;
    parsed.bomb_sites = "BA";

    for (const std::vector<std::string>& tokens : invalid)
    {
        std::string error;
        EXPECT_FALSE(MapOverrides_Parse(tokens, parsed, error));
        EXPECT_FALSE(error.empty());
        EXPECT_FALSE(parsed.layers);
        EXPECT_EQ(parsed.bomb_sites, "BA");
    }
}

TEST(MapOverrides, ManualLettersFollowWorldXThenEntityOrder)
{
    BombSite sites[3]{};
    sites[0].pos.x = 100;
    sites[1].pos.z = 200;
    sites[0].label[0] = 'B';
    sites[1].label[0] = 'A';
    sites[2].label[0] = 'C';
    MapOverrides_AssignSiteLetters(sites, "BCA");
    EXPECT_EQ(sites[0].pos.z, 200);
    EXPECT_STREQ(sites[0].label, "B");
    EXPECT_STREQ(sites[1].label, "C");
    EXPECT_EQ(sites[2].pos.x, 100);
    EXPECT_STREQ(sites[2].label, "A");
}

TEST(MapOverrides, CountMismatchFallsBackToNamesThenWorldX)
{
    BombSite sites[2]{};
    sites[0].pos.x = 100;
    sites[0].label[0] = 'A';
    sites[1].label[0] = 'B';
    MapOverrides_AssignSiteLetters(sites, "B");
    EXPECT_EQ(sites[0].pos.x, 100);
    EXPECT_STREQ(sites[0].label, "A");
    EXPECT_STREQ(sites[1].label, "B");

    sites[1].label[0] = 0;
    MapOverrides_AssignSiteLetters(sites, "BCA");
    EXPECT_EQ(sites[1].pos.x, 100);
    EXPECT_STREQ(sites[0].label, "A");
    EXPECT_STREQ(sites[1].label, "B");
}

TEST(RadarMapObjectives, ObjectiveSpansTwoFloors)
{
    RadarMapLayerFixture fixture;
    fixture.AddFloor(0, {{0, 0}, {256, 256}});
    fixture.AddFloor(256, {{0, 0}, {256, 256}});

    RadarMapLayers map;
    ASSERT_EQ(map.Build(std::move(fixture.geometry)), RadarMapStatus::Ready);

    std::string error;
    ASSERT_TRUE(map.ApplyOverrides({{{"lower", -128.0f, 128.0f}, {"upper", 128.0f, 512.0f}}, {}}, error)) << error;

    ncl_math::Aabb3 volume{{32, 32, -1}, {96, 96, 257}};
    EXPECT_EQ(map.Intersect(volume), (std::vector<int>{0, 1}));

    RadarLayerView view = RadarLayerContext_ComputeView(map, 0, {}, true);
    EXPECT_FLOAT_EQ(RadarLayerMarker_ComputeVolumeStyle(view, {&volume, 1}).opacity, 1.0f);

    view = RadarLayerContext_ComputeView(map, 1, view.origin, view.enabled);

    EXPECT_EQ(RadarLayerMarker_ComputeVolumeStyle(view, {&volume, 1}).vertical, 0);
}

TEST(RadarMapObjectives, DisjointSupportDoesNotAssignVolume)
{
    RadarMapLayerFixture fixture;
    fixture.AddFloor(0, {{0, 0}, {256, 256}});
    fixture.AddFloor(256, {{512, 0}, {768, 256}});

    RadarMapLayers map;
    ASSERT_EQ(map.Build(std::move(fixture.geometry)), RadarMapStatus::Ready);
    EXPECT_EQ(map.Intersect({{32, 32, -1}, {96, 96, 257}}), (std::vector<int>{0}));
}

TEST(RadarMapObjectives, NearestAssignedLayerUsesDeterministicTie)
{
    RadarMapLayerFixture fixture;
    fixture.AddFloor(0, {{0, 0}, {256, 256}});
    fixture.AddFloor(256, {{0, 0}, {256, 256}});
    fixture.AddFloor(512, {{0, 0}, {256, 256}});

    RadarMapLayers map;
    ASSERT_EQ(map.Build(std::move(fixture.geometry)), RadarMapStatus::Ready);

    std::string error;
    ASSERT_TRUE(map.ApplyOverrides({{{"lower", -128.0f, 128.0f}, {"upper", 128.0f, 384.0f}, {"top", 384.0f, 640.0f}}, {}}, error)) << error;

    for (bool lower_first : {true, false})
    {
        SCOPED_TRACE(lower_first);
        ncl_math::Aabb3 lower{{32, 32, -1}, {96, 96, 1}};
        ncl_math::Aabb3 upper{{32, 32, 511}, {96, 96, 513}};
        ncl_math::Aabb3 volumes[] = {lower_first ? lower : upper, lower_first ? upper : lower};
        RadarLayerStyle style = RadarLayerMarker_ComputeVolumeStyle(RadarLayerContext_ComputeView(map, 1, {}, true), volumes);
        EXPECT_FLOAT_EQ(style.opacity, 0.4f);
        EXPECT_EQ(style.vertical, -1);
    }
}
