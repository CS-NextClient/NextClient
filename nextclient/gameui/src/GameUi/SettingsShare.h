#pragma once

#include <array>
#include <optional>
#include <string>

#include <hud/hud_color.h>
#include <settings_code/settings_code.h>

// Share codes for the Game options tab, read from and written to the cvars.
namespace settings_share
{
    // Radar has its own dialog, so the Game page must hold imported values until Apply.
    class RadarSettings
    {
    private:
        struct Pending
        {
            float original;
            float imported;
        };

        std::array<std::optional<Pending>, settings_code::kFieldCount> pending_;

    public:
        settings_code::Values Read() const;
        void Import(const settings_code::Values& values);
        void Confirm(settings_code::FieldId field);
        void Apply();
        void Reset();
    };

    class RadarPreview
    {
    private:
        std::array<std::optional<std::string>, settings_code::kFieldCount> originals_;

    public:
        void Set(settings_code::FieldId field, float value);
        void Confirm(settings_code::FieldId field, RadarSettings* settings);
        void Restore();
    };

    void StoreHud(settings_code::Values& values, ncl_math::Color color, hud::BlendMode blend);
    ncl_math::Color GetHudColor(const settings_code::Values& values);
    ncl_math::Color ReadHudColor();
    bool WriteHudColor(ncl_math::Color color);
    bool WriteHudBlend(hud::BlendMode blend);

    bool IsServerControlledCvar(const char* name);
    bool ReadToggle(settings_code::FieldId id);
    settings_code::Values ReadCvars(uint8_t sections = settings_code::kAllSections);

    // Returns the names of the cvars that did not accept their requested values.
    std::string WriteCvars(const settings_code::Decoded& decoded);

    // The Section a console argument names, or -1.
    int SectionByName(const char* name);

    // ncl_settings_export [section...] and ncl_settings_import <code>
    void RegisterCommands();
}
