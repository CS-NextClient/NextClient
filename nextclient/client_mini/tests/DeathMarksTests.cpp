#include <gtest/gtest.h>

#include "hud/radar/layers/players/DeathMarks.h"

TEST(DeathMarks, KeepsRecordedHeight)
{
    DeathMarks deaths;
    deaths.Add(1, {64, 64, 256}, {255, 0, 0}, 10.0f);
    DeathMarks::Visible visible[1];

    ASSERT_EQ(deaths.CollectVisible(visible, 11.0f), 1);
    EXPECT_FLOAT_EQ(visible[0].pos.z, 256.0f);
}

TEST(DeathMarks, ForgetRemovesOnlyDeathsOfTheHiddenPlayer)
{
    DeathMarks deaths;
    deaths.Add(2, {64, 64, 256}, {255, 0, 0}, 10.0f);
    deaths.Add(3, {32, 32, 128}, {0, 255, 0}, 10.0f);
    deaths.Add(2, {48, 48, 64}, {255, 0, 0}, 10.5f);
    deaths.Forget(2);
    DeathMarks::Visible visible[3];

    ASSERT_EQ(deaths.CollectVisible(visible, 11.0f), 1);
    EXPECT_FLOAT_EQ(visible[0].pos.z, 128.0f);
}
