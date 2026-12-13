#include "hud/hud_color.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>

#include <cvars/cvar_defaults.h>

namespace hud
{
    namespace
    {
        constexpr std::string_view kColorWhitespace = " \t\r\n";
    } // namespace

    BlendMode BlendModeFromValue(float value)
    {
        return value == static_cast<float>(BlendMode::Alpha) ? BlendMode::Alpha : BlendMode::Additive;
    }

    int ScaleIntensity(int strength, int brightness)
    {
        return strength * brightness / 255;
    }

    ncl_math::Color TintAdditiveSprite(ncl_math::Color color, ncl_math::Color stock_color)
    {
        int brightness = ScaleIntensity(color.a, std::max({stock_color.r, stock_color.g, stock_color.b}));
        return {ScaleIntensity(color.r, brightness), ScaleIntensity(color.g, brightness), ScaleIntensity(color.b, brightness)};
    }

    std::optional<ncl_math::Color> ParseColor(std::string_view value)
    {
        std::array<int, 4> channels{};

        for (int& channel : channels)
        {
            std::size_t start = value.find_first_not_of(kColorWhitespace);
            if (start == std::string_view::npos)
            {
                return {};
            }
            value.remove_prefix(start);

            std::size_t end = value.find_first_of(kColorWhitespace);
            std::string_view token = value.substr(0, end);
            std::from_chars_result result = std::from_chars(token.data(), token.data() + token.size(), channel);
            if (result.ec != std::errc{} || result.ptr != token.data() + token.size() || channel < 0 || channel > 255)
            {
                return {};
            }
            value.remove_prefix(token.size());
        }

        if (value.find_first_not_of(kColorWhitespace) != std::string_view::npos)
        {
            return {};
        }
        return ncl_math::Color{channels[0], channels[1], channels[2], channels[3]};
    }

    ncl_math::Color DefaultColor()
    {
        static const ncl_math::Color color = ParseColor(cvars::kHudColor.value).value();
        return color;
    }

    ncl_math::Color ColorFromValue(std::string_view value)
    {
        return ParseColor(value).value_or(DefaultColor());
    }
} // namespace hud
