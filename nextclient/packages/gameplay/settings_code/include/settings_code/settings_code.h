#pragma once

#include <array>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include <crosshair/crosshair.h>
#include <cvars/cvar_defaults.h>
#include <hud/radar_cvars.h>

// A share code carries the settings themselves, without a config file or a server lookup.
namespace settings_code
{
    enum Section
    {
        kCrosshair,
        kBobbing,
        kModel,
        kInertia,
        kCamera,
        kRadar,
        kHud,
        kSectionCount
    };

    inline constexpr uint8_t kAllSections = (1 << kSectionCount) - 1;

    // by Section
    inline constexpr const char* kSectionNames[] = {"crosshair", "bobbing", "model", "inertia", "camera", "radar", "hud"};

    static_assert(std::size(kSectionNames) == kSectionCount);

    enum FieldId
    {
        kCrosshairType,
        kCrosshairSize,
        kCrosshairColorR,
        kCrosshairColorG,
        kCrosshairColorB,
        kCrosshairTranslucent,
        kDynamicCrosshair,

        kBobStyle,
        kBob,
        kBobCycle,
        kBobUp,
        kBobAmtVert,
        kBobAmtLat,
        kBobLowerAmt,

        kViewmodelOffsetX,
        kViewmodelOffsetY,
        kViewmodelOffsetZ,
        kViewmodelFov,
        kViewmodelDisableShift,

        kLagStyle,
        kLagScale,
        kLagSpeed,

        kRollAngle,
        kRollSpeed,
        kCameraMovementScale,
        kCameraMovementInterp,
        kBobCamera,

        kRadarMode,
        kRadarScale,
        kRadarMapScale,
        kRadarMapShift,
        kRadarOpacity,
        kRadarRound,
        kRadarFullMap,
        kRadarShiftScoreboard,
        kRadarRotate,
        kRadarNames,
        kRadarHealth,
        kRadarTracks,
        kRadarMapMode,
        kRadarMapMask,
        kRadarMapSmoothing,
        kRadarBackground,
        kRadarHealthSize,
        kRadarNameSize,
        kRadarAllies,

        kHudColorR,
        kHudColorG,
        kHudColorB,
        kHudColorA,
        kHudColorBlend,

        kFieldCount
    };

    // A value is stored as its number of steps above min, and min and max are the whole range
    // a setting accepts. Crosshair sizes use indices into crosshair::kSizes. Colors use one field per channel.
    struct Field
    {
        Section section;
        const char* cvar;
        float min;
        float max;
        float step;
    };

    using Values = std::array<float, kFieldCount>;

    struct Decoded
    {
        uint8_t sections;
        // only the fields of the sections in the code are set
        Values values;
    };

    consteval Field RadarField(std::string_view name, float step = 1.0f)
    {
        cvars::CvarDefinition definition = radar::FindCvar(name);
        if (!definition.name)
        {
            throw "Unknown radar cvar";
        }

        return {kRadar, definition.name, definition.min_value, definition.max_value, step};
    }

    // In FieldId order: this order is the code format, so new fields only ever go at the
    // end of a section together with a new format version.
    inline constexpr Field kFields[] = {
        {kCrosshair, cvars::kCrosshairType.name, 0, 3, 1},
        {kCrosshair, cvars::kCrosshairSize.name, 0, crosshair::kSizeCount - 1, 1},
        {kCrosshair, cvars::kCrosshairColor.name, 0, 255, 1},
        {kCrosshair, cvars::kCrosshairColor.name, 0, 255, 1},
        {kCrosshair, cvars::kCrosshairColor.name, 0, 255, 1},
        {kCrosshair, cvars::kCrosshairTranslucent.name, 0, 1, 1},
        {kCrosshair, cvars::kDynamicCrosshair.name, 0, 1, 1},

        {kBobbing, cvars::kBobStyle.name, 0, 2, 1},
        {kBobbing, cvars::kBob.name, 0, 0.05f, 0.001f},
        {kBobbing, cvars::kBobCycle.name, 0.1f, 2, 0.01f},
        {kBobbing, cvars::kBobUp.name, 0.05f, 0.95f, 0.01f},
        {kBobbing, cvars::kBobAmtVert.name, 0, 0.4f, 0.01f},
        {kBobbing, cvars::kBobAmtLat.name, 0, 0.8f, 0.01f},
        {kBobbing, cvars::kBobLowerAmt.name, 0, 30, 1},

        {kModel, cvars::kViewmodelOffsetX.name, -8, 8, 0.01f},
        {kModel, cvars::kViewmodelOffsetY.name, -8, 8, 0.01f},
        {kModel, cvars::kViewmodelOffsetZ.name, -8, 8, 0.01f},
        {kModel, cvars::kViewmodelFov.name, 70, 100, 1},
        {kModel, cvars::kViewmodelDisableShift.name, 0, 1, 1},

        {kInertia, cvars::kViewmodelLagStyle.name, 0, 2, 1},
        {kInertia, cvars::kViewmodelLagScale.name, 0, 5, 0.01f},
        {kInertia, cvars::kViewmodelLagSpeed.name, 1, 20, 0.1f},

        {kCamera, cvars::kRollAngle.name, 0, 10, 0.1f},
        {kCamera, cvars::kRollSpeed.name, 10, 400, 1},
        {kCamera, cvars::kCameraMovementScale.name, 0, 2, 0.01f},
        {kCamera, cvars::kCameraMovementInterp.name, 0, 0.5f, 0.01f},
        {kCamera, cvars::kBobCamera.name, 0, 1, 1},

        RadarField("hud_radar_mode"),
        RadarField("hud_radar_scale", 0.01f),
        RadarField("hud_radar_map_scale", 0.01f),
        RadarField("hud_radar_map_shift"),
        RadarField("hud_radar_opacity", 0.01f),
        RadarField("hud_radar_round"),
        RadarField("hud_radar_fullmap"),
        RadarField("hud_radar_shift_scoreboard"),
        RadarField("hud_radar_rotate"),
        RadarField("hud_radar_names"),
        RadarField("hud_radar_health"),
        RadarField("hud_radar_tracks"),
        RadarField("hud_radar_map_mode"),
        RadarField("hud_radar_map_mask"),
        RadarField("hud_radar_map_smoothing"),
        RadarField("hud_radar_bg"),
        RadarField("hud_radar_health_size", 0.01f),
        RadarField("hud_radar_name_size", 0.01f),
        RadarField("hud_radar_allies"),

        {kHud, cvars::kHudColor.name, 0, 255, 1},
        {kHud, cvars::kHudColor.name, 0, 255, 1},
        {kHud, cvars::kHudColor.name, 0, 255, 1},
        {kHud, cvars::kHudColor.name, 0, 255, 1},
        {kHud, cvars::kHudColorBlend.name, 0, 1, 1},
    };

    static_assert(std::size(kFields) == kFieldCount);

    // Values out of a field's range are clamped and rounded to its step.
    std::string Encode(const Values& values, uint8_t sections);

    // Accepts intact codes from both supported versions.
    std::optional<Decoded> Decode(std::string_view code);
}
