#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hud_preview
{
    inline constexpr int kDigitCount = 10;

    struct SpriteRegion
    {
        std::string atlas;
        int x{}, y{}, wide{}, tall{};
    };

    struct NumberSprite
    {
        std::vector<std::uint8_t> rgba;
        std::vector<std::uint8_t> mask;
    };

    using NumberRegions_t = std::array<SpriteRegion, kDigitCount>;

    std::optional<NumberRegions_t> FindNumberRegions(std::string_view manifest, int resolution, std::span<const std::string_view> samples);
    std::optional<NumberSprite> DecodeNumberSprite(std::span<const std::uint8_t> file, const SpriteRegion& region);
} // namespace hud_preview
