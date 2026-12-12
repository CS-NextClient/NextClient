#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

// The crosshair the HUD draws and the settings preview mirrors: its shapes, its sizes,
// the dynamic spread of the rifle the preview stands in for, and the arithmetic both draw
// it by.
namespace crosshair
{
    // cl_crosshair_type values
    inline constexpr int kTypeCross = 0;
    inline constexpr int kTypeT = 1;
    inline constexpr int kTypeCircle = 2;
    inline constexpr int kTypeDot = 3;
    inline constexpr int kTypeCount = 4;

    // A cl_crosshair_size value, by the name the cvar takes and the number it takes as
    // well; scale_base is the screen width the bar lengths are authored for, 0 for the
    // width-dependent auto.
    struct Size
    {
        const char* name;
        int scale_base;
    };

    inline constexpr Size kSizes[] = {
        {"auto", 0},
        {"small", 1024},
        {"medium", 800},
        {"large", 640},
        {"extra_small", 1400},
    };

    inline constexpr int kSizeCount = 5;
    inline constexpr int kSizeAuto = 0;

    inline bool SameName(const char* a, const char* b)
    {
        for (; *a != '\0' && *b != '\0'; a++, b++)
        {
            if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b)))
                return false;
        }

        return *a == *b;
    }

    // The index into kSizes of a cvar value, by name or by number; anything else is auto.
    inline int SizeIndex(const char* value)
    {
        if (value == nullptr)
            return kSizeAuto;

        if (std::isdigit(static_cast<unsigned char>(value[0])))
        {
            int index = std::atoi(value);

            return index >= 0 && index < kSizeCount ? index : kSizeAuto;
        }

        for (int i = 0; i < kSizeCount; i++)
        {
            if (SameName(value, kSizes[i].name))
                return i;
        }

        return kSizeAuto;
    }

    // The width the bar lengths of a size are authored for, on a screen of the given width.
    inline int ScaleBase(int size_index, int screen_wide)
    {
        int base = kSizes[size_index].scale_base;

        if (base != 0)
            return base;

        if (screen_wide >= 1024)
            return 640;

        if (screen_wide >= 800)
            return 800;

        return 1024;
    }

    // Dynamic spread of the rifles: the gap at rest, the speed past which running widens
    // it, and by how much.
    inline constexpr int kRifleGap = 4;
    inline constexpr float kRifleRunSpeed = 140.0f;
    inline constexpr float kRunSpread = 1.5f;

    // Closes the gap toward the resting one over a frame, fast while wide and slower near rest.
    inline float Decay(float distance, float frametime)
    {
        return distance - (1.3f * distance + 10.0f) * frametime;
    }

    // Bar length in pixels at the authored width, for a gap that has opened past gap.
    inline int BarSize(float distance, int gap)
    {
        return static_cast<int>((distance - gap) * 0.5f + 5);
    }

    inline float ScaledDistance(float distance, int screen_wide, int scale_base)
    {
        return distance * static_cast<float>(screen_wide) / static_cast<float>(scale_base);
    }

    inline int ScaledBarSize(int bar_size, int screen_wide, int scale_base)
    {
        return screen_wide * bar_size / scale_base;
    }

    // cl_crosshair_mode values
    inline constexpr int kModeClassic = 0;
    inline constexpr int kModeCs2 = 1;
    inline constexpr int kModeCount = 2;

    // cl_crosshairstyle values, for the CS2 mode
    inline constexpr int kCs2StyleDynamicCross = 0;
    inline constexpr int kCs2StyleDynamicCircle = 1;
    inline constexpr int kCs2StyleClassicDynamic = 2;
    inline constexpr int kCs2StyleStaticCircle = 3;
    inline constexpr int kCs2StyleStaticCross = 4;
    inline constexpr int kCs2StyleShotsOnly = 5;
    inline constexpr int kCs2StyleDot = 6;
    inline constexpr int kCs2StyleDynamicCorners = 7;
    inline constexpr int kCs2StyleBox = 8;
    inline constexpr int kCs2StyleStaticCorners = 9;
    inline constexpr int kCs2StyleCount = 10;

    // Lengths of the CS2 mode are authored for a screen this tall, at two pixels a unit.
    inline constexpr int kCs2ReferenceTall = 1080;
    inline constexpr float kCs2PixelsPerUnit = 2.0f;

    // Units between the center and the bars at a zero gap setting.
    inline constexpr int kCs2BaseGap = 2;

    inline constexpr int kCs2CircleSegments = 48;
    inline constexpr int kCs2MaxRects = kCs2CircleSegments + 1;

    // Screen pixels; right and bottom are exclusive.
    struct Rect
    {
        int left;
        int top;
        int right;
        int bottom;
    };

    struct Cs2Settings
    {
        int style;
        float length;
        float gap;
        float thickness;
        bool dot;
        bool t_style;
    };

    struct Cs2Shape
    {
        Rect rects[kCs2MaxRects];
        int count;
    };

    inline bool Cs2SpreadsWithMovement(int style)
    {
        return style == kCs2StyleDynamicCross || style == kCs2StyleDynamicCircle || style == kCs2StyleClassicDynamic ||
               style == kCs2StyleDynamicCorners;
    }

    inline bool Cs2SpreadsWithShots(int style)
    {
        return Cs2SpreadsWithMovement(style) || style == kCs2StyleShotsOnly;
    }

    inline float Cs2Scale(int screen_tall)
    {
        float ratio = static_cast<float>(screen_tall) / static_cast<float>(kCs2ReferenceTall);

        return std::clamp(ratio, 0.25f, 4.0f) * kCs2PixelsPerUnit;
    }

    // A length setting in pixels; never thinner than one.
    inline int Cs2Pixels(float units, float scale)
    {
        return std::max(1, static_cast<int>(std::lround(units * scale)));
    }

    // The rectangles of a CS2 mode crosshair centered on (center_x, center_y), opened by
    // spread units past the gap setting.
    inline Cs2Shape Cs2BuildShape(const Cs2Settings& settings, int center_x, int center_y, int screen_tall, int spread)
    {
        Cs2Shape shape{};

        const float scale = Cs2Scale(screen_tall);
        const float open_units = std::max(0.0f, settings.gap + static_cast<float>(spread + kCs2BaseGap));
        const int gap = static_cast<int>(std::lround(open_units * scale));
        const int length = Cs2Pixels(settings.length, scale);
        const int thickness = Cs2Pixels(settings.thickness, scale);
        const int half = thickness / 2;
        const int radius = gap + length;
        const int x = center_x;
        const int y = center_y;

        auto add = [&shape](int left, int top, int right, int bottom) {
            shape.rects[shape.count] = {left, top, right, bottom};
            shape.count++;
        };

        switch (settings.style)
        {
            case kCs2StyleDynamicCircle:
            case kCs2StyleStaticCircle:
            {
                constexpr float kTau = 6.28318530717958647692f;

                for (int step = 0; step < kCs2CircleSegments; step++)
                {
                    float angle = static_cast<float>(step) * kTau / static_cast<float>(kCs2CircleSegments);
                    int left = x + static_cast<int>(std::lround(std::cos(angle) * static_cast<float>(radius))) - half;
                    int top = y + static_cast<int>(std::lround(std::sin(angle) * static_cast<float>(radius))) - half;

                    add(left, top, left + thickness, top + thickness);
                }

                break;
            }
            case kCs2StyleBox:
            {
                add(x - radius, y - radius, x + radius, y - radius + thickness);
                add(x - radius, y + radius - thickness, x + radius, y + radius);
                add(x - radius, y - radius, x - radius + thickness, y + radius);
                add(x + radius - thickness, y - radius, x + radius, y + radius);

                break;
            }
            case kCs2StyleDynamicCorners:
            case kCs2StyleStaticCorners:
            {
                for (int side_x = -1; side_x <= 1; side_x += 2)
                {
                    for (int side_y = -1; side_y <= 1; side_y += 2)
                    {
                        int left = side_x < 0 ? x - gap - length : x + gap;
                        int top = side_y < 0 ? y - gap - length : y + gap;

                        if (side_y < 0)
                        {
                            add(left, top, left + length, top + thickness);
                        }
                        else
                        {
                            add(left, top + length - thickness, left + length, top + length);
                        }

                        if (side_x < 0)
                        {
                            add(left, top, left + thickness, top + length);
                        }
                        else
                        {
                            add(left + length - thickness, top, left + length, top + length);
                        }
                    }
                }

                break;
            }
            case kCs2StyleDot:
            {
                break;
            }
            default:
            {
                add(x + gap, y - half, x + gap + length, y - half + thickness);
                add(x - gap - length, y - half, x - gap, y - half + thickness);
                add(x - half, y + gap, x - half + thickness, y + gap + length);

                if (!settings.t_style)
                {
                    add(x - half, y - gap - length, x - half + thickness, y - gap);
                }

                break;
            }
        }

        if (settings.dot || settings.style == kCs2StyleDot)
        {
            add(x - half, y - half, x - half + thickness, y - half + thickness);
        }

        return shape;
    }
}
