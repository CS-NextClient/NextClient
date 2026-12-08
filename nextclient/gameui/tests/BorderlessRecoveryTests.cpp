#include <filesystem>
#include <fstream>
#include <random>
#include <string>

#include <gtest/gtest.h>

#ifdef _WIN32
#include <Windows.h>
#endif

#include "next_launcher/BorderlessRecovery.h"

namespace
{
    class BorderlessRecoveryTest : public testing::Test
    {
    protected:
        std::filesystem::path path_;

        void SetUp() override
        {
            const testing::TestInfo* test = testing::UnitTest::GetInstance()->current_test_info();
            path_ = std::filesystem::temp_directory_path() /
                    (std::string(test->name()) + "-" + std::to_string(std::random_device{}()) + ".ini");
            std::ofstream(path_) << "screen_mode 1\nborderless_saved_vid_level 1\n";
        }

        void TearDown() override
        {
            std::filesystem::remove(path_);
        }
    };
} // namespace

TEST_F(BorderlessRecoveryTest, FatalFramebufferErrorPersistsWindowedModeAndPreviousDetail)
{
    nitro_utils::FileConfigProvider config(path_.string());
    video_settings::BorderlessRecovery recovery(config);
    ASSERT_TRUE(recovery.SaveWindowedModeForNextLaunch());

    nitro_utils::FileConfigProvider next_launch(path_.string());
    EXPECT_EQ(next_launch.GetValueInt("screen_mode", -1), 2);
    EXPECT_EQ(next_launch.GetValueInt(video_settings::kPendingVideoLevelKey, -1), 1);
}

TEST_F(BorderlessRecoveryTest, InitializedRecoveryClearsAnEarlierDeferredLevel)
{
    nitro_utils::FileConfigProvider config(path_.string());
    ASSERT_TRUE(config.SaveValues("", {{video_settings::kPendingVideoLevelKey, "1"}}));
    video_settings::BorderlessRecovery recovery(config);
    ASSERT_TRUE(recovery.SaveWindowedMode());

    nitro_utils::FileConfigProvider next_launch(path_.string());
    EXPECT_EQ(next_launch.GetValueInt("screen_mode", -1), 2);
    EXPECT_FALSE(next_launch.GetValue("", video_settings::kPendingVideoLevelKey).has_value());
}

TEST_F(BorderlessRecoveryTest, UnknownDetailClearsLegacyPendingValueOnFallback)
{
    std::ofstream(path_) << "screen_mode 1\npending_windowed_vid_level -1\n";
    nitro_utils::FileConfigProvider config(path_.string());
    video_settings::BorderlessRecovery recovery(config);
    EXPECT_FALSE(recovery.is_level_pending());
    EXPECT_EQ(recovery.OnWindowedFrame(0), nullptr);

    ASSERT_TRUE(recovery.SaveWindowedModeForNextLaunch());

    nitro_utils::FileConfigProvider next_launch(path_.string());
    EXPECT_EQ(next_launch.GetValueInt("screen_mode", -1), 2);
    EXPECT_FALSE(next_launch.GetValue("", video_settings::kPendingVideoLevelKey).has_value());
}

TEST_F(BorderlessRecoveryTest, ReadOnlyConfigPreservesTheOriginalModeAndLevel)
{
    std::filesystem::perms permissions = std::filesystem::status(path_).permissions();
    std::filesystem::permissions(path_, std::filesystem::perms::owner_read);
    nitro_utils::FileConfigProvider config(path_.string());
    video_settings::BorderlessRecovery recovery(config);
    EXPECT_FALSE(recovery.SaveWindowedModeForNextLaunch());
    std::filesystem::permissions(path_, permissions);

    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt("screen_mode", -1), 1);
    EXPECT_FALSE(config.GetValue("", video_settings::kPendingVideoLevelKey).has_value());
}

TEST_F(BorderlessRecoveryTest, OnlyTheStockFramebufferErrorDuringModeSetupTriggersRecovery)
{
    nitro_utils::FileConfigProvider config(path_.string());
    video_settings::BorderlessRecovery recovery(config);
    EXPECT_FALSE(recovery.IsFramebufferError("Error initializing Main frame buffer\n"));

    recovery.BeginModeSetup();
    EXPECT_TRUE(recovery.IsFramebufferError("Error initializing Main frame buffer\n"));
    EXPECT_FALSE(recovery.IsFramebufferError("Error initializing Main frame buffer: 50%\n"));

    recovery.FinishModeSetup(false);
    EXPECT_EQ(recovery.get_mode_status(), video_settings::BorderlessRecovery::ModeStatus::Unavailable);
    EXPECT_FALSE(recovery.IsFramebufferError("Error initializing Main frame buffer\n"));

    recovery.BeginModeSetup();
    recovery.FinishModeSetup(true);
    EXPECT_EQ(recovery.get_mode_status(), video_settings::BorderlessRecovery::ModeStatus::DesktopFullscreen);
}

TEST_F(BorderlessRecoveryTest, StartupCommandsWaitForBorderlessMode)
{
    nitro_utils::FileConfigProvider config(path_.string());
    video_settings::BorderlessRecovery recovery(config);
    EXPECT_FALSE(recovery.IsStartupVideoReady(video_settings::ScreenMode::Borderless, false));

    recovery.BeginModeSetup();
    recovery.FinishModeSetup(false);
    EXPECT_FALSE(recovery.IsStartupVideoReady(video_settings::ScreenMode::Borderless, false));

    recovery.BeginModeSetup();
    recovery.FinishModeSetup(true);
    EXPECT_TRUE(recovery.IsStartupVideoReady(video_settings::ScreenMode::Borderless, false));
}

TEST_F(BorderlessRecoveryTest, RestartsOnlyOnceAfterTheEngineAppliesTheSavedLevel)
{
    nitro_utils::FileConfigProvider config(path_.string());
    video_settings::BorderlessRecovery recovery(config);
    ASSERT_TRUE(recovery.SaveWindowedModeForNextLaunch());

    video_settings::BorderlessRecovery next_session(config);

    EXPECT_FALSE(next_session.IsStartupVideoReady(video_settings::ScreenMode::Windowed, true));
    EXPECT_STREQ(next_session.OnWindowedFrame(0), "_set_vid_level 1\n");
    EXPECT_EQ(next_session.OnWindowedFrame(0), nullptr);

    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt(video_settings::kPendingVideoLevelKey, -1), 1);

    EXPECT_STREQ(next_session.OnWindowedFrame(1), "_restart\n");
    EXPECT_FALSE(next_session.IsStartupVideoReady(video_settings::ScreenMode::Windowed, true));
    EXPECT_EQ(next_session.OnWindowedFrame(1), nullptr);

    config.ReloadFromFile();
    EXPECT_FALSE(config.GetValue("", video_settings::kPendingVideoLevelKey).has_value());
}

TEST_F(BorderlessRecoveryTest, MatchingVideoLevelCompletesWithoutAnotherRestart)
{
    nitro_utils::FileConfigProvider config(path_.string());
    video_settings::BorderlessRecovery recovery(config);
    ASSERT_TRUE(recovery.SaveWindowedModeForNextLaunch());

    video_settings::BorderlessRecovery next_session(config);

    EXPECT_EQ(next_session.OnWindowedFrame(1), nullptr);
    EXPECT_FALSE(next_session.is_level_pending());
    EXPECT_TRUE(next_session.IsStartupVideoReady(video_settings::ScreenMode::Windowed, true));
    config.ReloadFromFile();
    EXPECT_FALSE(config.GetValue("", video_settings::kPendingVideoLevelKey).has_value());
}

TEST_F(BorderlessRecoveryTest, UnlockedFileCanBeClearedAtExitWithoutReapplyingTheLevel)
{
    nitro_utils::FileConfigProvider config(path_.string());
    video_settings::BorderlessRecovery recovery(config);
    ASSERT_TRUE(recovery.SaveWindowedModeForNextLaunch());

    video_settings::BorderlessRecovery next_session(config);
    ASSERT_STREQ(next_session.OnWindowedFrame(0), "_set_vid_level 1\n");

#ifdef _WIN32
    HANDLE lock = CreateFileW(path_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    ASSERT_NE(lock, INVALID_HANDLE_VALUE);
#else
    std::filesystem::perms permissions = std::filesystem::status(path_).permissions();
    std::filesystem::permissions(path_, std::filesystem::perms::owner_read);
#endif
    EXPECT_STREQ(next_session.OnWindowedFrame(1), "_restart\n");
    EXPECT_FALSE(next_session.ClearAppliedLevel());
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt(video_settings::kPendingVideoLevelKey, -1), 1);

#ifdef _WIN32
    CloseHandle(lock);
#else
    std::filesystem::permissions(path_, permissions);
#endif
    EXPECT_EQ(next_session.OnWindowedFrame(0), nullptr);

    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt(video_settings::kPendingVideoLevelKey, -1), 1);

    EXPECT_TRUE(next_session.ClearAppliedLevel());

    nitro_utils::FileConfigProvider next_launch(path_.string());
    EXPECT_FALSE(next_launch.GetValue("", video_settings::kPendingVideoLevelKey).has_value());
}
