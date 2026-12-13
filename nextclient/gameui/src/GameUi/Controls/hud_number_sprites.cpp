#include "GameUi/Controls/hud_number_sprites.h"

#include <algorithm>
#include <bitset>
#include <charconv>
#include <cstring>
#include <limits>
#include <utility>

#include <tier1/characterset.h>
#include <tier1/utlbuffer.h>

#include <goldsrc/format/sprite.h>
#include <goldsrc/format/sprite_texture_format.h>

namespace hud_preview
{
    namespace
    {
        constexpr std::string_view kNumberPrefix = "number_";
        constexpr int kPaletteEntries = 256;
        constexpr int kPaletteBytes = kPaletteEntries * 3;
        constexpr int kMaxAtlasDimension = 2048;
        constexpr std::size_t kPaletteSizeOffset = sizeof(goldsrc::dsprite_t);
        constexpr std::size_t kPaletteOffset = kPaletteSizeOffset + sizeof(std::uint16_t);
        constexpr std::size_t kFrameTypeOffset = kPaletteOffset + kPaletteBytes;
        constexpr std::size_t kFrameOffset = kFrameTypeOffset + sizeof(goldsrc::dspriteframetype_t);
        constexpr std::size_t kPixelOffset = kFrameOffset + sizeof(goldsrc::dspriteframe_t);
        constexpr int kSpriteFieldCount = 7;
        constexpr int kSpriteTokenSize = 256;

        using SpriteToken_t = std::array<char, kSpriteTokenSize>;

        bool ReadInt(std::string_view text, int& value)
        {
            if (text.starts_with('+'))
            {
                text.remove_prefix(1);
            }
            std::from_chars_result result = std::from_chars(text.data(), text.data() + text.size(), value);
            return result.ec == std::errc{} && result.ptr == text.data() + text.size();
        }
    } // namespace

    std::optional<NumberRegions_t> FindNumberRegions(std::string_view manifest, int resolution, std::span<const std::string_view> samples)
    {
        if (manifest.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        {
            return std::nullopt;
        }

        std::bitset<kDigitCount> missing;
        for (std::string_view sample : samples)
        {
            for (char ch : sample)
            {
                if (ch >= '0' && ch <= '9')
                {
                    missing.set(ch - '0');
                }
            }
        }

        NumberRegions_t regions;
        if (missing.none())
        {
            return regions;
        }

        CUtlBuffer buffer(manifest.data(), static_cast<int>(manifest.size()), CUtlBuffer::TEXT_BUFFER | CUtlBuffer::READ_ONLY);
        characterset_t breaks{};
        SpriteToken_t count{};
        int num_sprites = 0;
        if (buffer.ParseToken(&breaks, count.data(), kSpriteTokenSize) <= 0 || !ReadInt(count.data(), num_sprites))
        {
            return std::nullopt;
        }

        for (int i = 0; i < num_sprites; ++i)
        {
            std::array<SpriteToken_t, kSpriteFieldCount> fields;
            for (SpriteToken_t& field : fields)
            {
                int length = buffer.ParseToken(&breaks, field.data(), kSpriteTokenSize);
                if (length < 0 || length == kSpriteTokenSize)
                {
                    return std::nullopt;
                }
            }

            std::string_view name = fields[0].data();
            int record_resolution = 0;
            if (!ReadInt(fields[1].data(), record_resolution) || record_resolution != resolution || !name.starts_with(kNumberPrefix) ||
                name.size() != kNumberPrefix.size() + 1)
            {
                continue;
            }

            int digit = name.back() - '0';
            if (digit < 0 || digit >= kDigitCount || !missing.test(digit))
            {
                continue;
            }

            SpriteRegion region;
            if (ReadInt(fields[3].data(), region.x) && ReadInt(fields[4].data(), region.y) && ReadInt(fields[5].data(), region.wide) &&
                ReadInt(fields[6].data(), region.tall))
            {
                region.atlas = fields[2].data();
                if (region.atlas.empty())
                {
                    continue;
                }
                regions[digit] = std::move(region);
                missing.reset(digit);
                if (missing.none())
                {
                    return regions;
                }
            }
        }

        return std::nullopt;
    }

    std::optional<NumberSprite> DecodeNumberSprite(std::span<const std::uint8_t> file, const SpriteRegion& region)
    {
        if (file.size() < kPixelOffset)
        {
            return std::nullopt;
        }

        goldsrc::dsprite_t header;
        std::uint16_t palette_size;
        int frame_type;
        goldsrc::dspriteframe_t frame;
        std::memcpy(&header, file.data(), sizeof(header));
        std::memcpy(&palette_size, file.data() + kPaletteSizeOffset, sizeof(palette_size));
        std::memcpy(&frame_type, file.data() + kFrameTypeOffset, sizeof(frame_type));
        std::memcpy(&frame, file.data() + kFrameOffset, sizeof(frame));

        if (header.ident != goldsrc::IDSPRITEHEADER || header.version != goldsrc::SPRITE_VERSION || header.numframes < 1 ||
            header.texFormat < goldsrc::SPR_NORMAL || header.texFormat > goldsrc::SPR_ALPHTEST || palette_size != kPaletteEntries)
        {
            return std::nullopt;
        }

        if (frame_type != goldsrc::SPR_SINGLE || frame.width <= 0 || frame.width > kMaxAtlasDimension || frame.height <= 0 ||
            frame.height > kMaxAtlasDimension)
        {
            return std::nullopt;
        }

        std::size_t frame_bytes = static_cast<std::size_t>(frame.width) * frame.height;
        if (file.size() - kPixelOffset < frame_bytes)
        {
            return std::nullopt;
        }

        if (region.x < 0 || region.y < 0 || region.wide <= 0 || region.tall <= 0 || region.x > frame.width - region.wide ||
            region.y > frame.height - region.tall)
        {
            return std::nullopt;
        }

        std::size_t output_bytes = static_cast<std::size_t>(region.wide) * region.tall * 4;
        NumberSprite output;
        output.rgba.resize(output_bytes);
        output.mask.assign(output_bytes, 255);
        const std::uint8_t* palette = file.data() + kPaletteOffset;
        const std::uint8_t* pixels = file.data() + kPixelOffset;
        for (int y = 0; y < region.tall; ++y)
        {
            for (int x = 0; x < region.wide; ++x)
            {
                int index = pixels[(region.y + y) * frame.width + region.x + x];
                const std::uint8_t* rgb = palette + (header.texFormat == goldsrc::SPR_INDEXALPHA ? kPaletteEntries - 1 : index) * 3;
                std::size_t offset = (static_cast<std::size_t>(y) * region.wide + x) * 4;
                int alpha = 255;
                if (header.texFormat == goldsrc::SPR_INDEXALPHA)
                {
                    alpha = index;
                }
                else if (header.texFormat == goldsrc::SPR_ALPHTEST && index == kPaletteEntries - 1)
                {
                    alpha = 0;
                }

                std::copy_n(rgb, 3, output.rgba.data() + offset);
                output.rgba[offset + 3] = static_cast<std::uint8_t>(alpha);
                output.mask[offset + 3] =
                    header.texFormat <= goldsrc::SPR_ADDITIVE ? std::max({rgb[0], rgb[1], rgb[2]}) : static_cast<std::uint8_t>(alpha);
            }
        }
        return output;
    }
} // namespace hud_preview
