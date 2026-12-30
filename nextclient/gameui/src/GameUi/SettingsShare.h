#pragma once

#include <optional>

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
            settings_code::Values original;
            settings_code::Values imported;
        };

        std::optional<Pending> pending_;

    public:
        settings_code::Values Read() const;
        void Import(const settings_code::Values& values);
        void Apply();
        void Reset();
    };

    void StoreHud(settings_code::Values& values, ncl_math::Color color, hud::BlendMode blend);
    ncl_math::Color GetHudColor(const settings_code::Values& values);
    ncl_math::Color ReadHudColor();
    void WriteHudColor(ncl_math::Color color);

    settings_code::Values ReadCvars(uint8_t sections = settings_code::kAllSections);

    // Writes only the sections the code carries.
    void WriteCvars(const settings_code::Decoded& decoded);

    // The Section a console argument names, or -1.
    int SectionByName(const char* name);

    // ncl_settings_export [section...] and ncl_settings_import <code>
    void RegisterCommands();
}
