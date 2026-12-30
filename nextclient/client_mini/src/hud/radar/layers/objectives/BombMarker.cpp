#include "BombMarker.h"

#include <algorithm>
#include <cmath>

#include "main.h"

#include <ncl_math/scalar.h>
#include <goldsrc/client_api.h>
#include <goldsrc/cstrike/game.h>
#include <goldsrc/cstrike/hud.h>
#include <goldsrc/cvar.h>
#include <goldsrc/entity.h>

#include "hud/radar/policy/ObjectiveSource.h"
#include "hud/radar/markers/RadarBroadcast.h"
#include "hud/radar/render/RadarDraw.h"
#include "hud/radar/render/RadarPalette.h"
#include "hud/radar/markers/RadarLayerMarker.h"
#include "hud/radar/policy/RadarPolicy.h"
#include "hud/radar/markers/ServerMarker.h"
#include "hud/radar/policy/Visibility.h"

namespace
{
    constexpr float kBombPulsePeriod = 4.4f; // seconds
    constexpr float kBombIconScale = 1.5f;

    constexpr int kHistoryMask = goldsrc::HISTORY_MAX - 1;

    // Mirrors the engine's CL_InterpolateModel; ent->origin alone steps at the server update rate.
    bool InterpEntityPosition(goldsrc::cl_entity_t* ent, float target, ncl_math::Vector3& out)
    {
        if (ent->curstate.effects & goldsrc::EF_NOINTERP)
        {
            out = ncl_math::Vector3::Ref(ent->origin);

            return true;
        }

        int cur = ent->current_position;
        int idx0 = cur & kHistoryMask;
        int idx1 = (cur - 1) & kHistoryMask;

        if (ent->ph[idx0].animtime >= target)
        {
            for (int i = 1; i < kHistoryMask; i++)
            {
                int p = (cur - i) & kHistoryMask;

                if (ent->ph[p].animtime == 0.0f)
                {
                    break;
                }

                if (ent->ph[p].animtime < target)
                {
                    idx0 = (cur - i + 1) & kHistoryMask;
                    idx1 = (cur - i) & kHistoryMask;
                    break;
                }
            }
        }

        const goldsrc::position_history_t& ph0 = ent->ph[idx0];
        const goldsrc::position_history_t& ph1 = ent->ph[idx1];

        if (ph1.animtime == 0.0f || ph0.animtime <= ph1.animtime)
        {
            return false;
        }

        float scale = ncl_math::Saturate((target - ph1.animtime) / (ph0.animtime - ph1.animtime));
        ncl_math::Vector3 p0 = ncl_math::Vector3::Ref(ph0.origin);
        ncl_math::Vector3 p1 = ncl_math::Vector3::Ref(ph1.origin);
        out = ncl_math::Lerp(p1, p0, scale);
        return true;
    }
} // namespace

BombMarker::BombMarker(RadarVisibility& visibility, const RadarPolicy& policy, const RadarBroadcast& broadcast) :
    visibility_(visibility),
    policy_(policy),
    broadcast_(broadcast)
{
}

void BombMarker::Reset()
{
    spot_ = Spot{};
    pulse_start_ = -1.0f;
    marker_valid_ = false;
    appear_time_ = -1.0f;
    visible_ = false;
}

float BombMarker::ComputeInterpLag()
{
    if (!ex_interp_)
    {
        ex_interp_ = gEngfuncs.pfnGetCvarPointer("ex_interp");
    }

    float ex = ex_interp_ ? ex_interp_->value : 0.0f;

    return (ex <= 0.0f || ex > 0.1f) ? 0.1f : ex;
}

void BombMarker::UpdatePulse(bool planted, float time)
{
    if (!planted)
    {
        pulse_start_ = -1.0f;
        return;
    }

    if (pulse_start_ < 0.0f)
    {
        pulse_start_ = time;
    }
}

void BombMarker::DrawMarker(const RadarFrame& frame, ncl_math::Vector3 world, int size, bool planted, float fade)
{
    float half_extent = size * kBombIconScale;
    int inset = (int)std::ceil(half_extent * std::sqrt(2.0f));
    RadarLayerStyle style = RadarLayerMarker_ComputeStyle(frame.layer_view, world);
    RadarLayerPlacement placement =
        RadarLayerMarker_Place(frame.shape, frame.t.WorldToScreen({world.x, world.y}), inset, style, size, half_extent);
    ncl_math::Vector2 s = placement.marker;
    float f = ncl_math::Saturate(fade) * style.opacity;

    frame.draw.BeginPrims();

    int a = 255;

    if (planted)
    {
        float since = std::max(0.0f, frame.time - pulse_start_);

        for (int k = 0; k < 2; k++)
        {
            // Skip a ring until its launch time, or the second wave appears pre-expanded.
            float tk = since - k * 0.5f * kBombPulsePeriod;

            if (tk < 0.0f)
            {
                continue;
            }

            float phase = std::fmod(tk / kBombPulsePeriod, 1.0f);
            float rr = size * (1.2f + phase * 5.5f);
            int ra = (int)((1.0f - phase) * 150.0f * f);

            if (ra > 0)
            {
                frame.draw.DrawRing(s, rr, rr - 2.5f, RadarPalette::kGold.WithAlpha(ra));
            }
        }

        float pulse = 0.5f + 0.5f * std::sin(frame.time * 3.0f);
        a = (int)(110 + 145 * pulse);
    }

    a = (int)(a * f);

    frame.draw.DrawBomb(s, half_extent, RadarPalette::kGold.WithAlpha(a));
    frame.draw.DrawLayerIndicator(placement.indicator, style.vertical, size, RadarPalette::kGold.WithAlpha(a));

    frame.draw.EndPrims();
}

void BombMarker::DrawFromBroadcast(const RadarFrame& frame, const ObjectiveEntities& entities, int size, float interp_lag)
{
    const RadarBroadcast::Bomb& bomb = broadcast_.get_bomb();
    const ObjectiveEntities::BombEnt& live = entities.get_bomb();

    bool reported = bomb.active && ObjectiveSource_IsBombReportCurrent(bomb.planted, frame.time - bomb.time, frame.ctx.spectating);

    if (frame.ctx.spectating && !(live.found && live.planted) && !(reported && bomb.planted))
    {
        int max_clients = std::min(kRadarMaxPlayers, gEngfuncs.GetMaxClients());

        for (int i = 1; i <= max_clients; i++)
        {
            const goldsrc::cstrike::extra_player_info_t& player = client()->g_PlayerExtraInfo[i];

            if (!player.dead && player.teamnumber == goldsrc::cstrike::TEAM_TERRORIST && player.has_c4)
            {
                pulse_start_ = -1.0f;
                appear_time_ = -1.0f;
                return;
            }
        }
    }

    if (!reported && !live.found)
    {
        pulse_start_ = -1.0f;
        appear_time_ = -1.0f;
        return;
    }

    if (appear_time_ < 0.0f)
    {
        appear_time_ = frame.time;
    }

    ncl_math::Vector3 bomb_pos = bomb.pos;
    bool planted = bomb.planted;

    // The snapshot outranks the report: it is current, and for a spectator it is the only news of a drop.
    if (live.found)
    {
        bomb_pos = live.pos;
        InterpEntityPosition(live.ent, gEngfuncs.GetClientTime() - interp_lag, bomb_pos);
        planted = live.planted;
    }

    // Hold a dropped bomb for ex_interp so its position history fills, else it jerks to catch up.
    if (!planted && frame.time - appear_time_ < interp_lag)
    {
        return;
    }

    UpdatePulse(planted, frame.time);
    DrawMarker(frame, bomb_pos, size, planted, 1.0f);
}

void BombMarker::DrawFromSight(const RadarFrame& frame, const ObjectiveEntities& entities, int size, float interp_lag)
{
    const ObjectiveEntities::BombEnt& live = entities.get_bomb();

    if (!live.found)
    {
        visible_ = false;
    }
    else
    {
        // RadarVisibility defers its physent rebuild to the frame's first test, so untested frames are free.
        if (entities.is_test_due())
        {
            visible_ = visibility_.CheckPointVisible(ncl_math::Vector3::Ref(live.ent->origin), live.ent->index, frame.time);
        }

        if (visible_)
        {
            spot_.valid = true;
            spot_.pos = live.pos;
            InterpEntityPosition(live.ent, gEngfuncs.GetClientTime() - interp_lag, spot_.pos);
            spot_.planted = live.planted;
            spot_.last_seen = frame.time;
        }
    }

    if (!spot_.valid)
    {
        pulse_start_ = -1.0f;
        return;
    }

    float age = frame.time - spot_.last_seen;

    if (age < 0.0f || age > kObjectiveSightMemory)
    {
        spot_.valid = false;
        pulse_start_ = -1.0f;
        return;
    }

    UpdatePulse(spot_.planted, frame.time);
    DrawMarker(frame, spot_.pos, size, spot_.planted, ncl_math::HoldLinear(age, kObjectiveSightHold, kObjectiveSightMemory));
}

// A re-purposed bomb message: never gated by line of sight, since the reveal is the server's own
// doing, and it expires on its own because the clearing BombPickup may never arrive.
void BombMarker::DrawServerMarker(const RadarFrame& frame, int size)
{
    const RadarBroadcast::Bomb& bomb = broadcast_.get_bomb();

    if (!bomb.active || !policy_.is_marker_visible())
    {
        marker_valid_ = false;
        return;
    }

    ncl_math::Vector3 target = bomb.pos;

    if (marker_valid_)
    {
        marker_pos_ = ServerMarker_Ease(marker_pos_, target, frame.dt);
    }
    else
    {
        marker_pos_ = target;
        marker_valid_ = true;
    }

    RadarLayerStyle style = RadarLayerMarker_ComputeStyle(frame.layer_view, marker_pos_);
    int extent = frame.layer_view.enabled ? (int)std::ceil(size + 1.5f) : size;
    RadarLayerPlacement placement =
        RadarLayerMarker_Place(frame.shape, frame.t.WorldToScreen({marker_pos_.x, marker_pos_.y}), extent, style, size);
    ncl_math::Color color = RadarPalette::kServerMarker.WithAlpha((int)(255 * style.opacity));
    frame.draw.BeginPrims();
    ServerMarker_DrawShape(frame.draw, placement.marker, size, color);
    frame.draw.DrawLayerIndicator(placement.indicator, style.vertical, size, color);
    frame.draw.EndPrims();
}

void BombMarker::Draw(const RadarFrame& frame, const ObjectiveEntities& entities, int size)
{
    BombSource source = ObjectiveSource_ChooseBomb(policy_.get_bomb_intent(), {frame.ctx.local_team, frame.ctx.spectating});

    if (source == BombSource::ServerMarker)
    {
        DrawServerMarker(frame, size);
        return;
    }

    // Kept above the source dispatch: inside a branch, a Terrorist frame leaves this stale and a
    // later mode flip snaps the marker across the map.
    marker_valid_ = false;

    if (source == BombSource::Broadcast)
    {
        DrawFromBroadcast(frame, entities, size, ComputeInterpLag());
    }
    else if (source == BombSource::Sight)
    {
        DrawFromSight(frame, entities, size, ComputeInterpLag());
    }
}
