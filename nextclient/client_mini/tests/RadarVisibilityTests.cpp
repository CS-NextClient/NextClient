#include <array>
#include <memory>

#include <goldsrc/format/bsp.h>
#include <gtest/gtest.h>

#include "main.h"
#include "hud/radar/policy/RadarPolicy.h"
#include "hud/radar/policy/SmokeRegistry.h"
#include "hud/radar/policy/Visibility.h"
#include "view.h"

goldsrc::playermove_t* pmove{};
nitroapi::gamehud_t* gHUD{};
vec3_t g_MainViewOrigin{};
vec3_t g_MainViewAngles{};

namespace
{
    nitroapi::EngineData g_Engine{};
    nitroapi::ClientData g_Client{};
    constexpr int kSnapshot = 42;

    class RadarVisibilityTest : public testing::Test
    {
    protected:
        std::unique_ptr<goldsrc::playermove_t> movement_ = std::make_unique<goldsrc::playermove_t>();
        std::unique_ptr<goldsrc::client_state_t> state_ = std::make_unique<goldsrc::client_state_t>();
        std::array<goldsrc::cl_entity_t, 10> entities_{};
        std::array<goldsrc::cstrike::extra_player_info_t, 3> players_{};
        goldsrc::model_t brush_{};
        std::array<goldsrc::mplane_t, 4> planes_{};
        std::array<goldsrc::dclipnode_t, 5> nodes_{{
            {},
            {0, {2, 3}},
            {1, {goldsrc::CONTENTS_EMPTY, goldsrc::CONTENTS_SOLID}},
            {2, {4, goldsrc::CONTENTS_EMPTY}},
            {3, {goldsrc::CONTENTS_EMPTY, goldsrc::CONTENTS_SOLID}},
        }};
        goldsrc::event_api_s events_{};
        goldsrc::pmtrace_t visible_{};
        radar::integration::Performance performance_{nullptr};
        SmokeRegistry smoke_;
        RadarVisibility visibility_{smoke_, performance_};
        float time_{};
        float fraction_ = 0.5f;
        int traces_{};
        bool head_clear_{};
        bool start_solid_{};
        bool repeat_hit_{};

    private:
        static inline RadarVisibilityTest* active_{};

    protected:
        void SetUp() override
        {
            // Node 3 encloses [50, 51]. Node 1 adds [80, 81] to the same submodel.
            planes_[0].dist = 80.0f;
            planes_[1].dist = 81.0f;
            planes_[2].dist = 50.0f;
            planes_[3].dist = 51.0f;
            for (goldsrc::mplane_t& plane : planes_)
            {
                plane.normal[0] = 1.0f;
            }
            brush_.numplanes = (int)planes_.size();
            brush_.numnodes = (int)nodes_.size();
            brush_.hulls[0] = {nodes_.data(), planes_.data(), 3, brush_.numnodes - 1};

            active_ = this;
            pmove = movement_.get();
            pmove->numphysent = 1;
            pmove->physents[0].model = &brush_;
            pmove->physents[0].solid = goldsrc::SOLID_BSP;
            pmove->numvisent = 1;
            pmove->visents[0] = pmove->physents[0];
            pmove->PM_PlayerTraceEx = Trace;
            pmove->PM_TraceLineEx = TraceVisible;
            state_->parsecount = kSnapshot;
            g_Engine.client_state = state_.get();
            g_Client.g_PlayerExtraInfo = players_.data();
            players_[2].teamnumber = (int)RadarTeam::Terrorist;
            entities_[2].player = true;
            entities_[2].curstate.messagenum = kSnapshot;
            entities_[2].curstate.origin[0] = 100.0f;

            gEngfuncs.GetMaxClients = [] { return 2; };
            gEngfuncs.GetLocalPlayer = [] { return &active_->entities_[1]; };
            gEngfuncs.GetEntityByIndex = [](int index) {
                return index >= 0 && index < (int)active_->entities_.size() ? &active_->entities_[index] : nullptr;
            };
            gEngfuncs.pfnGetScreenFade = [](goldsrc::screenfade_t*) {};
            gEngfuncs.pEventAPI = &events_;
            events_.EV_SetUpPlayerPrediction = [](int, int) {};
            events_.EV_SetTraceHull = [](int hull) { EXPECT_EQ(2, hull); };
            events_.EV_PushPMStates = [] {};
            events_.EV_PopPMStates = [] {};
            events_.EV_PlayerTrace = [](float*, float*, int, int, goldsrc::pmtrace_t* trace) { trace->fraction = 1.0f; };
        }

        void TearDown() override
        {
            gEngfuncs = goldsrc::cl_enginefunc_t{};
            g_Engine.client_state = nullptr;
            g_Client.g_PlayerExtraInfo = nullptr;
            pmove = nullptr;
            active_ = nullptr;
        }

        goldsrc::entity_state_t& AddPane(int amount, int mode = goldsrc::kRenderTransTexture)
        {
            int index = pmove->numphysent + 2;
            goldsrc::physent_t& obstacle = pmove->physents[pmove->numphysent++];
            obstacle.info = index;
            obstacle.model = &brush_;
            obstacle.solid = goldsrc::SOLID_BSP;
            obstacle.rendermode = mode;

            goldsrc::cl_entity_t& entity = entities_[index];
            entity.model = &brush_;
            entity.index = index;
            entity.curstate.number = index;
            entity.curstate.solid = obstacle.solid;
            entity.curstate.rendermode = mode;
            entity.curstate.renderamt = amount;
            entity.curstate.messagenum = kSnapshot;
            return entity.curstate;
        }

        goldsrc::entity_state_t& AddDoublePane(int amount)
        {
            brush_.hulls[0].firstclipnode = 1;
            return AddPane(amount);
        }

        goldsrc::physent_t& MakeLastPaneNonSolid()
        {
            goldsrc::physent_t& decoration = pmove->visents[pmove->numvisent++];
            decoration = pmove->physents[--pmove->numphysent];
            decoration.solid = goldsrc::SOLID_NOT;
            entities_[decoration.info].curstate.solid = decoration.solid;
            return decoration;
        }

        bool CheckEnemy()
        {
            time_ += 0.1f;
            visibility_.Update(1, RadarTeam::CounterTerrorist, false, time_, RadarPolicy{});

            ncl_math::Vector3 position;
            float yaw = 0.0f;
            return visibility_.IsEnemyVisible(2, position, yaw);
        }

    private:
        static goldsrc::pmtrace_t Trace(float* start, float* end, int flags, int (*ignore)(goldsrc::physent_t*))
        {
            EXPECT_EQ(0.0f, start[0]);
            EXPECT_EQ(100.0f, end[0]);
            EXPECT_NE(0, flags & goldsrc::PM_STUDIO_BOX);
            return FindHit(pmove->physents, pmove->numphysent, flags, ignore, end[2]);
        }

        static goldsrc::pmtrace_t* TraceVisible(float*, float* end, int flags, int hull, int (*ignore)(goldsrc::physent_t*))
        {
            EXPECT_EQ(goldsrc::PM_TRACELINE_ANYVISIBLE, flags);
            EXPECT_EQ(2, hull);
            active_->visible_ = FindHit(pmove->visents, pmove->numvisent, goldsrc::PM_NORMAL, ignore, end[2]);
            return &active_->visible_;
        }

        static goldsrc::pmtrace_t FindHit(goldsrc::physent_t* list, int count, int flags, int (*ignore)(goldsrc::physent_t*), float height)
        {
            active_->traces_++;
            goldsrc::pmtrace_t trace{};
            trace.fraction = 1.0f;
            trace.ent = -1;
            trace.startsolid = active_->start_solid_;
            if (active_->head_clear_ && height > 0.0f)
            {
                return trace;
            }

            for (int i = 1; i < count; ++i)
            {
                goldsrc::physent_t* obstacle = &list[i];
                if ((!active_->repeat_hit_ && ignore(obstacle)) ||
                    ((flags & goldsrc::PM_GLASS_IGNORE) && obstacle->rendermode != goldsrc::kRenderNormal))
                {
                    continue;
                }

                trace.ent = i;
                trace.fraction = active_->fraction_;
                break;
            }
            return trace;
        }
    };
} // namespace

nitroapi::EngineData* eng()
{
    return &g_Engine;
}

nitroapi::ClientData* client()
{
    return &g_Client;
}

TEST_F(RadarVisibilityTest, RequiresNinetyPercentTransmission)
{
    goldsrc::entity_state_t& pane = AddPane(25);
    EXPECT_TRUE(CheckEnemy());
    pane.renderamt = 26;
    EXPECT_FALSE(CheckEnemy());
    pane.renderamt = 255;
    EXPECT_FALSE(CheckEnemy());
    pane.renderamt = 0;
    EXPECT_TRUE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, MultipliesOverlappingPanesPerRay)
{
    AddPane(13);
    goldsrc::entity_state_t& second = AddPane(13, goldsrc::kRenderTransColor);
    EXPECT_TRUE(CheckEnemy());
    EXPECT_EQ(3, traces_);
    second.renderamt = 14;
    EXPECT_FALSE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, MultipliesSeparatedPanesOfOneBrushPerRay)
{
    goldsrc::entity_state_t& pane = AddDoublePane(15);
    EXPECT_FALSE(CheckEnemy());
    EXPECT_FALSE(visibility_.CheckPointVisible({100.0f, 0.0f, 0.0f}, 4, time_));

    pane.renderamt = 13;
    EXPECT_TRUE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, CountsAdjacentSolidLeavesAsOnePane)
{
    AddDoublePane(25);
    nodes_[4].children[0] = goldsrc::CONTENTS_SOLID;
    EXPECT_TRUE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, HeadRayMissesSecondPaneOfSameBrush)
{
    AddDoublePane(15);
    for (int i = 0; i < 2; ++i)
    {
        planes_[i].normal[0] = 0.6f;
        planes_[i].normal[2] = -0.8f;
        planes_[i].dist *= 0.6f;
    }

    EXPECT_TRUE(CheckEnemy());
    EXPECT_EQ(3, traces_);
}

TEST_F(RadarVisibilityTest, BlocksInvalidHullBeyondFirstPane)
{
    AddDoublePane(15);
    nodes_[2].planenum = brush_.numplanes;
    EXPECT_FALSE(CheckEnemy());

    nodes_[2].planenum = 1;
    nodes_[2].children[1] = 2;
    EXPECT_FALSE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, CountsOnlyPanesBetweenViewerAndTargetInBrushSpace)
{
    AddDoublePane(15);
    for (goldsrc::mplane_t& plane : planes_)
    {
        plane.normal[0] = 0.0f;
        plane.normal[1] = 1.0f;
    }

    goldsrc::physent_t& hit = pmove->physents[1];
    hit.angles[1] = 90.0f;
    hit.origin[0] = 90.0f;
    EXPECT_FALSE(CheckEnemy());
    hit.origin[0] = 75.0f;
    EXPECT_TRUE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, CountsSeparatedPanesOfNonSolidBrush)
{
    AddDoublePane(15);
    goldsrc::physent_t& decoration = MakeLastPaneNonSolid();
    decoration.angles[1] = 90.0f;

    EXPECT_FALSE(CheckEnemy());
    decoration.origin[0] = 30.0f;
    EXPECT_TRUE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, BlocksUnknownAndMaskedGeometryBehindClearGlass)
{
    AddPane(0);
    goldsrc::entity_state_t& pane = AddPane(0);
    pane.renderfx = goldsrc::kRenderFxPulseFast;
    EXPECT_FALSE(CheckEnemy());
    pane.renderfx = goldsrc::kRenderFxNone;
    pane.messagenum--;
    EXPECT_FALSE(CheckEnemy());
    pane.messagenum++;
    pane.rendermode = goldsrc::kRenderTransAlpha;
    EXPECT_FALSE(CheckEnemy());
    pmove->physents[2].rendermode = goldsrc::kRenderTransAlpha;
    EXPECT_FALSE(CheckEnemy());
    pane.rendermode = goldsrc::kRenderTransTexture;
    pmove->physents[2].rendermode = pane.rendermode;
    pmove->physents[2].info = 100;
    EXPECT_FALSE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, RejectsWorldOnlyFallback)
{
    pmove->numvisent = 0;
    EXPECT_FALSE(CheckEnemy());
    pmove->numvisent = 1;
    pmove->PM_PlayerTraceEx = nullptr;
    EXPECT_FALSE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, BlocksObstructionsNearTarget)
{
    AddPane(0, goldsrc::kRenderNormal);
    fraction_ = 0.995f;
    EXPECT_FALSE(CheckEnemy());
    EXPECT_FALSE(visibility_.CheckPointVisible({100.0f, 0.0f, 0.0f}, 4, time_));
}

TEST_F(RadarVisibilityTest, IgnoresPlayersAndOnlyTheRequestedObjective)
{
    AddPane(0, goldsrc::kRenderNormal);
    pmove->physents[1].player = 1;
    EXPECT_TRUE(CheckEnemy());
    AddPane(0, goldsrc::kRenderNormal);
    EXPECT_TRUE(visibility_.CheckPointVisible({100.0f, 0.0f, 0.0f}, 4, time_));
    EXPECT_FALSE(visibility_.CheckPointVisible({100.0f, 0.0f, 0.0f}, 5, time_));
}

TEST_F(RadarVisibilityTest, CombinesSolidAndNonSolidGlassWithoutCountingSolidTwice)
{
    AddPane(13);
    pmove->visents[pmove->numvisent++] = pmove->physents[1];
    goldsrc::entity_state_t& pane = AddPane(13);
    MakeLastPaneNonSolid();

    EXPECT_TRUE(CheckEnemy());
    pane.renderamt = 14;
    EXPECT_FALSE(CheckEnemy());
    pmove->PM_TraceLineEx = nullptr;
    pane.renderamt = 0;
    EXPECT_FALSE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, AllowsAnIndependentClearHeadRay)
{
    AddPane(255);
    head_clear_ = true;
    EXPECT_TRUE(CheckEnemy());
    EXPECT_EQ(2, traces_);
}

TEST_F(RadarVisibilityTest, RejectsInvalidTracesAndNonProgress)
{
    start_solid_ = true;
    EXPECT_FALSE(CheckEnemy());
    start_solid_ = false;
    AddPane(0);
    fraction_ = -1.0f;
    EXPECT_FALSE(CheckEnemy());
    fraction_ = 0.5f;
    repeat_hit_ = true;
    EXPECT_FALSE(CheckEnemy());
}

TEST_F(RadarVisibilityTest, BlocksUnverifiedBrushState)
{
    goldsrc::entity_state_t& pane = AddPane(-1);
    EXPECT_FALSE(CheckEnemy());
    pane.renderamt = 0;
    pane.number++;
    EXPECT_FALSE(CheckEnemy());
    pane.number--;
    entities_[3].model = nullptr;
    EXPECT_FALSE(CheckEnemy());
    entities_[3].model = &brush_;
    pmove->physents[1].model = nullptr;
    EXPECT_FALSE(CheckEnemy());
}
