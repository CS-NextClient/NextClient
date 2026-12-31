#pragma once

#include <ncl_math/color.h>

#include "HudBase.h"
#include "HudBaseHelper.h"
#include "ScoreboardVisibility.h"
#include "hud/radar/control/Control.h"
#include "hud/radar/markers/RadarBroadcast.h"
#include "hud/radar/render/text/RadarText.h"
#include "hud/radar/policy/SmokeRegistry.h"
#include "hud/radar/policy/Visibility.h"
#include "hud/radar/policy/RadarPolicy.h"
#include "hud/radar/render/RadarView.h"
#include "hud/radar/RadarFrame.h"
#include "hud/radar/map/layers/RadarLayerContext.h"
#include "hud/radar/integration/LayerAnalysis.h"
#include "hud/radar/map/MapBspGeometry.h"
#include "hud/radar/map/MapOverrides.h"
#include "hud/radar/integration/RadarScoreboard.h"
#include "hud/radar/layers/BackdropLayer.h"
#include "hud/radar/layers/ServerLayer.h"
#include "hud/radar/layers/PlayersLayer.h"
#include "hud/radar/layers/ObjectivesLayer.h"

class HudRadarAdvanced : public HudBase, public HudBaseHelper
{
private:
    radar::integration::Performance& performance_;
    RadarDrawContext draw_;
    nitroapi::SDL2Data* sdl_{};
    bool has_current_context_{};
    bool has_current_window_{};
    std::vector<std::shared_ptr<nitroapi::Unsubscriber>> graphics_subscriptions_;
    bool shutdown_{};
    FrameContext ctx_{};
    bool signal_lost_{};
    bool map_unavailable_{};
    RadarScoreboard scoreboard_;
    hud::ScoreboardVisibility& scoreboard_visibility_;

    // Declared before the members that hold references to them (visibility_, backdrop_,
    // objectives_).
    radar::control::Control control_;
    SmokeRegistry smoke_;
    RadarBroadcast broadcast_;
    RadarMapLayers map_layers_;
    RadarMapOverrides map_overrides_;
    radar::integration::LayerAnalysis layer_analysis_;
    RadarLayerContext layer_context_;
    RadarLayerLifecycle layer_lifecycle_;
    RadarVisibility visibility_;
    RadarPolicy policy_;
    RadarText text_;
    BackdropLayer backdrop_;
    ServerLayer server_layer_;
    PlayersLayer players_;
    ObjectivesLayer objectives_;

    // Serverinfo changes only on a server "serverinfo" command, so hints are re-read on
    // this cadence rather than every frame.
    float last_hint_read_{};

    int flash_alpha_{};
    char layer_map_[64]{};
    char layer_correction_path_[128]{};
    float layer_analysis_ms_{};
    RadarMapPreparationDiagnostic layer_preparation_{};
    radar::MapMode map_mode_ = radar::MapMode::None;
    uint64_t frame_count_{};
    float layer_frame_time_{};
    bool has_layer_frame_time_{};

    static constexpr float kHintInterval = 1.0f;

public:
    HudRadarAdvanced(
        nitroapi::NitroApiInterface* nitro_api,
        radar::integration::Performance& performance,
        taskcoro::TaskCoroImplInterface& scheduler,
        hud::ScoreboardVisibility& scoreboard_visibility
    );
    void Shutdown();
    void ResetGraphics();
    ~HudRadarAdvanced() override;

    bool OverridesStock() const;
    void Init() override;
    void Think(float time) override;
    void VidInit() override;
    void InitHUDData() override;
    void Reset() override;
    void Draw(float flTime) override;
    void PrepareHudTextZone();
    void UpdateScoreboard(bool hud_visible);

private:
    bool IsSelected() const;
    bool CheckReady(bool selected);
    bool PrepareGraphics();
    void StopGraphicsCallbacks();
    void* CurrentContext() const;
    void* CurrentWindow() const;
    RadarBox ComputeBox(bool spectating);
    RadarTransform ComputeTransform(const RadarBox& box, const RadarShape& shape) const;
    bool ShouldDraw();
    void UpdateFrameContext(bool spectating);
    bool PrepareMap(radar::MapMode mode, bool spectating, float time);
    void UpdatePolicy(float flTime);
    void OnPlayerRespawn(PlayersLayer::ResetReason reason = PlayersLayer::ResetReason::Hud, float previous_time = 0.0f, float time = 0.0f);
    void ResetMapLayers();
    void LoadMapOverrides();
    void ReportLayerFailure(radar::MapMode mode, int layer);
    RadarMapStatus EnsureMapLayers(radar::MapMode mode);
    RadarMapStatus EnsureMapLayout(radar::MapMode mode, bool prepare_only = false);
    void UpdateLayerContext(bool spectating, float time);

    int ComputeFlashAlpha(ncl_math::Color& color); // 0 when not blinding; writes the flash color
};
