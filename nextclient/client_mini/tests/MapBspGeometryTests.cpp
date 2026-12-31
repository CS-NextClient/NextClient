#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

#include <goldsrc/engine/model.h>
#include <goldsrc/event_api.h>
#include <goldsrc/format/bsp.h>
#include <goldsrc/pmove.h>

#include "hud/radar/map/MapBspGeometry.h"

namespace
{
    const ncl_math::Aabb3 kCrouchBounds{{-16.0f, -16.0f, -18.0f}, {16.0f, 16.0f, 18.0f}};

    struct WorldFixture
    {
        goldsrc::model_t world{};
        std::array<goldsrc::mvertex_t, 4> vertexes{
            {{{0.0f, 0.0f, 0.0f}}, {{64.0f, 0.0f, 0.0f}}, {{64.0f, 64.0f, 0.0f}}, {{0.0f, 64.0f, 0.0f}}}
        };
        std::array<goldsrc::medge_t, 5> edges{{{}, {{0, 1}}, {{1, 2}}, {{3, 2}}, {{3, 0}}}};
        std::array<int, 4> surfedges{{1, 2, -3, 4}};
        std::array<goldsrc::msurface_t, 3> surfaces{};
        std::array<goldsrc::mplane_t, 2> planes{};
        std::array<goldsrc::dclipnode_t, 2> clipnodes{
            {{0, {goldsrc::CONTENTS_SOLID, goldsrc::CONTENTS_SOLID}}, {1, {goldsrc::CONTENTS_SOLID, goldsrc::CONTENTS_EMPTY}}}
        };
        goldsrc::glpoly_t poly{};

        WorldFixture()
        {
            planes[0].normal[2] = 1.0f;
            planes[1].normal[2] = 1.0f;
            planes[1].dist = 10.0f;

            for (goldsrc::msurface_t& surface : surfaces)
            {
                surface.plane = &planes[0];
                surface.numedges = 4;
                surface.polys = &poly;
            }

            poly.numverts = 4;

            for (size_t i = 0; i < vertexes.size(); i++)
            {
                ncl_math::VectorCopy(vertexes[i].position, poly.verts[i]);
                poly.verts[i][3] = vertexes[i].position[0] / 64.0f;
                poly.verts[i][4] = vertexes[i].position[1] / 64.0f;
                poly.verts[i][5] = vertexes[i].position[0] / 128.0f;
                poly.verts[i][6] = vertexes[i].position[1] / 128.0f;
            }

            world.type = goldsrc::mod_brush;
            world.maxs[0] = world.maxs[1] = 64.0f;
            world.maxs[2] = 128.0f;
            world.firstmodelsurface = 1;
            world.nummodelsurfaces = 1;
            world.numsurfaces = (int)surfaces.size();
            world.surfaces = surfaces.data();
            world.numvertexes = (int)vertexes.size();
            world.vertexes = vertexes.data();
            world.numedges = (int)edges.size();
            world.edges = edges.data();
            world.numsurfedges = (int)surfedges.size();
            world.surfedges = surfedges.data();
            world.numplanes = (int)planes.size();
            world.planes = planes.data();
            world.numclipnodes = (int)clipnodes.size();
            world.clipnodes = clipnodes.data();
            goldsrc::hull_t& crouch = world.hulls[3];
            crouch.clipnodes = clipnodes.data();
            crouch.planes = planes.data();
            crouch.firstclipnode = 1;
            crouch.lastclipnode = 1;
            ncl_math::VectorCopy(ncl_math::Vector3{-8.0f, -8.0f, 0.0f}.data(), crouch.clip_mins);
            ncl_math::VectorCopy(ncl_math::Vector3{24.0f, 24.0f, 36.0f}.data(), crouch.clip_maxs);
            goldsrc::hull_t& standing = world.hulls[1];
            standing = crouch;
            standing.firstclipnode = 0;
            standing.clip_mins[2] = -36.0f;
            standing.clip_maxs[2] = 36.0f;
        }
    };

    struct PlatformFixture : WorldFixture
    {
        std::array<goldsrc::dmodel_t, 4> models{};

        PlatformFixture()
        {
            world.submodels = models.data();
            world.numsubmodels = (int)models.size();
            world.hulls[3].firstclipnode = goldsrc::CONTENTS_EMPTY;
            surfaces[2].polys = nullptr;

            models[1].firstface = 2;
            models[1].numfaces = 1;
            for (goldsrc::dmodel_t& model : models)
            {
                model.mins[0] = model.mins[1] = -1;
                model.maxs[0] = model.maxs[1] = 65;
            }
            models[1].mins[2] = -65;
            models[1].maxs[2] = 1;
            models[2].mins[2] = -81;
            models[2].maxs[2] = -47;
            models[3].mins[2] = -1;
            models[3].maxs[2] = 5;
        }

        RadarMapGeometry Collect(std::string entities)
        {
            world.entities = entities.data();
            RadarMapGeometry geometry;
            EXPECT_TRUE(MapBspGeometry_Collect(world, world.hulls[3], kCrouchBounds, geometry));
            world.entities = nullptr;
            return geometry;
        }
    };

    struct HullSelectionFake
    {
        WorldFixture fixture;
        goldsrc::event_api_s events{};
        std::unique_ptr<goldsrc::playermove_t> movement = std::make_unique<goldsrc::playermove_t>();
        std::vector<int> calls;
        bool return_null{};
    };

    HullSelectionFake* g_HullSelection{};

    void SetTraceHull(int hull)
    {
        g_HullSelection->movement->usehull = hull;
        g_HullSelection->calls.push_back(hull);
    }

    void* SelectBspHull(goldsrc::physent_t* entity, float* offset)
    {
        EXPECT_EQ(g_HullSelection->movement->usehull, 1);
        EXPECT_EQ(entity->model, &g_HullSelection->fixture.world);
        EXPECT_EQ(ncl_math::Vector3::Ref(entity->origin), ncl_math::Vector3{});
        EXPECT_EQ(ncl_math::Vector3::Ref(entity->angles), ncl_math::Vector3{});

        g_HullSelection->calls.push_back(-1);
        offset[2] = 123.0f;

        return g_HullSelection->return_null ? nullptr : &entity->model->hulls[3];
    }

    class MapBspHullSelection : public testing::Test
    {
    protected:
        HullSelectionFake fake_;
        void SetUp() override
        {
            g_HullSelection = &fake_;
            fake_.movement->usehull = 2;
            fake_.movement->PM_HullForBsp = SelectBspHull;
            fake_.events.EV_SetTraceHull = SetTraceHull;
        }

        void TearDown() override
        {
            g_HullSelection = nullptr;
        }

        const goldsrc::hull_t* Select(std::string& reason)
        {
            return MapBspGeometry_SelectPlayerHull(*fake_.movement, fake_.events, fake_.fixture.world, 1, &reason);
        }
    };
} // namespace

TEST(MapBspGeometry, RespectsWorldSurfaceRange)
{
    WorldFixture fixture;
    RadarMapGeometry geometry{};
    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry));
    ASSERT_EQ(geometry.surfaces.size(), 1u);
    EXPECT_EQ(geometry.surfaces[0].surface_id, 1);
    EXPECT_EQ(geometry.bounds.min, (ncl_math::Vector2{0.0f, 0.0f}));
    EXPECT_EQ(geometry.bounds.max, (ncl_math::Vector2{64.0f, 64.0f}));
}

TEST(MapBspGeometry, CrouchHullUsesItsOffset)
{
    WorldFixture fixture;
    RadarMapGeometry geometry{};
    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry));
    ASSERT_EQ(geometry.collision_hulls.size(), 1u);
    EXPECT_EQ(geometry.collision_hulls[0].offset, (ncl_math::Vector3{8.0f, 8.0f, 18.0f}));
    EXPECT_TRUE(MapGeometry_CheckClearance(geometry, {0.0f, 0.0f, 0.0f}));
    EXPECT_FALSE(MapGeometry_CheckClearance(geometry, {0.0f, 0.0f, 16.0f}));
}

TEST(MapBspGeometry, AcceptsCrouchBoundsWithDifferentHullHeight)
{
    WorldFixture fixture;
    const ncl_math::Aabb3 bounds{{-16.0f, -16.0f, -18.0f}, {16.0f, 16.0f, 32.0f}};
    RadarMapGeometry geometry{};
    std::string reason = "stale";

    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], bounds, geometry, &reason));
    EXPECT_TRUE(reason.empty());
    EXPECT_EQ(geometry.crouch_bounds.max, bounds.max);
    ASSERT_EQ(geometry.collision_hulls.size(), 1u);
    EXPECT_EQ(geometry.collision_hulls[0].offset, (ncl_math::Vector3{8.0f, 8.0f, 18.0f}));
    EXPECT_TRUE(MapGeometry_CheckClearance(geometry, {0.0f, 0.0f, 0.0f}));
    EXPECT_FALSE(MapGeometry_CheckClearance(geometry, {0.0f, 0.0f, 16.0f}));
}

TEST(MapBspGeometry, CopiesDirectedEdgesAndBothUvs)
{
    WorldFixture fixture;
    fixture.surfaces[1].flags = goldsrc::SURF_PLANEBACK | goldsrc::SURF_DRAWTILED;
    RadarMapGeometry geometry{};

    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry));
    ASSERT_EQ(geometry.surfaces.size(), 1u);

    const RadarMapSurface& surface = geometry.surfaces[0];
    ASSERT_EQ(surface.vertices.size(), 4u);
    EXPECT_EQ(surface.normal, (ncl_math::Vector3{0.0f, 0.0f, -1.0f}));
    EXPECT_TRUE(surface.tiled);
    EXPECT_EQ(surface.vertices[2].pos, (ncl_math::Vector3{64.0f, 64.0f, 0.0f}));
    EXPECT_EQ(surface.vertices[2].uv, (ncl_math::Vector2{1.0f, 1.0f}));
    EXPECT_EQ(surface.vertices[2].lightmap_uv, (ncl_math::Vector2{0.5f, 0.5f}));

    fixture.poly.verts[2][3] = 7.0f;
    fixture.planes[1].dist = -100.0f;

    EXPECT_FLOAT_EQ(surface.vertices[2].uv.x, 1.0f);
    EXPECT_TRUE(MapGeometry_CheckClearance(geometry, {0.0f, 0.0f, 0.0f}));
}

TEST(MapBspGeometry, PreservesSkyFlag)
{
    WorldFixture fixture;
    fixture.surfaces[1].flags = goldsrc::SURF_DRAWSKY;
    RadarMapGeometry geometry{};

    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry));
    ASSERT_EQ(geometry.surfaces.size(), 1u);
    EXPECT_TRUE(geometry.surfaces[0].sky);
}

TEST(MapBspGeometry, RejectsMissingSelectedHullClipnodes)
{
    WorldFixture fixture;
    RadarMapGeometry geometry{};
    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry));

    fixture.world.hulls[3].clipnodes = nullptr;
    std::string reason;
    EXPECT_FALSE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry, &reason));
    EXPECT_NE(reason.find("stage=collision_hull clipnodes=missing"), std::string::npos);
    EXPECT_TRUE(geometry.surfaces.empty());
    EXPECT_TRUE(geometry.collision_hulls.empty());
}

TEST(MapBspGeometry, PlatformRequiresADownwardTouchDoorOverATeleport)
{
    PlatformFixture fixture;
    std::string door = R"({ "model" "*1" "angles" "90 0 0" "classname" "func_door" })";
    std::string teleport = R"({ "classname" "trigger_teleport" "model" "*2" "target" "start" })";

    EXPECT_TRUE(fixture.Collect(door).platforms.empty());
    EXPECT_TRUE(fixture.Collect(door + R"({ "classname" "trigger_teleport" "model" "*2" })").platforms.empty());
    EXPECT_TRUE(
        fixture.Collect(door + R"({ "classname" "trigger_teleport" "model" "*2" "target" "start" "spawnflags" "2" })").platforms.empty()
    );
    EXPECT_TRUE(fixture.Collect(door + R"({ "classname" "trigger_teleport" "model" "*3" "target" "above" })").platforms.empty());

    RadarMapGeometry geometry = fixture.Collect(door + teleport);
    ASSERT_EQ(geometry.platforms.size(), 1u);
    EXPECT_EQ(geometry.surfaces.size(), 1u);
    EXPECT_EQ(geometry.platforms[0].surface_id, 2);
    ASSERT_EQ(geometry.platforms[0].vertices.size(), 4u);
    EXPECT_EQ(geometry.platforms[0].vertices[2].pos, (ncl_math::Vector3{64, 64, 0}));

    fixture.models[2].mins[0] = 100;
    fixture.models[2].maxs[0] = 200;
    EXPECT_TRUE(fixture.Collect(teleport + door).platforms.empty());
}

TEST(MapBspGeometry, PlatformRejectsOrdinaryDoorsAndInvalidBrushes)
{
    PlatformFixture fixture;
    std::string prefix = R"({ "classname" "trigger_teleport" "model" "*2" "target" "start" } { "classname" "func_door" )";

    for (std::string fields : {
             R"("angle" "-1")",
             R"("angle" "90")",
             R"("angle" "-2" "lip" "64")",
             R"("angle" "-2" "spawnflags" "1")",
             R"("angle" "-2" "spawnflags" "8")",
             R"("angle" "-2" "spawnflags" "32")",
             R"("angle" "-2" "spawnflags" "256")",
             R"("angle" "-2" "targetname" "remote")",
             R"("angle" "-2" "master" "lock")",
             R"("angle" "-2" "wait" "-1")",
             R"("angle" "-2" "skin" "-3")",
         })
    {
        SCOPED_TRACE(fields);
        EXPECT_TRUE(fixture.Collect(prefix + fields + R"( "model" "*1" })").platforms.empty());
    }

    EXPECT_TRUE(fixture.Collect(prefix + R"("angle" "-2" "model" "*4" })").platforms.empty());
    EXPECT_TRUE(fixture.Collect(prefix + R"("angle" "-2" "model" "*1x" })").platforms.empty());
    fixture.models[1].firstface = 3;
    EXPECT_TRUE(fixture.Collect(prefix + R"("angle" "-2" "model" "*1" })").platforms.empty());
}

TEST(MapBspGeometry, PlatformAcceptsVerticalDoorDirections)
{
    PlatformFixture fixture;
    std::string entities = R"({ "classname" "trigger_teleport" "model" "*2" "target" "start" } { "classname" "func_door" "model" "*1" )";

    for (std::string angles : {"0 -2 0", "90 90 0", "90 0 0"})
    {
        SCOPED_TRACE(angles);
        EXPECT_EQ(fixture.Collect(entities + "\"angles\" \"" + angles + "\" }").platforms.size(), 1u);
    }

    EXPECT_TRUE(fixture.Collect(entities + R"("angles" "0 -1 0" })").platforms.empty());
    EXPECT_TRUE(fixture.Collect(entities + R"("angles" "89 90 0" })").platforms.empty());
}

TEST(MapBspGeometry, NamedPlatformChecksAllTriggersForItsTarget)
{
    PlatformFixture fixture;
    std::string door = R"(
        { "classname" "func_door" "model" "*1" "angle" "-2" "targetname" "plate" }
        { "classname" "trigger_teleport" "model" "*2" "target" "start" }
    )";
    std::string remote = R"({ "classname" "trigger_multiple" "target" "plate" "model" "*2" })";
    std::string on_top = R"({ "classname" "trigger_multiple" "target" "plate" "model" "*3" })";

    EXPECT_EQ(fixture.Collect(remote + door + on_top).platforms.size(), 1u);
    EXPECT_EQ(fixture.Collect(on_top + door + remote).platforms.size(), 1u);
    EXPECT_EQ(fixture.Collect(on_top + on_top + door).platforms.size(), 1u);
    EXPECT_TRUE(fixture.Collect(door + remote).platforms.empty());
}

TEST(MapBspGeometry, TeleportUsesFirstMatchingDestinationWhenTriggerSharesTargetName)
{
    PlatformFixture fixture;
    RadarMapGeometry geometry = fixture.Collect(R"(
        { "classname" "info_teleport_destination" "targetname" "exit" "origin" "32 32 96" }
        { "classname" "trigger_teleport" "model" "*2" "target" "exit" "targetname" "exit" }
        { "classname" "func_door" "model" "*1" "angle" "-2" }
    )");

    EXPECT_EQ(geometry.platforms.size(), 1u);
    ASSERT_EQ(geometry.entry_points.size(), 1u);
    EXPECT_EQ(geometry.entry_points.front(), (ncl_math::Vector3{32, 32, 115}));
}

TEST(MapBspGeometry, InvalidSpawnDoesNotDiscardIndependentPlatformGeometry)
{
    PlatformFixture fixture;
    RadarMapGeometry geometry = fixture.Collect(R"(
        { "classname" "info_player_start" "origin" "32 32 36" }
        { "classname" "info_player_deathmatch" }
        { "classname" "trigger_teleport" "model" "*2" "target" "exit" }
        { "classname" "func_door" "model" "*1" "angle" "-2" }
    )");

    EXPECT_TRUE(geometry.entry_points.empty());
    EXPECT_EQ(geometry.platforms.size(), 1u);
}

TEST(MapBspGeometry, UseOnlyDoorNeedsAnExternalTouchTrigger)
{
    PlatformFixture fixture;
    std::string entities = R"(
        { "classname" "func_door" "model" "*1" "angle" "-2" "spawnflags" "256" "targetname" "plate" }
        { "classname" "trigger_teleport" "model" "*2" "target" "start" }
    )";
    std::string trigger = R"({ "classname" "trigger_multiple" "target" "plate" "model" "*3" })";

    EXPECT_TRUE(fixture.Collect(entities).platforms.empty());
    EXPECT_EQ(fixture.Collect(entities + trigger).platforms.size(), 1u);
    std::string no_players = R"({ "classname" "trigger_multiple" "target" "plate" "model" "*3" "spawnflags" "2" })";
    EXPECT_TRUE(fixture.Collect(entities + no_players).platforms.empty());
}

TEST(MapBspGeometry, NamedPlatformNeedsAnActivationTriggerOnTop)
{
    PlatformFixture fixture;
    std::string entities = R"(
        { "classname" "trigger_multiple" "target" "plate" "model" "*3" }
        { "classname" "func_door" "model" "*1" "angle" "-2" "targetname" "plate" }
        { "classname" "trigger_teleport" "model" "*2" "target" "start" }
    )";
    EXPECT_EQ(fixture.Collect(entities).platforms.size(), 1u);
    fixture.models[3].mins[2] = -17;
    EXPECT_TRUE(fixture.Collect(entities).platforms.empty());
}

TEST(MapBspGeometry, UnreadyPolygonsClearTheOutput)
{
    WorldFixture fixture;
    RadarMapGeometry geometry{};
    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry));

    fixture.surfaces[1].polys = nullptr;
    std::string reason;
    EXPECT_FALSE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry, &reason));
    EXPECT_NE(reason.find("stage=surface_uvs surface=1 flags=0"), std::string::npos);
    EXPECT_NE(reason.find("polys=missing poly_vertices=0"), std::string::npos);
    EXPECT_TRUE(geometry.surfaces.empty());
    EXPECT_TRUE(geometry.collision_hulls.empty());

    fixture.surfaces[1].flags = goldsrc::SURF_DRAWSKY;

    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry, &reason));
    EXPECT_TRUE(reason.empty());
    EXPECT_TRUE(geometry.surfaces[0].sky);
}

TEST(MapBspGeometry, InterpolatesUvsAtACollinearSurfedge)
{
    WorldFixture fixture;
    std::array<goldsrc::mvertex_t, 5> vertexes{{
        {{0.0f, 0.0f, 0.0f}},
        {{32.0f, 0.0f, 0.0f}},
        {{64.0f, 0.0f, 0.0f}},
        {{64.0f, 64.0f, 0.0f}},
        {{0.0f, 64.0f, 0.0f}},
    }};
    std::array<goldsrc::medge_t, 6> edges{{{}, {{0, 1}}, {{1, 2}}, {{2, 3}}, {{3, 4}}, {{4, 0}}}};
    std::array<int, 5> surfedges{{1, 2, 3, 4, 5}};
    fixture.world.vertexes = vertexes.data();
    fixture.world.numvertexes = (int)vertexes.size();
    fixture.world.edges = edges.data();
    fixture.world.numedges = (int)edges.size();
    fixture.world.surfedges = surfedges.data();
    fixture.world.numsurfedges = (int)surfedges.size();
    fixture.surfaces[1].numedges = 5;
    RadarMapGeometry geometry{};

    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry));
    ASSERT_EQ(geometry.surfaces[0].vertices.size(), 5u);

    const RadarMapVertex& midpoint = geometry.surfaces[0].vertices[1];
    EXPECT_EQ(midpoint.pos, (ncl_math::Vector3{32.0f, 0.0f, 0.0f}));
    EXPECT_EQ(midpoint.uv, (ncl_math::Vector2{0.5f, 0.0f}));
    EXPECT_EQ(midpoint.lightmap_uv, (ncl_math::Vector2{0.25f, 0.0f}));

    vertexes[1].position[1] = 0.002f;

    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry));
    EXPECT_FLOAT_EQ(geometry.surfaces[0].vertices[1].uv.y, 0.00003125f);
    EXPECT_FLOAT_EQ(geometry.surfaces[0].vertices[1].lightmap_uv.y, 0.000015625f);
}

TEST(MapBspGeometry, IdentifiesMissingWorldArrayAndClearsReasonOnSuccess)
{
    WorldFixture fixture;
    fixture.world.vertexes = nullptr;
    RadarMapGeometry geometry;
    std::string reason;

    EXPECT_FALSE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry, &reason));
    EXPECT_NE(reason.find("stage=world_data"), std::string::npos);
    EXPECT_NE(reason.find("vertices=missing"), std::string::npos);
    EXPECT_TRUE(geometry.surfaces.empty());

    fixture.world.vertexes = fixture.vertexes.data();

    ASSERT_TRUE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry, &reason));
    EXPECT_TRUE(reason.empty());
}

TEST(MapBspGeometry, IdentifiesInvalidCollisionPlane)
{
    WorldFixture fixture;
    fixture.clipnodes[1].planenum = fixture.world.numplanes;
    RadarMapGeometry geometry;
    std::string reason;

    EXPECT_FALSE(MapBspGeometry_Collect(fixture.world, fixture.world.hulls[3], kCrouchBounds, geometry, &reason));
    EXPECT_NE(reason.find("stage=collision_plane node=1 plane=2 world_planes=2"), std::string::npos);
    EXPECT_TRUE(geometry.surfaces.empty());
    EXPECT_TRUE(geometry.collision_hulls.empty());
}

TEST_F(MapBspHullSelection, SelectsEngineHullAndRestoresTraceHull)
{
    std::string reason = "stale";
    const goldsrc::hull_t* hull = Select(reason);
    ASSERT_EQ(hull, &fake_.fixture.world.hulls[3]);
    EXPECT_TRUE(reason.empty());
    EXPECT_EQ(fake_.calls, (std::vector<int>{1, -1, 2}));
    EXPECT_EQ(fake_.movement->usehull, 2);

    const ncl_math::Aabb3 bounds{{-16.0f, -16.0f, -18.0f}, {16.0f, 16.0f, 32.0f}};
    RadarMapGeometry geometry{};
    ASSERT_TRUE(MapBspGeometry_Collect(fake_.fixture.world, *hull, bounds, geometry, &reason));
    EXPECT_EQ(geometry.collision_hulls[0].offset, (ncl_math::Vector3{8.0f, 8.0f, 18.0f}));
    EXPECT_TRUE(MapGeometry_CheckClearance(geometry, {0.0f, 0.0f, 0.0f}));
    EXPECT_FALSE(MapGeometry_CheckClearance(geometry, {0.0f, 0.0f, 16.0f}));
}

TEST_F(MapBspHullSelection, RestoresTraceHullWhenCallbackHasNoHull)
{
    fake_.return_null = true;
    std::string reason;
    EXPECT_EQ(Select(reason), nullptr);
    EXPECT_EQ(fake_.calls, (std::vector<int>{1, -1, 2}));
    EXPECT_EQ(fake_.movement->usehull, 2);
    EXPECT_EQ(reason, "stage=crouch_hull callback=PM_HullForBsp selected_hull=missing");

    fake_.return_null = false;

    ASSERT_NE(Select(reason), nullptr);
    EXPECT_TRUE(reason.empty());
}

TEST_F(MapBspHullSelection, MissingCallbacksLeaveTraceHullUnchanged)
{
    std::string reason;
    fake_.movement->PM_HullForBsp = nullptr;

    EXPECT_EQ(Select(reason), nullptr);
    EXPECT_EQ(reason, "stage=crouch_hull missing=PM_HullForBsp");

    fake_.movement->PM_HullForBsp = SelectBspHull;
    fake_.events.EV_SetTraceHull = nullptr;

    EXPECT_EQ(Select(reason), nullptr);
    EXPECT_EQ(reason, "stage=crouch_hull missing=EV_SetTraceHull");
    EXPECT_TRUE(fake_.calls.empty());
    EXPECT_EQ(fake_.movement->usehull, 2);
}
