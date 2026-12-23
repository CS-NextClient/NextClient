#include "ObjectivesLayer.h"

#include <algorithm>
#include <cmath>
#include <goldsrc/client_api.h>

#include "main.h"

#include "hud/radar/integration/Performance.h"

#include "hud/radar/render/RadarDraw.h"
#include "hud/radar/render/text/RadarLabel.h"
#include "hud/radar/render/RadarPalette.h"
#include "hud/radar/markers/RadarLayerMarker.h"
#include "hud/radar/render/text/RadarText.h"

namespace
{
    constexpr float kSiteHeightScale = 0.093f;
    constexpr int kSiteMinPx = 9;
    constexpr int kSiteMaxPx = 28;

    // Layout cache slots after the player range (see RadarText).
    constexpr int kSiteSlotBase = 70;

    // Marker sizes as a fraction of box.marker_px.
    constexpr float kHostageDotScale = 0.021f;
    constexpr float kBombDotScale = 0.0273f;
} // namespace

ObjectivesLayer::ObjectivesLayer(
    RadarDrawContext& draw,
    radar::integration::Performance& performance,
    RadarVisibility& visibility,
    const RadarPolicy& policy,
    const RadarBroadcast& broadcast,
    RadarText& text,
    const radar::control::State& server
) :
    draw_(draw),
    performance_(performance),
    text_(text),
    server_(server),
    bomb_(visibility, policy, broadcast),
    hostages_(visibility, policy, broadcast)
{}

void ObjectivesLayer::OnPlayerRespawn()
{
    bomb_.Reset();
    hostages_.Reset();
}

void ObjectivesLayer::ResetLayerCache()
{
    for (RadarSiteLayerCache& cache : site_layer_cache_)
    {
        cache.Reset();
    }
}

void ObjectivesLayer::OnVidInit()
{
    ResetLayerCache();
    objective_entities_.OnVidInit();
    hostages_.OnLevelChange();
}

const RadarMapObjectives& ObjectivesLayer::get_map_objectives()
{
    objectives_.EnsureLoaded();

    if (objectives_revision_ != objectives_.get_revision())
    {
        ResetLayerCache();
        objectives_revision_ = objectives_.get_revision();
    }

    return objectives_;
}

void ObjectivesLayer::CollectEntities(const RadarFrame& frame)
{
    performance::PerformanceCpuScope scope(performance_.get_monitor(), performance::PerfStage::RadarObjectives);
    performance_.AddCounter(performance::PerfCounterId::RadarEntitySweeps, 1);
    objective_entities_.CollectEntities(frame, get_map_objectives());
}

void ObjectivesLayer::Draw(const RadarFrame& frame)
{
    performance::PerformanceCpuScope scope(performance_.get_monitor(), performance::PerfStage::RadarObjectives);
    if (spectating_ != frame.ctx.spectating)
    {
        OnPlayerRespawn();
        spectating_ = frame.ctx.spectating;
    }

    if (!frame.ctx.spectating)
    {
        DrawBomb(frame);
    }

    DrawSites(frame);

    if (!frame.ctx.spectating)
    {
        DrawHostages(frame);
    }
}

void ObjectivesLayer::DrawBomb(const RadarFrame& frame)
{
    if (!frame.ctx.local)
    {
        return;
    }

    bomb_.Draw(frame, objective_entities_, std::max(3, (int)(frame.box.marker_px * kBombDotScale)));
}

void ObjectivesLayer::DrawHostages(const RadarFrame& frame)
{
    if (!frame.ctx.local)
    {
        return;
    }

    hostages_.Draw(frame, objective_entities_, std::max(2, (int)(frame.box.marker_px * kHostageDotScale)));
}

void ObjectivesLayer::DrawSites(const RadarFrame& frame)
{
    get_map_objectives();

    int site_px = ComputeSiteHeightPx(frame);
    bool batched = text_.CheckAvailable(site_px);

    float flash_fade = RadarLabel_ComputeFlashFadeFor(batched, frame.flash_alpha);

    if (flash_fade <= 0.0f)
    {
        return;
    }

    if (batched)
    {
        draw_.BeginPrims();
    }

    int fallback_h = 0;

    if (!batched)
    {
        int probe_w = 0;
        gEngfuncs.pfnDrawConsoleStringLen("x", &probe_w, &fallback_h);
    }

    indicators_.clear();
    int count = server_.sites ? (int)server_.sites->size() : objectives_.get_site_count();
    if (server_.sites)
    {
        draw_.SetPrimClip(frame.shape.center, frame.shape.radius, !frame.shape.round);
    }

    float half_height = (batched ? site_px : fallback_h) * 0.5f;
    int extent = frame.layer_view.enabled ? (int)std::ceil(half_height * 1.5f) : 6;
    int indicator_size = std::max(3, (int)std::ceil(half_height * 0.5f));

    for (int i = 0; i < count; ++i)
    {
        RadarLayerStyle style{};
        ncl_math::Vector3 position;
        const char* label;
        if (server_.sites)
        {
            const radar::control::Site& site = (*server_.sites)[i];
            position = site.position;
            label = site.label.c_str();
            style = RadarLayerMarker_ComputeStyle(frame.layer_view, position);
        }
        else
        {
            const BombSite& site = objectives_.get_site(i);
            position = site.pos;
            label = site.label;
            if (frame.layer_view.enabled && frame.layer_view.map)
            {
                site_layer_cache_[i].Prepare(*frame.layer_view.map, site.volumes, frame.layer_view.active);
                style = site_layer_cache_[i].ComputeStyle(frame.layer_view);
            }
        }

        RadarLayerPlacement placement = RadarLayerMarker_Place(
            frame.shape, frame.t.WorldToScreen({position.x, position.y}), extent, style, indicator_size, half_height
        );

        ncl_math::Vector2 s = placement.marker;
        if (!*label)
        {
            draw_.DrawDisc(s, half_height * 0.6f, RadarPalette::kGold.WithAlpha((int)(255 * flash_fade * style.opacity)));
        }
        else if (batched)
        {
            ncl_math::Color gold = RadarPalette::kGold.WithAlpha((int)(255 * flash_fade * style.opacity));
            text_.DrawCentered(kSiteSlotBase + i, label, {s.x, s.y - site_px * 0.5f}, site_px, gold);
        }
        else
        {
            int tw = 0;
            int th = 0;
            gEngfuncs.pfnDrawConsoleStringLen(label, &tw, &th);

            RadarLabel_Draw(
                draw_,
                label,
                (int)s.x - tw / 2,
                (int)s.y - fallback_h / 2,
                RadarPalette::kGold.WithAlpha((int)(255 * style.opacity)),
                frame.flash_alpha
            );
        }

        if (style.vertical)
        {
            indicators_.push_back({placement.indicator, style});
        }
    }

    if (batched)
    {
        draw_.EndPrims();
    }

    draw_.BeginPrims();
    for (const SiteIndicator& indicator : indicators_)
    {
        draw_.DrawLayerIndicator(
            indicator.position,
            indicator.style.vertical,
            indicator_size,
            RadarPalette::kGold.WithAlpha((int)(255 * indicator.style.opacity))
        );
    }
    draw_.EndPrims();

    if (server_.sites)
    {
        draw_.ClearPrimClip();
    }
}

int ObjectivesLayer::ComputeSiteHeightPx(const RadarFrame& frame)
{
    // Original site letters are the engine's standard scheme font; the ladder is a stopgap until it resolves.
    int standard = text_.ResolveStandardPx();

    if (standard > 0)
    {
        return standard;
    }

    return std::clamp((int)std::lround(frame.box.marker_px * kSiteHeightScale), kSiteMinPx, kSiteMaxPx);
}
