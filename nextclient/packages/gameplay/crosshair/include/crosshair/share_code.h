#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include "crosshair.h"

// Crosshair share codes of CS:GO ("CSGO-" and five groups of five) and CS2 ("CS" and 44
// characters), read into the settings of the CS2 crosshair mode. The byte layouts follow
// csgo-sharecode (MIT, github.com/akiver/csgo-sharecode).
namespace crosshair
{
    inline constexpr char kShareCodeDictionary[] = "ABCDEFGHJKLMNOPQRSTUVWXYZabcdefhijkmnopqrstuvwxyz23456789";
    inline constexpr int kShareCodeBase = 57;

    inline constexpr int kLegacyShareCodeChars = 25;
    inline constexpr int kLegacyShareCodeBytes = 18;
    inline constexpr int kCs2ShareCodeChars = 44;
    inline constexpr int kCs2ShareCodeBytes = 32;

    // What a share code holds of the crosshair this client draws.
    struct ShareCodeCrosshair
    {
        Cs2Settings settings;
        int red;
        int green;
        int blue;
        int alpha;
        bool outline;
    };

    // The characters of a code as big-endian bytes, the last character the most
    // significant digit; false for a character outside the dictionary or a value that does
    // not fit.
    inline bool ShareCodeBytes(std::string_view chars, uint8_t* bytes, int byte_count)
    {
        std::fill(bytes, bytes + byte_count, static_cast<uint8_t>(0));

        for (size_t i = chars.size(); i > 0; i--)
        {
            const char* found = std::strchr(kShareCodeDictionary, chars[i - 1]);

            if (chars[i - 1] == '\0' || found == nullptr)
                return false;

            int carry = static_cast<int>(found - kShareCodeDictionary);

            for (int b = byte_count - 1; b >= 0; b--)
            {
                int value = bytes[b] * kShareCodeBase + carry;

                bytes[b] = static_cast<uint8_t>(value & 0xff);
                carry = value >> 8;
            }

            if (carry != 0)
                return false;
        }

        return true;
    }

    inline bool ShareCodeChecksumMatches(const uint8_t* bytes, int byte_count)
    {
        int sum = 0;

        for (int i = 1; i < byte_count; i++)
        {
            sum += bytes[i];
        }

        return bytes[0] == (sum & 0xff);
    }

    // Pixel codes hold lengths in pixels of the screen they were made on, the gap measured
    // from the center; the CS2 mode counts units of kCs2PixelsPerUnit pixels on a screen
    // kCs2ReferenceTall tall, its gap from kCs2BaseGap.
    inline void ShareCodePixelsToUnits(Cs2Settings& settings, int screen_tall)
    {
        float units = 1.0f / kCs2PixelsPerUnit;

        if (screen_tall > 0)
        {
            units *= static_cast<float>(kCs2ReferenceTall) / static_cast<float>(screen_tall);
        }

        settings.length *= units;
        settings.thickness *= units;
        settings.gap = settings.gap * units - static_cast<float>(kCs2BaseGap);
    }

    // Style numbers of a first-version CS:GO code in the styles of the CS2 mode: default,
    // default static, classic, classic dynamic, classic static, legacy.
    inline int LegacyShareCodeStyle(int style)
    {
        switch (style)
        {
            case 0:
            case 3:
                return kCs2StyleDynamicCross;
            case 2:
                return kCs2StyleClassicDynamic;
            case 5:
                return kCs2StyleShotsOnly;
            default:
                return kCs2StyleStaticCross;
        }
    }

    inline bool DecodeLegacyShareCode(const uint8_t* bytes, ShareCodeCrosshair& out)
    {
        // CS:GO's palette; its sixth entry is the custom color the code carries.
        static constexpr int kPalette[5][3] = {{255, 0, 0}, {0, 255, 0}, {255, 255, 0}, {0, 0, 255}, {0, 255, 255}};

        auto int8 = [](uint8_t value) { return static_cast<int>(static_cast<int8_t>(value)); };

        if (bytes[1] == 1)
        {
            const int flags = bytes[13] >> 4;
            const int color = bytes[10] & 7;

            out.settings.style = LegacyShareCodeStyle((bytes[13] & 0xf) >> 1);
            out.settings.gap = static_cast<float>(int8(bytes[2])) / 10.0f;
            out.settings.thickness = static_cast<float>(bytes[12]) / 10.0f;
            out.settings.length = static_cast<float>(bytes[14]) / 10.0f;
            out.settings.dot = (flags & 1) != 0;
            out.settings.t_style = (flags & 8) != 0;
            out.outline = (bytes[10] & 8) != 0;
            out.alpha = (flags & 4) != 0 ? bytes[7] : 255;

            if (color < 5)
            {
                out.red = kPalette[color][0];
                out.green = kPalette[color][1];
                out.blue = kPalette[color][2];
            }
            else
            {
                out.red = bytes[4];
                out.green = bytes[5];
                out.blue = bytes[6];
            }

            return true;
        }

        if (bytes[1] == 3 || bytes[1] == 4)
        {
            const uint32_t bits = static_cast<uint32_t>(bytes[10]) | static_cast<uint32_t>(bytes[11]) << 8 |
                                  static_cast<uint32_t>(bytes[12]) << 16 | static_cast<uint32_t>(bytes[13]) << 24;

            out.settings.style = bytes[2] & 0xf;
            out.settings.dot = (bytes[2] & 0x40) != 0;
            out.settings.t_style = (bytes[2] & 0x80) != 0;
            out.red = bytes[3];
            out.green = bytes[4];
            out.blue = bytes[5];
            out.alpha = bytes[6];
            out.settings.gap = static_cast<float>(bytes[7]);
            out.settings.length = static_cast<float>(bytes[8]);
            out.settings.thickness = static_cast<float>((bits >> 23) & 0x1f);
            out.outline = bytes[1] == 3 ? (bytes[2] & 0x20) != 0 : ((bytes[13] >> 4) & 3) != 0;

            ShareCodePixelsToUnits(out.settings, bytes[14] | bytes[15] << 8);

            return true;
        }

        return false;
    }

    inline bool DecodeCs2ShareCode(const uint8_t* bytes, ShareCodeCrosshair& out)
    {
        if (bytes[1] != 1)
            return false;

        out.settings.style = bytes[4] & 0xf;
        out.settings.dot = (bytes[4] & 0x40) != 0;
        out.settings.t_style = (bytes[4] & 0x80) != 0;
        out.red = bytes[5];
        out.green = bytes[6];
        out.blue = bytes[7];
        out.alpha = bytes[8];
        out.settings.thickness = static_cast<float>(bytes[13]);
        // Codes copied from CS2 keep the gap ahead of the outline mode, the reverse of the
        // csgo-sharecode layout.
        out.settings.gap = static_cast<float>(static_cast<int8_t>(bytes[14]));
        out.outline = bytes[15] != 0;
        out.settings.length = static_cast<float>(bytes[16]);

        ShareCodePixelsToUnits(out.settings, bytes[2] | bytes[3] << 8);

        return true;
    }

    // Reads a pasted code, surrounding whitespace allowed; false when it is neither kind,
    // fails its checksum or is of a version with no known layout.
    inline bool DecodeShareCode(std::string_view code, ShareCodeCrosshair& out)
    {
        auto is_space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };

        while (!code.empty() && is_space(code.front()))
        {
            code.remove_prefix(1);
        }

        while (!code.empty() && is_space(code.back()))
        {
            code.remove_suffix(1);
        }

        ShareCodeCrosshair decoded{};
        bool known = false;

        if (code.substr(0, 4) == "CSGO")
        {
            std::string chars;

            for (char c : code.substr(4))
            {
                if (c != '-')
                {
                    chars.push_back(c);
                }
            }

            uint8_t bytes[kLegacyShareCodeBytes];

            known = chars.size() == static_cast<size_t>(kLegacyShareCodeChars) && ShareCodeBytes(chars, bytes, kLegacyShareCodeBytes) &&
                    ShareCodeChecksumMatches(bytes, kLegacyShareCodeBytes) && DecodeLegacyShareCode(bytes, decoded);
        }
        else if (code.substr(0, 2) == "CS" && code.size() == static_cast<size_t>(kCs2ShareCodeChars) + 2)
        {
            uint8_t bytes[kCs2ShareCodeBytes];

            known = ShareCodeBytes(code.substr(2), bytes, kCs2ShareCodeBytes) && ShareCodeChecksumMatches(bytes, kCs2ShareCodeBytes) &&
                    DecodeCs2ShareCode(bytes, decoded);
        }

        if (!known)
            return false;

        if (decoded.settings.style < 0 || decoded.settings.style >= kCs2StyleCount)
        {
            decoded.settings.style = kCs2StyleStaticCross;
        }

        out = decoded;

        return true;
    }
}
