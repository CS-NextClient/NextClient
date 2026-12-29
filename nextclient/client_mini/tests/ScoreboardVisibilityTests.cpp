#include <gtest/gtest.h>

#include "hud/ScoreboardVisibility.h"

namespace
{
    int g_Searches{};

    bool FindScoreboard()
    {
        ++g_Searches;
        return g_Searches == 1;
    }
} // namespace

TEST(ScoreboardVisibility, SkipsDisabledConsumersAndSharesTheFirstLookupOfEachFrame)
{
    g_Searches = 0;
    hud::ScoreboardVisibility scoreboard = hud::ScoreboardVisibility(FindScoreboard);

    scoreboard.BeginFrame();
    EXPECT_FALSE(scoreboard.CheckVisible(false));
    EXPECT_FALSE(scoreboard.CheckVisible(false));
    EXPECT_EQ(g_Searches, 0);

    scoreboard.BeginFrame();
    EXPECT_FALSE(scoreboard.CheckVisible(false));
    EXPECT_TRUE(scoreboard.CheckVisible(true));
    EXPECT_TRUE(scoreboard.CheckVisible(true));
    EXPECT_FALSE(scoreboard.CheckVisible(false));
    EXPECT_EQ(g_Searches, 1);

    scoreboard.BeginFrame();
    EXPECT_FALSE(scoreboard.CheckVisible(true));
    EXPECT_FALSE(scoreboard.CheckVisible(true));
    EXPECT_EQ(g_Searches, 2);
}
