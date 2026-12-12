#include <gtest/gtest.h>

#include <crosshair/crosshair.h>
#include <crosshair/share_code.h>

TEST(CrosshairSize, ResolvesNamesInAnyCase)
{
    EXPECT_EQ(crosshair::SizeIndex("auto"), crosshair::kSizeAuto);
    EXPECT_EQ(crosshair::SizeIndex("small"), 1);
    EXPECT_EQ(crosshair::SizeIndex("MEDIUM"), 2);
    EXPECT_EQ(crosshair::SizeIndex("Large"), 3);
    EXPECT_EQ(crosshair::SizeIndex("extra_small"), 4);
}

TEST(CrosshairSize, ResolvesNumbersTheWayTheStockClientDoes)
{
    EXPECT_EQ(crosshair::SizeIndex("0"), crosshair::kSizeAuto);
    EXPECT_EQ(crosshair::SizeIndex("1"), 1);
    EXPECT_EQ(crosshair::SizeIndex("3"), 3);
    EXPECT_EQ(crosshair::SizeIndex("4"), 4);
}

TEST(CrosshairSize, FallsBackToAutoForAnythingElse)
{
    EXPECT_EQ(crosshair::SizeIndex(nullptr), crosshair::kSizeAuto);
    EXPECT_EQ(crosshair::SizeIndex(""), crosshair::kSizeAuto);
    EXPECT_EQ(crosshair::SizeIndex("huge"), crosshair::kSizeAuto);
    EXPECT_EQ(crosshair::SizeIndex("7"), crosshair::kSizeAuto);
    EXPECT_EQ(crosshair::SizeIndex("smaller"), crosshair::kSizeAuto);
}

TEST(CrosshairSize, AutoPicksTheBaseFromTheScreenWidth)
{
    EXPECT_EQ(crosshair::ScaleBase(crosshair::kSizeAuto, 1920), 640);
    EXPECT_EQ(crosshair::ScaleBase(crosshair::kSizeAuto, 1024), 640);
    EXPECT_EQ(crosshair::ScaleBase(crosshair::kSizeAuto, 800), 800);
    EXPECT_EQ(crosshair::ScaleBase(crosshair::kSizeAuto, 640), 1024);
}

TEST(CrosshairSize, NamedSizesKeepTheirBaseWhateverTheScreen)
{
    EXPECT_EQ(crosshair::ScaleBase(1, 640), 1024);
    EXPECT_EQ(crosshair::ScaleBase(2, 1920), 800);
    EXPECT_EQ(crosshair::ScaleBase(3, 320), 640);
    EXPECT_EQ(crosshair::ScaleBase(4, 1920), 1400);
}

TEST(CrosshairSpread, DecaysFasterWhileWide)
{
    EXPECT_FLOAT_EQ(crosshair::Decay(10.0f, 0.1f), 7.7f);
    EXPECT_FLOAT_EQ(crosshair::Decay(4.0f, 0.1f), 2.48f);
}

TEST(CrosshairSpread, BarGrowsWithTheOpenedGapAndScalesToTheScreen)
{
    EXPECT_EQ(crosshair::BarSize(4.0f, crosshair::kRifleGap), 5);
    EXPECT_EQ(crosshair::BarSize(15.0f, crosshair::kRifleGap), 10);

    EXPECT_FLOAT_EQ(crosshair::ScaledDistance(10.0f, 1920, 640), 30.0f);
    EXPECT_EQ(crosshair::ScaledBarSize(5, 1920, 640), 15);
    EXPECT_EQ(crosshair::ScaledBarSize(5, 640, 640), 5);
}

namespace
{
    constexpr crosshair::Cs2Settings kStaticCross{crosshair::kCs2StyleStaticCross, 5, 0, 1, false, false};

    void ExpectRect(const crosshair::Rect& rect, int left, int top, int right, int bottom)
    {
        EXPECT_EQ(rect.left, left);
        EXPECT_EQ(rect.top, top);
        EXPECT_EQ(rect.right, right);
        EXPECT_EQ(rect.bottom, bottom);
    }
}

TEST(CrosshairCs2, ScalesWithTheScreenHeightWithinLimits)
{
    EXPECT_FLOAT_EQ(crosshair::Cs2Scale(1080), 2.0f);
    EXPECT_FLOAT_EQ(crosshair::Cs2Scale(540), 1.0f);
    EXPECT_FLOAT_EQ(crosshair::Cs2Scale(100), 0.5f);
    EXPECT_FLOAT_EQ(crosshair::Cs2Scale(8640), 8.0f);

    EXPECT_EQ(crosshair::Cs2Pixels(5, 2.0f), 10);
    EXPECT_EQ(crosshair::Cs2Pixels(0, 2.0f), 1);
}

TEST(CrosshairCs2, StaticCrossPlacesFourBarsAroundTheCenter)
{
    crosshair::Cs2Shape shape = crosshair::Cs2BuildShape(kStaticCross, 960, 540, 1080, 0);

    ASSERT_EQ(shape.count, 4);
    ExpectRect(shape.rects[0], 964, 539, 974, 541);
    ExpectRect(shape.rects[1], 946, 539, 956, 541);
    ExpectRect(shape.rects[2], 959, 544, 961, 554);
    ExpectRect(shape.rects[3], 959, 526, 961, 536);
}

TEST(CrosshairCs2, TStyleDropsTheTopBarAndTheDotAddsACenterSquare)
{
    crosshair::Cs2Settings settings = kStaticCross;
    settings.t_style = true;
    settings.dot = true;

    crosshair::Cs2Shape shape = crosshair::Cs2BuildShape(settings, 960, 540, 1080, 0);

    ASSERT_EQ(shape.count, 4);
    ExpectRect(shape.rects[2], 959, 544, 961, 554);
    ExpectRect(shape.rects[3], 959, 539, 961, 541);
}

TEST(CrosshairCs2, SpreadOpensTheGapAndANegativeGapStopsAtTheCenter)
{
    crosshair::Cs2Shape opened = crosshair::Cs2BuildShape(kStaticCross, 960, 540, 1080, 3);
    ExpectRect(opened.rects[0], 970, 539, 980, 541);

    crosshair::Cs2Settings settings = kStaticCross;
    settings.gap = -10;

    crosshair::Cs2Shape closed = crosshair::Cs2BuildShape(settings, 960, 540, 1080, 0);
    ExpectRect(closed.rects[0], 960, 539, 970, 541);
}

TEST(CrosshairCs2, EveryStyleStaysWithinTheRectangleBudget)
{
    for (int style = 0; style < crosshair::kCs2StyleCount; style++)
    {
        crosshair::Cs2Settings settings = kStaticCross;
        settings.style = style;
        settings.dot = true;

        crosshair::Cs2Shape shape = crosshair::Cs2BuildShape(settings, 960, 540, 1080, 0);

        EXPECT_GT(shape.count, 0);
        EXPECT_LE(shape.count, crosshair::kCs2MaxRects);
    }
}

TEST(CrosshairCs2, ShapesFollowTheStyle)
{
    crosshair::Cs2Settings settings = kStaticCross;

    settings.style = crosshair::kCs2StyleDot;
    crosshair::Cs2Shape dot = crosshair::Cs2BuildShape(settings, 960, 540, 1080, 0);
    ASSERT_EQ(dot.count, 1);
    ExpectRect(dot.rects[0], 959, 539, 961, 541);

    settings.style = crosshair::kCs2StyleStaticCircle;
    EXPECT_EQ(crosshair::Cs2BuildShape(settings, 960, 540, 1080, 0).count, crosshair::kCs2CircleSegments);

    settings.style = crosshair::kCs2StyleBox;
    crosshair::Cs2Shape box = crosshair::Cs2BuildShape(settings, 960, 540, 1080, 0);
    ASSERT_EQ(box.count, 4);
    ExpectRect(box.rects[0], 946, 526, 974, 528);

    settings.style = crosshair::kCs2StyleStaticCorners;
    EXPECT_EQ(crosshair::Cs2BuildShape(settings, 960, 540, 1080, 0).count, 8);
}

TEST(CrosshairCs2, OnlyDynamicStylesSpread)
{
    EXPECT_TRUE(crosshair::Cs2SpreadsWithMovement(crosshair::kCs2StyleDynamicCross));
    EXPECT_TRUE(crosshair::Cs2SpreadsWithMovement(crosshair::kCs2StyleDynamicCorners));
    EXPECT_FALSE(crosshair::Cs2SpreadsWithMovement(crosshair::kCs2StyleShotsOnly));
    EXPECT_FALSE(crosshair::Cs2SpreadsWithMovement(crosshair::kCs2StyleStaticCross));

    EXPECT_TRUE(crosshair::Cs2SpreadsWithShots(crosshair::kCs2StyleShotsOnly));
    EXPECT_TRUE(crosshair::Cs2SpreadsWithShots(crosshair::kCs2StyleClassicDynamic));
    EXPECT_FALSE(crosshair::Cs2SpreadsWithShots(crosshair::kCs2StyleStaticCross));
    EXPECT_FALSE(crosshair::Cs2SpreadsWithShots(crosshair::kCs2StyleBox));
}

TEST(CrosshairShareCode, ReadsACs2Code)
{
    crosshair::ShareCodeCrosshair decoded{};

    ASSERT_TRUE(crosshair::DecodeShareCode("  CS8d8FMhLCSA3hqZvmuNAOdCTDtQ8wu2DKRWzSw4uCEuuT\n", decoded));

    EXPECT_EQ(decoded.settings.style, crosshair::kCs2StyleStaticCross);
    EXPECT_FLOAT_EQ(decoded.settings.length, 3.0f);
    EXPECT_FLOAT_EQ(decoded.settings.gap, -1.5f);
    EXPECT_FLOAT_EQ(decoded.settings.thickness, 1.0f);
    EXPECT_TRUE(decoded.settings.dot);
    EXPECT_TRUE(decoded.settings.t_style);
    EXPECT_TRUE(decoded.outline);
    EXPECT_EQ(decoded.red, 12);
    EXPECT_EQ(decoded.green, 200);
    EXPECT_EQ(decoded.blue, 255);
    EXPECT_EQ(decoded.alpha, 180);
}

TEST(CrosshairShareCode, ReadsACsgoCodeWithItsFractions)
{
    crosshair::ShareCodeCrosshair decoded{};

    ASSERT_TRUE(crosshair::DecodeShareCode("CSGO-FURqE-Hpqk6-GO9xx-MzpuY-OvpcG", decoded));

    EXPECT_EQ(decoded.settings.style, crosshair::kCs2StyleStaticCross);
    EXPECT_FLOAT_EQ(decoded.settings.length, 2.5f);
    EXPECT_FLOAT_EQ(decoded.settings.gap, -2.5f);
    EXPECT_FLOAT_EQ(decoded.settings.thickness, 0.5f);
    EXPECT_TRUE(decoded.settings.dot);
    EXPECT_FALSE(decoded.settings.t_style);
    EXPECT_TRUE(decoded.outline);
    EXPECT_EQ(decoded.red, 10);
    EXPECT_EQ(decoded.green, 20);
    EXPECT_EQ(decoded.blue, 30);
    EXPECT_EQ(decoded.alpha, 200);
}

TEST(CrosshairShareCode, IgnoresTheAlphaACsgoCodeHasSwitchedOff)
{
    crosshair::ShareCodeCrosshair decoded{};

    ASSERT_TRUE(crosshair::DecodeShareCode("CSGO-O4Jsi-V36wY-rTMGK-9w7qF-jQ8WB", decoded));

    EXPECT_EQ(decoded.settings.style, crosshair::kCs2StyleClassicDynamic);
    EXPECT_FLOAT_EQ(decoded.settings.length, 7.4f);
    EXPECT_FLOAT_EQ(decoded.settings.gap, 1.0f);
    EXPECT_FLOAT_EQ(decoded.settings.thickness, 4.1f);
    EXPECT_TRUE(decoded.settings.t_style);
    EXPECT_FALSE(decoded.outline);
    EXPECT_EQ(decoded.red, 50);
    EXPECT_EQ(decoded.green, 250);
    EXPECT_EQ(decoded.blue, 84);
    EXPECT_EQ(decoded.alpha, 255);
}

TEST(CrosshairShareCode, ReadsAPixelCsgoCode)
{
    crosshair::ShareCodeCrosshair decoded{};

    ASSERT_TRUE(crosshair::DecodeShareCode("CSGO-2eDzn-9deeW-OeW45-7Tt4i-RrdcP", decoded));

    EXPECT_EQ(decoded.settings.style, crosshair::kCs2StyleBox);
    EXPECT_FLOAT_EQ(decoded.settings.length, 4.5f);
    EXPECT_FLOAT_EQ(decoded.settings.gap, 0.5f);
    EXPECT_FLOAT_EQ(decoded.settings.thickness, 1.5f);
    EXPECT_FALSE(decoded.settings.dot);
    EXPECT_TRUE(decoded.settings.t_style);
    EXPECT_TRUE(decoded.outline);
    EXPECT_EQ(decoded.alpha, 250);
}

TEST(CrosshairShareCode, KeepsThePixelSizeOfACs2Code)
{
    crosshair::ShareCodeCrosshair decoded{};

    ASSERT_TRUE(crosshair::DecodeShareCode("CSQzr8Fszf5zoevoF8equwbHFLBKBdEtLpYDQonBB6zeGG", decoded));

    crosshair::Cs2Shape shape = crosshair::Cs2BuildShape(decoded.settings, 100, 100, 1080, 0);

    ASSERT_EQ(shape.count, 4);
    EXPECT_EQ(shape.rects[0].left, 101);
    EXPECT_EQ(shape.rects[0].right, 103);
    EXPECT_EQ(shape.rects[0].bottom - shape.rects[0].top, 2);
    EXPECT_FALSE(decoded.outline);
    EXPECT_EQ(decoded.red, 0);
    EXPECT_EQ(decoded.green, 255);
    EXPECT_EQ(decoded.blue, 255);
}

TEST(CrosshairShareCode, RejectsWhatIsNotACode)
{
    crosshair::ShareCodeCrosshair decoded{};
    decoded.red = 7;

    EXPECT_FALSE(crosshair::DecodeShareCode("", decoded));
    EXPECT_FALSE(crosshair::DecodeShareCode("CSGO-FURqE-Hpqk6-GO9xx-MzpuY", decoded));
    EXPECT_FALSE(crosshair::DecodeShareCode("CSGO-FURqE-Hpqk6-GO9xx-MzpuY-OvpcH", decoded));
    EXPECT_FALSE(crosshair::DecodeShareCode("CSGO-FURqE-Hpqk6-GO9xx-MzpuY-Ovp1G", decoded));
    EXPECT_FALSE(crosshair::DecodeShareCode("CS8d8FMhLCSA3hqZvmuNAOdCTDtQ8wu2DKRWzSw4uCEuuU", decoded));
    EXPECT_FALSE(crosshair::DecodeShareCode("CS99999999999999999999999999999999999999999999", decoded));
    EXPECT_EQ(decoded.red, 7);
}

TEST(CrosshairCs2, DrawsHalfUnitsOfACsgoCode)
{
    crosshair::Cs2Settings settings{crosshair::kCs2StyleStaticCross, 2.5f, -2.0f, 0.5f, false, false};
    crosshair::Cs2Shape shape = crosshair::Cs2BuildShape(settings, 100, 100, 1080, 0);

    ASSERT_EQ(shape.count, 4);
    EXPECT_EQ(shape.rects[0].right - shape.rects[0].left, 5);
    EXPECT_EQ(shape.rects[0].bottom - shape.rects[0].top, 1);
}
