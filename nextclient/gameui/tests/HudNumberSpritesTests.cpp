#include <cstring>

#include <gtest/gtest.h>

#include <goldsrc/format/sprite.h>
#include <goldsrc/format/sprite_texture_format.h>

#include "GameUi/Controls/hud_number_sprites.h"

namespace
{
    constexpr std::string_view kManifest = R"(10
        number_0 320 low 0 0 12 16 "number_1" 320 "low" 12 0 12 16
        number_3 320 low 36 0 // The stock parser skips this comment.
        12 16
        number_9 320 low 108 0 12 16
        number_0 640 high 0 0 20 25
        number_1 640 high 23 0 20 25
        number_3 640 high 70 0 20 25
        number_9 640 high 216 0 20 25
    )";

    template <class T>
    void Append(std::vector<std::uint8_t>& bytes, const T& value)
    {
        std::size_t offset = bytes.size();
        bytes.resize(offset + sizeof(value));
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    }

    std::vector<std::uint8_t> TestSprite()
    {
        std::vector<std::uint8_t> bytes;
        goldsrc::dsprite_t header{};
        header.ident = goldsrc::IDSPRITEHEADER;
        header.version = goldsrc::SPRITE_VERSION;
        header.texFormat = goldsrc::SPR_ADDITIVE;
        header.numframes = 1;
        Append(bytes, header);
        Append(bytes, std::uint16_t{256});

        std::array<std::uint8_t, 256 * 3> palette{};
        palette[3] = 15;
        palette[4] = 60;
        palette[5] = 24;
        Append(bytes, palette);
        Append(bytes, goldsrc::dspriteframetype_t{goldsrc::SPR_SINGLE});
        Append(bytes, goldsrc::dspriteframe_t{{0, 0}, 2, 2});
        Append(bytes, std::array<std::uint8_t, 4>{0, 1, 0, 0});
        return bytes;
    }
} // namespace

TEST(HudNumberSprites, SelectsTheManifestRegionsForTheHudResolution)
{
    constexpr std::array<std::string_view, 2> samples = {"31", "3|90"};
    std::optional<hud_preview::NumberRegions_t> low = hud_preview::FindNumberRegions(kManifest, 320, samples);
    std::optional<hud_preview::NumberRegions_t> high = hud_preview::FindNumberRegions(kManifest, 640, samples);

    ASSERT_TRUE(low);
    ASSERT_TRUE(high);
    EXPECT_EQ((*low)[3].atlas, "low");
    EXPECT_EQ((*low)[3].x, 36);
    EXPECT_EQ((*low)[3].tall, 16);
    EXPECT_EQ((*high)[3].atlas, "high");
    EXPECT_EQ((*high)[3].x, 70);
    EXPECT_EQ((*high)[3].tall, 25);
    EXPECT_TRUE((*low)[2].atlas.empty());

    constexpr std::array<std::string_view, 1> missing = {"2"};
    EXPECT_FALSE(hud_preview::FindNumberRegions(kManifest, 320, missing));
}

TEST(HudNumberSprites, CropsTheIndexedAtlasAndKeepsItsCoverageForCustomColors)
{
    std::vector<std::uint8_t> bytes = TestSprite();
    hud_preview::SpriteRegion region{"test", 1, 0, 1, 2};
    std::optional<hud_preview::NumberSprite> glyph = hud_preview::DecodeNumberSprite(bytes, region);

    ASSERT_TRUE(glyph);
    EXPECT_EQ(glyph->rgba, (std::vector<std::uint8_t>{15, 60, 24, 255, 0, 0, 0, 255}));
    EXPECT_EQ(glyph->mask, (std::vector<std::uint8_t>{255, 255, 255, 60, 255, 255, 255, 0}));
}

TEST(HudNumberSprites, RejectsRegionsOutsideTheAtlasAndTruncatedPixelData)
{
    std::vector<std::uint8_t> bytes = TestSprite();
    EXPECT_FALSE(hud_preview::DecodeNumberSprite(bytes, {"test", 1, 1, 2, 1}));

    bytes.pop_back();
    EXPECT_FALSE(hud_preview::DecodeNumberSprite(bytes, {"test", 1, 0, 1, 2}));
}
