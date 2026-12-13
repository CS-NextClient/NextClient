#pragma once

#include <optional>
#include <string_view>

#include <ncl_math/color.h>

namespace hud
{
    enum class BlendMode
    {
        Additive,
        Alpha,
    };

    BlendMode BlendModeFromValue(float value);
    int ScaleIntensity(int strength, int brightness);
    ncl_math::Color TintAdditiveSprite(ncl_math::Color color, ncl_math::Color stock_color);
    std::optional<ncl_math::Color> ParseColor(std::string_view value);
    ncl_math::Color DefaultColor();
    ncl_math::Color ColorFromValue(std::string_view value);
} // namespace hud
