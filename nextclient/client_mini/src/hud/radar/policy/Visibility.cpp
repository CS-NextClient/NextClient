#include "Visibility.h"

#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <type_traits>
#include <utility>

#include "main.h"

#include <ncl_math/vec3.h>
#include <ncl_utils/scope_exit.h>
#include <goldsrc/client_api.h>
#include <goldsrc/cstrike/hud.h>
#include <goldsrc/engine/model.h>
#include <goldsrc/entity.h>
#include <goldsrc/event_api.h>
#include <goldsrc/pmove.h>
#include <goldsrc/view.h>

#include "hud/radar/RadarFrame.h"
#include "hud/radar/policy/RadarPolicy.h"
#include "hud/radar/policy/SmokeRegistry.h"
#include "hud/radar/render/RadarFade.h"
#include "view.h"

namespace
{
    constexpr float kVisInterval = 0.05f;
    constexpr float kEyeZ = goldsrc::PM_VEC_VIEW;
    constexpr float kDuckEyeZ = goldsrc::PM_VEC_DUCK_VIEW;
    // The second trace point on a target, just above eye level.
    // (the standing hull reaches +36, and testing its top would spot a player whose head is still behind cover)
    constexpr float kHeadEyeOffset = 5.0f;
    constexpr float kEnemyHeadZ = kEyeZ + kHeadEyeOffset;
    // m_iFOV is the 4:3 horizontal FOV and the cone is tested against a single point per
    // target, so both a wider aspect and a target at the screen edge fall outside fov/2.
    constexpr float kLocalFovPadDeg = 10.0f;
    constexpr float kTeamFovDeg = 65.0f; // half-cone; teammate aim is unknown
    constexpr int kBlindAlpha = 150;
    constexpr double kMinimumTransmission = 0.9;

    // pm_shared's hull table: 0 standing, 1 ducking, 2 point, 3 large.
    constexpr int kDuckHull = 1;
    constexpr int kPointHull = 2;

    constexpr std::size_t kTraceCapacity = std::extent_v<decltype(goldsrc::playermove_t::physents)>;
    static_assert(std::extent_v<decltype(goldsrc::playermove_t::visents)> == kTraceCapacity);

    struct TraceFilter
    {
        const goldsrc::physent_t* entities;
        int objective_index;
        bool non_solid_only;
        std::bitset<kTraceCapacity> passed{};
    };

    // GoldSrc invokes the filter synchronously without a user data argument.
    thread_local const TraceFilter* g_TraceFilter{};

    bool IsInCone(const ncl_math::Vector3& eye, const ncl_math::Vector3& fwd, const ncl_math::Vector3& target, float cos_half)
    {
        ncl_math::Vector3 to = target - eye;
        float len = to.Length();

        if (len < 1.0f)
        {
            return true;
        }

        return to.Dot(fwd) / len >= cos_half;
    }

    bool IsNonSolidBrush(const goldsrc::physent_t& entity)
    {
        return entity.model && entity.model->type == goldsrc::mod_brush &&
               (entity.solid == goldsrc::SOLID_TRIGGER || (entity.solid == goldsrc::SOLID_NOT && !entity.skin));
    }

    int IgnoreEntity(goldsrc::physent_t* entity)
    {
        const TraceFilter& filter = *g_TraceFilter;
        if (entity->player || (filter.objective_index > 0 && entity->info == filter.objective_index))
        {
            return true;
        }

        if (filter.non_solid_only && !IsNonSolidBrush(*entity))
        {
            return true;
        }

        return filter.passed[entity - filter.entities];
    }

    double BrushTransmission(const goldsrc::physent_t& hit)
    {
        if (hit.info <= 0 || !hit.model || hit.model->type != goldsrc::mod_brush ||
            (hit.rendermode != goldsrc::kRenderTransTexture && hit.rendermode != goldsrc::kRenderTransColor))
        {
            return 0.0;
        }

        const goldsrc::cl_entity_t* entity = gEngfuncs.GetEntityByIndex(hit.info);
        if (!entity || entity->model != hit.model || entity->curstate.number != hit.info ||
            entity->curstate.messagenum != eng()->client_state->parsecount)
        {
            return 0.0;
        }

        const goldsrc::entity_state_t& state = entity->curstate;
        if (state.solid != hit.solid || state.rendermode != hit.rendermode || state.renderfx != goldsrc::kRenderFxNone ||
            state.renderamt < 0 || state.renderamt > 255)
        {
            return 0.0;
        }

        return (255 - state.renderamt) / 255.0;
    }

    bool CheckTransmission(
        radar::integration::Performance& performance,
        ncl_math::Vector3 start,
        ncl_math::Vector3 end,
        int objective_index,
        bool non_solid_only,
        double& transmission
    )
    {
        int count = non_solid_only ? pmove->numvisent : pmove->numphysent;
        TraceFilter filter{non_solid_only ? pmove->visents : pmove->physents, objective_index, non_solid_only};
        const TraceFilter* previous = std::exchange(g_TraceFilter, &filter);
        auto restore = ncl_utils::MakeScopeExit([previous] { g_TraceFilter = previous; });

        // Retrace the entire segment so overlapping brushes cannot hide a second obstruction.
        while (true)
        {
            performance.AddCounter(performance::PerfCounterId::RadarVisibilityTraces, 1);
            goldsrc::pmtrace_t trace;
            if (non_solid_only)
            {
                const goldsrc::pmtrace_t* result =
                    pmove->PM_TraceLineEx(start.data(), end.data(), goldsrc::PM_TRACELINE_ANYVISIBLE, kPointHull, IgnoreEntity);
                if (!result)
                {
                    return false;
                }

                trace = *result;
            }
            else
            {
                trace = pmove->PM_PlayerTraceEx(start.data(), end.data(), goldsrc::PM_STUDIO_BOX, IgnoreEntity);
            }

            if (trace.startsolid || trace.allsolid)
            {
                return false;
            }

            if (trace.fraction == 1.0f)
            {
                return trace.ent == -1;
            }

            if (!(trace.fraction >= 0.0f && trace.fraction < 1.0f) || trace.ent <= 0 || trace.ent >= count || filter.passed[trace.ent])
            {
                return false;
            }

            transmission *= BrushTransmission(filter.entities[trace.ent]);
            if (transmission < kMinimumTransmission)
            {
                return false;
            }

            filter.passed.set(trace.ent);
        }
    }

    bool IsLocalBlind()
    {
        goldsrc::screenfade_t sf = {};
        gEngfuncs.pfnGetScreenFade(&sf);

        // Only a near-white fade (flashbang) blinds; ignore tinted map fades.
        if (!RadarFade_IsNearWhite(sf))
        {
            return false;
        }

        return RadarFade_ComputeAlpha(sf, gEngfuncs.GetClientTime()) >= kBlindAlpha;
    }
} // namespace

void RadarVisibility::Reset()
{
    spotted_.fill(Spotted{});
    objective_viewer_count_ = 0;
    last_update_ = 0.0f;
    objective_tests_open_ = false;
    traces_begun_ = false;
    trace_mode_ = TraceMode::Unavailable;
}

void RadarVisibility::BeginTraces()
{
    gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction(FALSE, TRUE);
    gEngfuncs.pEventAPI->EV_PushPMStates();
    gEngfuncs.pEventAPI->EV_SetTraceHull(kPointHull);

    trace_mode_ = TraceMode::Unavailable;
    if (!pmove || !pmove->PM_PlayerTraceEx)
    {
        return;
    }

    auto valid_count = [](int count) { return count > 0 && count <= (int)kTraceCapacity; };
    if (!valid_count(pmove->numphysent) || !valid_count(pmove->numvisent))
    {
        return;
    }

    // Non-solid brushes such as func_illusionary only appear in the visible entity list.
    if (std::any_of(pmove->visents, pmove->visents + pmove->numvisent, IsNonSolidBrush))
    {
        trace_mode_ = pmove->PM_TraceLineEx ? TraceMode::SolidAndNonSolid : TraceMode::Unavailable;
    }
    else
    {
        trace_mode_ = TraceMode::Solid;
    }
}

bool RadarVisibility::CheckViewerSees(const Viewer& viewer, const ncl_math::Vector3 (&points)[2], float time, int objective_index) const
{
    if (trace_mode_ == TraceMode::Unavailable)
    {
        return false;
    }

    if (!IsInCone(viewer.eye, viewer.fwd, points[0], viewer.cos_half))
    {
        return false;
    }

    for (const ncl_math::Vector3& point : points)
    {
        double transmission = 1.0;
        if (!CheckTransmission(performance_, viewer.eye, point, objective_index, false, transmission))
        {
            continue;
        }

        if (trace_mode_ == TraceMode::SolidAndNonSolid &&
            !CheckTransmission(performance_, viewer.eye, point, objective_index, true, transmission))
        {
            continue;
        }

        if (!smoke_.Blocks(viewer.eye, point, time))
        {
            return true;
        }
    }

    return false;
}

RadarVisibility::Viewer RadarVisibility::MakeLocalViewer()
{
    Viewer viewer;
    viewer.eye = ncl_math::Vector3::Ref(g_MainViewOrigin);
    ncl_math::AngleVectors(g_MainViewAngles, viewer.fwd.data(), nullptr, nullptr);
    float fov = 90.0f;

    if (gHUD && gHUD->m_iFOV && *gHUD->m_iFOV > 1)
    {
        fov = (float)*gHUD->m_iFOV;
    }

    viewer.cos_half = std::cos((fov * 0.5f + kLocalFovPadDeg) * ncl_math::kDeg2Rad);
    return viewer;
}

void RadarVisibility::AddTeamObjectiveViewers(const SweepContext& ctx, const RadarPolicy& policy)
{
    for (int i = 1; i <= ctx.max_clients; i++)
    {
        if (i == ctx.self_player_id)
        {
            continue;
        }

        goldsrc::cstrike::extra_player_info_t& ex = ctx.extra[i];

        if (ex.dead || RadarTeam_From(ex.teamnumber) != ctx.my_team)
        {
            continue;
        }

        // A teammate the server stopped revealing must not lend us its eyes.
        if (!policy.IsAllyRevealed(i))
        {
            continue;
        }

        goldsrc::cl_entity_t* ent = gEngfuncs.GetEntityByIndex(i);

        if (!ent || !ent->player || ent->curstate.messagenum != ctx.msgnum)
        {
            continue;
        }

        float eye_z = ent->curstate.usehull == kDuckHull ? kDuckEyeZ : kEyeZ;

        Viewer& viewer = objective_viewers_[objective_viewer_count_++];
        viewer.eye = RadarFrame_GetPlayerPosition(*ent);
        viewer.eye.z += eye_z;

        float yaw = ent->angles[1] * ncl_math::kDeg2Rad;
        viewer.fwd = {std::cos(yaw), std::sin(yaw), 0.0f};
        viewer.cos_half = std::cos(kTeamFovDeg * ncl_math::kDeg2Rad);
    }
}

void RadarVisibility::SpotEnemies(
    const SweepContext& ctx,
    const RadarPolicy& policy,
    const Viewer& local_viewer,
    float time
)
{
    for (int i = 1; i <= ctx.max_clients; i++)
    {
        goldsrc::cstrike::extra_player_info_t& ex = ctx.extra[i];

        if (i == ctx.self_player_id || ex.dead)
        {
            continue;
        }

        RadarTeam team = RadarTeam_From(ex.teamnumber);

        if (team != RadarTeam::Terrorist && team != RadarTeam::CounterTerrorist)
        {
            continue;
        }

        if (team == ctx.my_team && policy.IsAllyRevealed(i))
        {
            continue;
        }

        goldsrc::cl_entity_t* ent = gEngfuncs.GetEntityByIndex(i);

        if (!ent || !ent->player || ent->curstate.messagenum != ctx.msgnum)
        {
            continue;
        }

        ncl_math::Vector3 target_points[2];
        target_points[0] = RadarFrame_GetPlayerPosition(*ent);
        target_points[1] = target_points[0];
        target_points[1].z += ent->curstate.usehull == kDuckHull ? kDuckEyeZ + kHeadEyeOffset : kEnemyHeadZ;

        if (CheckViewerSees(local_viewer, target_points, time, 0))
        {
            Spotted& spotted = spotted_[i];
            spotted.pos = target_points[0];
            spotted.yaw = ent->angles[1];
            spotted.visible = true;
        }
    }
}

void RadarVisibility::Update(int self_player_id, RadarTeam my_team, bool spectating, float time, const RadarPolicy& policy)
{
    performance::PerformanceCpuScope scope(performance_.get_monitor(), performance::PerfStage::RadarVisibility);

    if (spectating || my_team == RadarTeam::Unassigned)
    {
        Reset();
        return;
    }

    // Objective tests also run on frames between visibility updates.
    if (time >= last_update_ && time - last_update_ < kVisInterval)
    {
        return;
    }

    last_update_ = time;
    spotted_.fill(Spotted{});
    objective_viewer_count_ = 0;

    if (!gEngfuncs.GetLocalPlayer())
    {
        return;
    }

    SweepContext sweep_context;
    sweep_context.self_player_id = self_player_id;
    sweep_context.my_team = my_team;
    // The client player arrays are sized for 64; the engine caps maxclients at 32.
    sweep_context.max_clients = std::min<int>(kRadarMaxPlayers, gEngfuncs.GetMaxClients());
    sweep_context.msgnum = eng()->client_state->parsecount;
    sweep_context.extra = client()->g_PlayerExtraInfo;

    if (!IsLocalBlind())
    {
        Viewer local_viewer = MakeLocalViewer();
        objective_viewers_[objective_viewer_count_++] = local_viewer;

        BeginTraces();
        SpotEnemies(sweep_context, policy, local_viewer, time);
        gEngfuncs.pEventAPI->EV_PopPMStates();
    }

    AddTeamObjectiveViewers(sweep_context, policy);
}

bool RadarVisibility::IsEnemyVisible(int player_id, ncl_math::Vector3& out_pos, float& out_yaw) const
{
    if (player_id < 1 || player_id > kRadarMaxPlayers || !spotted_[player_id].visible)
    {
        return false;
    }

    out_pos = spotted_[player_id].pos;
    out_yaw = spotted_[player_id].yaw;
    return true;
}

void RadarVisibility::BeginObjectiveTests()
{
    // Arm only: the PM setup is deferred to the first CheckPointVisible.
    objective_tests_open_ = true;
}

void RadarVisibility::EndObjectiveTests()
{
    performance::PerformanceCpuScope scope(performance_.get_monitor(), performance::PerfStage::RadarVisibility);

    objective_tests_open_ = false;

    if (!traces_begun_)
    {
        return;
    }

    gEngfuncs.pEventAPI->EV_PopPMStates();
    traces_begun_ = false;
}

bool RadarVisibility::CheckPointVisible(const ncl_math::Vector3& origin, int objective_index, float time)
{
    performance::PerformanceCpuScope scope(performance_.get_monitor(), performance::PerfStage::RadarVisibility);

    if (objective_viewer_count_ == 0)
    {
        return false;
    }

    ncl_math::Vector3 target_points[2];
    target_points[0] = origin;
    target_points[1] = origin;
    target_points[1].z += kEnemyHeadZ;

    // Inside a batch the trace context opens on first use and stays open until
    // EndObjectiveTests; outside one it lasts only for this call.
    bool own_setup = !objective_tests_open_ && !traces_begun_;

    if (!traces_begun_)
    {
        BeginTraces();
        traces_begun_ = !own_setup;
    }

    bool visible = std::any_of(objective_viewers_.begin(), objective_viewers_.begin() + objective_viewer_count_, [&](const Viewer& viewer) {
        return CheckViewerSees(viewer, target_points, time, objective_index);
    });

    if (own_setup)
    {
        gEngfuncs.pEventAPI->EV_PopPMStates();
    }

    return visible;
}
