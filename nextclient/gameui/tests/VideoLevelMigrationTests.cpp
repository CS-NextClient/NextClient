#include <filesystem>
#include <fstream>
#include <random>
#include <string>

#include <gtest/gtest.h>
#include <iregistry.h>
#include <next_launcher/video_settings.h>
#include <nitro_utils/config/FileConfigProvider.h>

namespace
{
    class VideoLevelRegistry : public IRegistry
    {
    public:
        int level{};
        bool write_fails{};

        void Init() override {}
        void Shutdown() override {}

        int ReadInt(const char* key, int) override
        {
            EXPECT_STREQ(key, "vid_level");
            return level;
        }

        void WriteInt(const char* key, int value) override
        {
            EXPECT_STREQ(key, "vid_level");
            if (!write_fails)
            {
                level = value;
            }
        }

        const char* ReadString(const char*, const char* fallback) override
        {
            return fallback;
        }

        void WriteString(const char*, const char*) override {}
    };

    class VideoLevelMigrationTest : public testing::Test
    {
    protected:
        std::filesystem::path directory;
        std::filesystem::path file;
        VideoLevelRegistry registry;

        void SetUp() override
        {
            directory = std::filesystem::temp_directory_path() / ("nextclient-video-migration-" + std::to_string(std::random_device{}()));
            ASSERT_TRUE(std::filesystem::create_directory(directory));
            file = directory / "user_game_config.ini";
        }

        void TearDown() override
        {
            std::error_code error;
            std::filesystem::remove(file, error);
            EXPECT_TRUE(std::filesystem::remove(directory, error));
        }
    };
} // namespace

TEST_F(VideoLevelMigrationTest, RestoresTheLevelSavedByDesktopFullscreen)
{
    std::ofstream(file) << "screen_mode 1\nborderless_saved_vid_level 1\n";
    nitro_utils::FileConfigProvider config(file.string());

    ASSERT_TRUE(video_settings::RestoreLegacyVideoLevel(config, registry, video_settings::ScreenMode::Borderless));
    EXPECT_EQ(registry.level, 1);
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), -1);
    EXPECT_EQ(config.GetValueInt("screen_mode", -1), 1);

    registry.level = 0;
    EXPECT_TRUE(video_settings::RestoreLegacyVideoLevel(config, registry, video_settings::ScreenMode::Borderless));
    EXPECT_EQ(registry.level, 0);
}

TEST_F(VideoLevelMigrationTest, RetriesThePendingWindowedLevelAfterAWriteFailure)
{
    std::ofstream(file) << "screen_mode 2\nborderless_saved_vid_level 0\npending_windowed_vid_level 1\n";
    nitro_utils::FileConfigProvider config(file.string());
    registry.write_fails = true;

    EXPECT_FALSE(video_settings::RestoreLegacyVideoLevel(config, registry, video_settings::ScreenMode::Windowed));
    EXPECT_EQ(config.GetValueInt("pending_windowed_vid_level", -1), 1);

    registry.write_fails = false;
    ASSERT_TRUE(video_settings::RestoreLegacyVideoLevel(config, registry, video_settings::ScreenMode::Windowed));
    EXPECT_EQ(registry.level, 1);
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt("pending_windowed_vid_level", -1), -1);
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), -1);
}

TEST_F(VideoLevelMigrationTest, ClearsAnInactiveBorderlessPreferenceWithoutApplyingIt)
{
    std::ofstream(file) << "screen_mode 2\nborderless_saved_vid_level 1\n";
    nitro_utils::FileConfigProvider config(file.string());

    ASSERT_TRUE(video_settings::RestoreLegacyVideoLevel(config, registry, video_settings::ScreenMode::Windowed));
    EXPECT_EQ(registry.level, 0);
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), -1);
}
