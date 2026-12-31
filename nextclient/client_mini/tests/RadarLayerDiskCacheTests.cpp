#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>

#include <gtest/gtest.h>

#include "RadarBspFixture.h"
#include "RadarLayerScheduledRuntime.h"
#include "RadarMapLayerFixtures.h"
#include "hud/radar/integration/LayerAnalysis.h"
#include "hud/radar/integration/Performance.h"
#include "hud/radar/map/MapOverrides.h"
#include "hud/radar/map/layers/RadarLayerAnalysisJob.h"

namespace
{
    namespace fs = std::filesystem;

    class RadarLayerDiskCacheTest : public testing::Test
    {
    protected:
        fs::path directory;
        RadarLayerScheduledRuntime runtime;
        RadarMapLayerFixture fixture;

        void SetUp() override
        {
            directory =
                fs::temp_directory_path() / ("ncl-radar-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

            while (!fs::create_directory(directory))
            {
                directory += "x";
            }

            fixture.AddFloor(0.0f, {{0.0f, 0.0f}, {256.0f, 256.0f}});
        }

        void TearDown() override
        {
            fs::remove_all(directory);
        }

        std::unique_ptr<RadarLayerAnalysisResult> Run(
            RadarMapGeometry geometry,
            std::optional<RadarLayerOverrides> overrides = std::nullopt
        )
        {
            RadarLayerAnalysisJob job(runtime);
            job.Start(1, std::move(geometry), std::move(overrides), directory);
            runtime.RunNext();

            return job.Poll();
        }

        void ExpectHit(bool hit, const RadarMapGeometry& geometry, const std::optional<RadarLayerOverrides>& overrides = std::nullopt)
        {
            std::unique_ptr<RadarLayerAnalysisResult> result = Run(geometry, overrides);
            ASSERT_TRUE(result) << "Missing worker result";
            ASSERT_EQ(result->status, RadarMapStatus::Ready) << result->failure_reason;
            EXPECT_EQ(result->disk_cache_hit, hit);
        }
    };

    void CompareMaps(const RadarMapLayers& expected, const RadarMapLayers& actual)
    {
        ASSERT_EQ(actual.get_layers().size(), expected.get_layers().size());
        EXPECT_EQ(actual.get_bounds().min, expected.get_bounds().min);
        EXPECT_EQ(actual.get_bounds().max, expected.get_bounds().max);
        EXPECT_EQ(actual.get_analysis().reachability.excluded_surfaces, expected.get_analysis().reachability.excluded_surfaces);
        EXPECT_EQ(actual.get_analysis().manual_conflicts, expected.get_analysis().manual_conflicts);
        ASSERT_EQ(actual.get_analysis().transitions.size(), expected.get_analysis().transitions.size());

        for (size_t i = 0; i < expected.get_analysis().transitions.size(); i++)
        {
            EXPECT_EQ(actual.get_analysis().transitions[i].surface_ids, expected.get_analysis().transitions[i].surface_ids);
        }

        for (const RadarLayerInfo& layer : expected.get_layers())
        {
            EXPECT_EQ(actual.get_layers()[layer.id].name, layer.name);
            EXPECT_EQ(actual.get_layers()[layer.id].height, layer.height);
            std::span<const RadarMapSurface> first = expected.get_surfaces(layer.id);
            std::span<const RadarMapSurface> second = actual.get_surfaces(layer.id);
            ASSERT_EQ(first.size(), second.size());

            for (size_t i = 0; i < first.size(); i++)
            {
                const RadarMapSurface& a = first[i];
                const RadarMapSurface& b = second[i];
                ASSERT_EQ(a.surface_id, b.surface_id);
                ASSERT_EQ(a.normal, b.normal);
                ASSERT_EQ(a.platform, b.platform);
                ASSERT_EQ(a.vertices.size(), b.vertices.size());

                for (size_t j = 0; j < a.vertices.size(); j++)
                {
                    ASSERT_EQ(a.vertices[j].pos, b.vertices[j].pos);
                    ASSERT_EQ(a.vertices[j].uv, b.vertices[j].uv);
                    ASSERT_EQ(a.vertices[j].lightmap_uv, b.vertices[j].lightmap_uv);
                }
            }
        }
    }
} // namespace

TEST_F(RadarLayerDiskCacheTest, KeepsEntriesInTheActiveGameDirectory)
{
    radar::integration::Performance performance(nullptr);
    auto analyze = [&](const char* game_directory) {
        radar::integration::LayerAnalysis analysis(runtime, performance);
        analysis.Start(fixture.geometry, std::nullopt, game_directory);
        runtime.RunNext();

        return analysis.Poll();
    };

    std::string first = (directory / "game folder" / "cstrike").string();
    std::string second = (directory / "game folder" / "czero").string();
    auto cold = analyze(first.c_str());
    ASSERT_TRUE(cold);
    ASSERT_EQ(cold->status, RadarMapStatus::Ready);
    EXPECT_FALSE(cold->disk_cache_hit);
    fs::path cache = directory / "game folder" / "cstrike" / "cache" / "radar";
    ASSERT_TRUE(fs::is_directory(cache));
    ASSERT_FALSE(fs::is_empty(cache));
    EXPECT_EQ(fs::directory_iterator(cache)->path().extension(), ".radar");

    auto other = analyze(second.c_str());
    ASSERT_TRUE(other);
    EXPECT_FALSE(other->disk_cache_hit);
    EXPECT_FALSE(fs::is_empty(directory / "game folder" / "czero" / "cache" / "radar"));
    auto warm = analyze(first.c_str());
    ASSERT_TRUE(warm);
    EXPECT_TRUE(warm->disk_cache_hit);
    CompareMaps(cold->map, warm->map);
}

TEST_F(RadarLayerDiskCacheTest, RestoresCorrectedSelectionAndAllowsChangingOverrides)
{
    fixture.AddFloor(160.0f, {{0.0f, 0.0f}, {256.0f, 256.0f}});
    RadarLayerOverrides overrides;
    overrides.layers = {{"Lower", -10.0f, 10.0f}, {"Upper", 150.0f, 170.0f}};
    auto cold = Run(fixture.geometry, overrides);
    auto warm = Run(fixture.geometry, overrides);
    ASSERT_TRUE(cold && warm);
    ASSERT_FALSE(cold->disk_cache_hit);
    ASSERT_TRUE(warm->disk_cache_hit);
    CompareMaps(cold->map, warm->map);

    for (RadarLayerQuery query : {RadarLayerQuery::Below, RadarLayerQuery::Nearest})
    {
        for (float height : {2.0f, 161.0f})
        {
            ncl_math::Vector3 point{80.0f, 120.0f, height};
            EXPECT_EQ(cold->map.Locate(point, query).layer, warm->map.Locate(point, query).layer);
        }
    }

    ncl_math::Aabb3 volume{{15.0f, 15.0f, -5.0f}, {80.0f, 80.0f, 200.0f}};
    EXPECT_EQ(cold->map.Intersect(volume), warm->map.Intersect(volume));

    std::string error;
    ASSERT_TRUE(warm->map.ApplyOverrides({}, error)) << error;
    RadarMapLayers original;
    ASSERT_EQ(original.Build(fixture.geometry), RadarMapStatus::Ready);
    CompareMaps(original, warm->map);
}

TEST_F(RadarLayerDiskCacheTest, InvalidatesAllGeometryAndCorrectionInputs)
{
    RadarMapGeometry& geometry = fixture.geometry;
    ExpectHit(false, geometry);
    ExpectHit(true, geometry);
    geometry.surfaces[0].vertices[1].lightmap_uv.x += 0.25f;
    ExpectHit(false, geometry);
    geometry.entry_points.push_back({100.0f, 100.0f, 32.0f});
    ExpectHit(false, geometry);
    geometry.crouch_bounds.max.z += 1.0f;
    ExpectHit(false, geometry);
    fixture.AddSupportHull(0);
    ExpectHit(false, geometry);
    geometry.collision_hulls[0].planes[0].dist -= 0.125f;
    ExpectHit(false, geometry);
    geometry.platforms.push_back(geometry.surfaces[0]);
    geometry.platforms.back().platform = true;
    geometry.platforms.back().surface_id = 1;
    ExpectHit(false, geometry);

    RadarLayerOverrides overrides;
    overrides.hides.push_back({{0.0f, 0.0f, -1.0f}, {32.0f, 16.0f, 1.0f}});
    ExpectHit(false, geometry, overrides);
    ExpectHit(true, geometry, overrides);
    overrides.hides[0].max.x += 16.0f;
    ExpectHit(false, geometry, overrides);
}

TEST_F(RadarLayerDiskCacheTest, RegeneratesCorruptOrTruncatedFiles)
{
    ExpectHit(false, fixture.geometry);
    ASSERT_FALSE(fs::is_empty(directory));
    fs::path path = fs::directory_iterator(directory)->path();
    fs::resize_file(path, 3);
    ExpectHit(false, fixture.geometry);
    ExpectHit(true, fixture.geometry);

    std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
    file.seekp(4);
    file.put('\0');
    file.close();
    ExpectHit(false, fixture.geometry);
    ExpectHit(true, fixture.geometry);
}

TEST_F(RadarLayerDiskCacheTest, RejectsValidPayloadFromAnotherMap)
{
    ExpectHit(false, fixture.geometry);
    ASSERT_FALSE(fs::is_empty(directory));
    fs::path first = fs::directory_iterator(directory)->path();
    fixture.AddFloor(64.0f, {{300.0f, 0.0f}, {400.0f, 100.0f}});
    ExpectHit(false, fixture.geometry);

    for (const fs::directory_entry& entry : fs::directory_iterator(directory))
    {
        if (entry.path() != first)
        {
            fs::copy_file(first, entry.path(), fs::copy_options::overwrite_existing);
        }
    }

    ExpectHit(false, fixture.geometry);
    ExpectHit(true, fixture.geometry);
}

TEST_F(RadarLayerDiskCacheTest, CanceledFailedAndRejectedOverridesDoNotPopulateCache)
{
    RadarLayerAnalysisJob job(runtime);
    job.Start(1, fixture.geometry, std::nullopt, directory);
    job.Reset();
    runtime.RunNext();
    EXPECT_FALSE(job.Poll());

    auto failed = Run({});
    ASSERT_TRUE(failed);
    EXPECT_EQ(failed->status, RadarMapStatus::Failed);

    RadarLayerOverrides overrides;
    overrides.layers.push_back({"invalid", 5.0f, -5.0f});
    auto invalid = Run(fixture.geometry, overrides);
    ASSERT_TRUE(invalid);
    EXPECT_FALSE(invalid->warning.empty());
    EXPECT_TRUE(fs::is_empty(directory));
}

TEST_F(RadarLayerDiskCacheTest, TrimsOlderEntriesWhenTheOldestIsOpen)
{
    fs::path oldest = directory / (std::string(64, 'a') + ".radar");
    fs::path older = directory / (std::string(64, 'b') + ".radar");
    fs::path unrelated = directory / "other.radar";
    std::ofstream(oldest).put('x');
    std::ofstream(older).put('x');
    std::ofstream(unrelated).put('x');

    fs::resize_file(older, 256u * 1024 * 1024);
    fs::file_time_type now = fs::file_time_type::clock::now();
    fs::last_write_time(unrelated, now - std::chrono::hours(3));
    fs::last_write_time(oldest, now - std::chrono::hours(2));
    fs::last_write_time(older, now - std::chrono::hours(1));

    // An open stream prevents deletion on Windows.
    std::ifstream reader(oldest);
    ASSERT_TRUE(reader);
    ExpectHit(false, fixture.geometry);
    EXPECT_FALSE(fs::exists(older));
    EXPECT_TRUE(fs::exists(unrelated));
    ExpectHit(true, fixture.geometry);
}

TEST_F(RadarLayerDiskCacheTest, UnavailableDirectoryDoesNotPreventAnalysis)
{
    RadarLayerAnalysisJob job(runtime);
    std::ofstream(directory / "file").put('x');
    job.Start(1, fixture.geometry, std::nullopt, directory / "file" / "radar");
    runtime.RunNext();
    auto result = job.Poll();
    ASSERT_TRUE(result);
    EXPECT_EQ(result->status, RadarMapStatus::Ready);
    EXPECT_FALSE(result->disk_cache_hit);
}

TEST_F(RadarLayerDiskCacheTest, LocalMapRoundTrip)
{
    const char* path = std::getenv("NEXTCLIENT_RADAR_BSP");

    if (!path || !path[0])
    {
        GTEST_SKIP() << "Set NEXTCLIENT_RADAR_BSP to a local GoldSrc BSP (version 30).";
    }

    RadarMapGeometry geometry;
    std::string error;
    ASSERT_TRUE(RadarBspFixture_Load(path, geometry, error)) << error;
    RadarMapOverrides overrides;

    if (const char* correction = std::getenv("NEXTCLIENT_RADAR_CORRECTIONS"); correction && correction[0])
    {
        std::ifstream input(correction);
        std::vector<std::string> tokens;
        std::string token;

        while (input >> std::quoted(token))
        {
            tokens.push_back(token);
        }

        ASSERT_TRUE(input.eof());
        ASSERT_TRUE(MapOverrides_Parse(tokens, overrides, error)) << error;
    }

    auto cold = Run(geometry, overrides.layers);
    auto warm = Run(geometry, overrides.layers);
    ASSERT_TRUE(cold && warm);
    ASSERT_EQ(cold->status, RadarMapStatus::Ready) << cold->warning;
    ASSERT_FALSE(cold->disk_cache_hit);
    ASSERT_TRUE(warm->disk_cache_hit) << warm->warning;
    CompareMaps(cold->map, warm->map);

    for (const RadarMapSurface& surface : geometry.surfaces)
    {
        if (surface.vertices.empty())
        {
            continue;
        }

        ncl_math::Vector3 point = surface.vertices.front().pos;
        RadarLayerMatch expected = cold->map.Locate(point, RadarLayerQuery::Below);
        RadarLayerMatch actual = warm->map.Locate(point, RadarLayerQuery::Below);
        ASSERT_EQ(actual.layer, expected.layer);
        ASSERT_EQ(actual.surface_id, expected.surface_id);
    }

    std::cout << "disk_cache cold_ms=" << cold->duration_ns / 1e6 << " warm_ms=" << warm->duration_ns / 1e6
              << " bytes=" << fs::file_size(fs::directory_iterator(directory)->path()) << std::endl;
}
