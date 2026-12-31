#pragma once

#include <array>
#include <optional>
#include <string>

#include <settings_code/settings_code.h>

namespace settings_share
{
    class RadarSettings;

    class RadarPreview
    {
    private:
        std::array<std::optional<std::string>, settings_code::kFieldCount> originals_;

    public:
        void Set(settings_code::FieldId field, float value);
        void Confirm(settings_code::FieldId field, RadarSettings* settings);
        void Restore();
    };
} // namespace settings_share
