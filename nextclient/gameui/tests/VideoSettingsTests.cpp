#include <gtest/gtest.h>
#include <next_launcher/video_settings.h>

#include "next_launcher/CommandLine.h"

TEST(VideoSettingsTest, EngineDefaultPreservesExternalLaunchFlags)
{
    CCommandLine source;
    source.CreateCmdLine("cstrike.exe -nomsaa -nofbo -windowed -w 1280");
    CCommandLine session;

    video_settings::PrepareEngineCommandLine(session, source, -1);

    EXPECT_STREQ(session.GetCmdLine(), "cstrike.exe -nomsaa -nofbo -windowed -w 1280");
    EXPECT_STREQ(source.GetCmdLine(), "cstrike.exe -nomsaa -nofbo -windowed -w 1280");
}

TEST(VideoSettingsTest, DisabledMsaaAppliesOnlyToEngineSession)
{
    CCommandLine source;
    source.CreateCmdLine("cstrike.exe -windowed -w 1280");
    CCommandLine session;

    video_settings::PrepareEngineCommandLine(session, source, 0);

    ASSERT_NE(session.CheckParm("-nomsaa"), nullptr);
    EXPECT_STREQ(source.GetCmdLine(), "cstrike.exe -windowed -w 1280");
}

TEST(VideoSettingsTest, FourSamplesOverridesConflictingExternalFlags)
{
    CCommandLine source;
    source.CreateCmdLine("cstrike.exe -nomsaa -nofbo -windowed -w 1280");
    CCommandLine session;

    video_settings::PrepareEngineCommandLine(session, source, 4);

    EXPECT_EQ(session.CheckParm("-nomsaa"), nullptr);
    EXPECT_EQ(session.CheckParm("-nofbo"), nullptr);
    EXPECT_NE(session.CheckParm("-windowed"), nullptr);
    EXPECT_NE(session.CheckParm("-w 1280"), nullptr);
    EXPECT_STREQ(source.GetCmdLine(), "cstrike.exe -nomsaa -nofbo -windowed -w 1280");
}

TEST(VideoSettingsTest, ReturningToDefaultRestoresOriginalDisabledMsaa)
{
    CCommandLine source;
    source.CreateCmdLine("cstrike.exe -nomsaa -nofbo");
    CCommandLine session;

    video_settings::PrepareEngineCommandLine(session, source, 4);
    video_settings::PrepareEngineCommandLine(session, source, -1);

    EXPECT_STREQ(session.GetCmdLine(), "cstrike.exe -nomsaa -nofbo");
}

TEST(VideoSettingsTest, ReturningToDefaultDiscardsInjectedDisabledMsaa)
{
    CCommandLine source;
    source.CreateCmdLine("cstrike.exe -windowed");
    CCommandLine session;

    video_settings::PrepareEngineCommandLine(session, source, 0);
    video_settings::PrepareEngineCommandLine(session, source, -1);

    EXPECT_STREQ(session.GetCmdLine(), "cstrike.exe -windowed");
}

TEST(VideoSettingsTest, UnsupportedPersistedSampleCountUsesEngineDefault)
{
    CCommandLine source;
    source.CreateCmdLine("cstrike.exe -nomsaa -nofbo");
    CCommandLine session;

    video_settings::PrepareEngineCommandLine(session, source, 8);

    EXPECT_STREQ(session.GetCmdLine(), "cstrike.exe -nomsaa -nofbo");
    EXPECT_EQ(video_settings::NormalizeMsaaMode(8), -1);
    EXPECT_EQ(video_settings::NormalizeMsaaMode(-2), -1);
}

TEST(VideoSettingsTest, MissingOrInvalidModeUsesTheCurrentEngineMode)
{
    using video_settings::ScreenMode;
    for (int value : {-1, -2, 3})
    {
        ScreenMode stored = video_settings::ReadScreenMode(value);
        EXPECT_EQ(stored, ScreenMode::Automatic);
        EXPECT_EQ(video_settings::ResolveScreenMode(stored, false), ScreenMode::Fullscreen);
        EXPECT_EQ(video_settings::ResolveScreenMode(stored, true), ScreenMode::Windowed);
    }

    for (ScreenMode mode : {ScreenMode::Fullscreen, ScreenMode::Borderless, ScreenMode::Windowed})
    {
        EXPECT_EQ(video_settings::ReadScreenMode(static_cast<int>(mode)), mode);
        EXPECT_EQ(video_settings::ResolveScreenMode(mode, false), mode);
        EXPECT_EQ(video_settings::ResolveScreenMode(mode, true), mode);
    }
}

TEST(VideoSettingsTest, BorderlessUsesWindowedModeAndKeepsTheSelectedResolution)
{
    const char* args = "cstrike.exe -sw -startwindowed -windowed -window -noborder -nofbo -freq 75 -w 1024 -h 768 -fulldump";
    CCommandLine source;
    source.CreateCmdLine(args);
    CCommandLine session;

    video_settings::PrepareEngineCommandLine(session, source, 0, video_settings::ScreenMode::Borderless);

    EXPECT_NE(session.CheckParm("-windowed"), nullptr);
    EXPECT_NE(session.CheckParm("-noborder"), nullptr);
    EXPECT_NE(session.CheckParm("-nofbo"), nullptr);
    EXPECT_NE(session.CheckParm("-w 1024 -h 768"), nullptr);
    EXPECT_NE(session.CheckParm("-fulldump"), nullptr);
    EXPECT_NE(session.CheckParm("-nomsaa"), nullptr);
    EXPECT_EQ(session.FindParameterValue("-freq"), "75");
    for (const char* flag : {"-sw", "-startwindowed", "-window", "-fullscreen", "-stretchaspect"})
    {
        EXPECT_FALSE(session.FindParameterValue(flag).has_value()) << flag;
    }
    EXPECT_STREQ(source.GetCmdLine(), args);
}

TEST(VideoSettingsTest, FramedWindowPreservesSizeAndDiscardsSessionStretch)
{
    CCommandLine source;
    source.CreateCmdLine("cstrike.exe -fullscreen -full -noborder -w 1024 -h 768");
    CCommandLine session;
    video_settings::PrepareEngineCommandLine(session, source, 4, video_settings::ScreenMode::Borderless);

    video_settings::PrepareEngineCommandLine(session, source, 4, video_settings::ScreenMode::Windowed);

    EXPECT_NE(session.CheckParm("-windowed"), nullptr);
    EXPECT_NE(session.CheckParm("-w 1024 -h 768"), nullptr);
    EXPECT_EQ(session.CheckParm("-full"), nullptr);
    EXPECT_EQ(session.CheckParm("-noborder"), nullptr);
    EXPECT_EQ(session.CheckParm("-stretchaspect"), nullptr);
}

TEST(VideoSettingsTest, OnlyBorderlessRequestsNormalWindowStacking)
{
    CCommandLine source;
    source.CreateCmdLine("cstrike.exe");
    CCommandLine session;

    video_settings::PrepareEngineCommandLine(session, source, -1, video_settings::ScreenMode::Borderless);
    EXPECT_NE(session.CheckParm("-noontop"), nullptr);
    EXPECT_STREQ(source.GetCmdLine(), "cstrike.exe");

    for (auto mode : {video_settings::ScreenMode::Fullscreen, video_settings::ScreenMode::Windowed, video_settings::ScreenMode::Automatic})
    {
        video_settings::PrepareEngineCommandLine(session, source, -1, mode);
        EXPECT_EQ(session.CheckParm("-noontop"), nullptr);
    }
}

TEST(VideoSettingsTest, OrdinaryFullscreenKeepsAspectAndRefreshPreferences)
{
    CCommandLine source;
    source.CreateCmdLine("cstrike.exe -windowed -freq 75 -nofbo -stretchaspect");
    CCommandLine session;

    video_settings::PrepareEngineCommandLine(session, source, -1, video_settings::ScreenMode::Fullscreen);

    EXPECT_NE(session.CheckParm("-fullscreen"), nullptr);
    EXPECT_EQ(session.CheckParm("-windowed"), nullptr);
    EXPECT_NE(session.CheckParm("-freq 75"), nullptr);
    EXPECT_NE(session.CheckParm("-nofbo"), nullptr);
    EXPECT_NE(session.CheckParm("-stretchaspect"), nullptr);
}

TEST(VideoSettingsTest, RelaunchSeparatesSavedStretchFromExternalParameters)
{
    CCommandLine source;
    CCommandLine session;
    source.CreateCmdLine("cstrike.exe");

    video_settings::PrepareEngineCommandLine(session, source, -1, video_settings::ScreenMode::Fullscreen, true);
    EXPECT_NE(session.CheckParm("-stretchaspect"), nullptr);
    EXPECT_STREQ(source.GetCmdLine(), "cstrike.exe");

    video_settings::PrepareEngineCommandLine(session, source, -1, video_settings::ScreenMode::Fullscreen, false);
    EXPECT_EQ(session.CheckParm("-stretchaspect"), nullptr);

    source.CreateCmdLine("cstrike.exe -stretchaspect");
    video_settings::PrepareEngineCommandLine(session, source, -1, video_settings::ScreenMode::Borderless, false);
    video_settings::PrepareEngineCommandLine(session, source, -1, video_settings::ScreenMode::Fullscreen, false);
    EXPECT_NE(session.CheckParm("-stretchaspect"), nullptr);
    EXPECT_STREQ(source.GetCmdLine(), "cstrike.exe -stretchaspect");
}

TEST(VideoSettingsTest, BorderlessRemovesConflictingOptionsSeparatedByTabs)
{
    const char* args = "cstrike.exe\t-windowed\t-fullscreen\t-w 800 -h 600\t-fulldump\t-noborder";
    CCommandLine source;
    CCommandLine session;

    source.CreateCmdLine(args);
    video_settings::PrepareEngineCommandLine(session, source, -1, video_settings::ScreenMode::Borderless);

    EXPECT_EQ(session.CheckParm("-fullscreen"), nullptr);
    EXPECT_NE(session.CheckParm("-w 800 -h 600"), nullptr);
    EXPECT_NE(session.CheckParm("-fulldump"), nullptr);
    EXPECT_STREQ(session.GetCmdLine(), "cstrike.exe\t-w 800 -h 600\t-fulldump -windowed -noborder -noontop");
    EXPECT_STREQ(source.GetCmdLine(), args);
}

TEST(VideoSettingsTest, BorderlessKeepsSwitchNamesInsideQuotedArguments)
{
    const char* args = "cstrike.exe +name \"Team -windowed Player\t-nofbo Squad\"\t-windowed\t-w 800";
    CCommandLine source;
    CCommandLine session;
    source.CreateCmdLine(args);

    video_settings::PrepareEngineCommandLine(session, source, -1, video_settings::ScreenMode::Borderless);

    EXPECT_STREQ(
        session.GetCmdLine(),
        "cstrike.exe +name \"Team -windowed Player\t-nofbo Squad\"\t-w 800 -windowed -noborder -noontop"
    );
    EXPECT_STREQ(source.GetCmdLine(), args);
}

TEST(VideoSettingsTest, RemoveParmConsumesCompleteValuesUpToNextSwitchOrCommand)
{
    CCommandLine command;
    command.CreateCmdLine("cstrike.exe -game my-mod\t\"-other +name\" +connect test-server -game a+b -w 800");

    command.RemoveParm("-game");

    EXPECT_STREQ(command.GetCmdLine(), "cstrike.exe +connect test-server -w 800");
}

TEST(VideoSettingsTest, EscapedQuoteKeepsSwitchNameInsideArgument)
{
    CCommandLine command;
    command.CreateCmdLine(R"(cstrike.exe +name "Team \"Blue -windowed Squad\"" -windowed -w 800)");

    command.RemoveParm("-windowed");

    const char expected[] = R"(cstrike.exe +name "Team \"Blue -windowed Squad\"" -w 800)";
    EXPECT_STREQ(command.GetCmdLine(), expected);
}

TEST(VideoSettingsTest, FindsAndRemovesQuotedSwitchesWithoutMatchingPlayerNames)
{
    CCommandLine command;
    command.CreateCmdLine(R"("D:\Game Folder\cstrike.exe" +name "Player -hijack" "-game" "cstrike" "-noupdate" "+connect" play-game.example:27017 "-windowed")");

    EXPECT_FALSE(command.FindParameterValue("-hijack"));
    EXPECT_EQ(command.FindParameterValue("+name"), "Player -hijack");
    EXPECT_EQ(command.FindParameterValue("-game"), "cstrike");
    EXPECT_EQ(command.FindParameterValue("-noupdate"), "");
    EXPECT_EQ(command.FindParameterValue("+connect"), "play-game.example:27017");

    command.RemoveParm("-game");
    command.RemoveParm("+connect");
    const char expected[] = R"("D:\Game Folder\cstrike.exe" +name "Player -hijack" "-noupdate" "-windowed")";
    EXPECT_STREQ(command.GetCmdLine(), expected);

    command.CreateCmdLine(R"(cstrike.exe "-hijack")");
    EXPECT_TRUE(command.FindParameterValue("-hijack"));
}
