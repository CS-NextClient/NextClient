#pragma once

#include <array>
#include <string_view>
#include <vector>

#include "hud/radar/control/Control.h"
#include "hud/radar/integration/Performance.h"
#include "hud/radar/render/RadarDraw.h"
#include "hud/radar/map/MapObjectives.h"
#include "hud/radar/markers/RadarLayerMarker.h"
#include "hud/radar/RadarFrame.h"
#include "hud/radar/layers/objectives/BombMarker.h"
#include "hud/radar/layers/objectives/HostageMarkers.h"
#include "hud/radar/layers/objectives/ObjectiveEntities.h"

class RadarVisibility;
class RadarPolicy;
class RadarBroadcast;
class RadarText;

class ObjectivesLayer
{
    struct SiteIndicator
    {
        ncl_math::Vector2 position;
        RadarLayerStyle style;
    };

    RadarText& text_;
    const radar::control::State& server_;
    std::vector<SiteIndicator> indicators_;

    RadarMapObjectives objectives_;
    std::array<RadarSiteLayerCache, RadarMapObjectives::kMaxSites> site_layer_cache_;
    size_t objectives_revision_{};

    ObjectiveEntities objective_entities_;
    BombMarker bomb_;
    HostageMarkers hostages_;
    bool spectating_{};
    RadarDrawContext& draw_;
    radar::integration::Performance& performance_;

public:
    explicit ObjectivesLayer(
        RadarDrawContext& draw,
        radar::integration::Performance& performance,
        RadarVisibility& visibility,
        const RadarPolicy& policy,
        const RadarBroadcast& broadcast,
        RadarText& text,
        const radar::control::State& server
    );

    // Refills the entity snapshot the draws read and advances the throttled sight cadence.
    void CollectEntities(const RadarFrame& frame);

    void Draw(const RadarFrame& frame);

    void OnPlayerRespawn();
    void OnVidInit();
    void ResetLayerCache();

    // Reparse the entity lump when the map or the requested site letters change.
    const RadarMapObjectives& EnsureMapObjectives(std::string_view letters);

private:
    void DrawBomb(const RadarFrame& frame);
    void DrawSites(const RadarFrame& frame);
    void DrawHostages(const RadarFrame& frame);

    int ComputeSiteHeightPx(const RadarFrame& frame);
};
