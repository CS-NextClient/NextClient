#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#ifdef _WIN32
#include <Windows.h>
#endif


#include <nitro_utils/config/FileConfigProvider.h>

#include "GameUi/OptionsDialog/VideoSettings.h"

namespace
{
    class VideoSettingsSaveTest : public testing::Test
    {
    protected:
        std::filesystem::path directory;
        std::filesystem::path file;

        void SetUp() override
        {
            std::filesystem::path candidate =
                std::filesystem::temp_directory_path() / ("nextclient-video-settings-" + std::to_string(std::random_device{}()));
            ASSERT_TRUE(std::filesystem::create_directory(candidate));
            directory = candidate;
            file = directory / "user_game_config.ini";
        }

        void TearDown() override
        {
            if (!directory.empty())
            {
                std::error_code error;
                std::filesystem::permissions(file, std::filesystem::perms::owner_write, std::filesystem::perm_options::add, error);
                std::filesystem::remove(file, error);
                EXPECT_TRUE(std::filesystem::remove(directory, error));
            }
        }
    };

    bool SaveBorderless(nitro_utils::FileConfigProvider& config)
    {
        return config.SaveValues(
            "",
            {
                {"borderless_saved_vid_level", "1"},
                {"screen_mode", "1"},
            }
        );
    }
} // namespace

TEST_F(VideoSettingsSaveTest, FailedWritePreservesSavedModeAndDetailAndCanBeRetried)
{
    std::ofstream(file) << "screen_mode 2\nborderless_saved_vid_level 0\n";
    nitro_utils::FileConfigProvider config(file.string());
    std::filesystem::permissions(file, std::filesystem::perms::owner_read, std::filesystem::perm_options::replace);

    EXPECT_FALSE(SaveBorderless(config));
    EXPECT_EQ(config.GetValueInt("screen_mode", -1), 2);
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), 0);

    nitro_utils::FileConfigProvider disk(file.string());
    EXPECT_EQ(disk.GetValueInt("screen_mode", -1), 2);
    EXPECT_EQ(disk.GetValueInt("borderless_saved_vid_level", -1), 0);

    std::filesystem::permissions(file, std::filesystem::perms::owner_write, std::filesystem::perm_options::add);
    ASSERT_TRUE(SaveBorderless(config));
    disk.ReloadFromFile();
    EXPECT_EQ(disk.GetValueInt("screen_mode", -1), 1);
    EXPECT_EQ(disk.GetValueInt("borderless_saved_vid_level", -1), 1);
}

TEST_F(VideoSettingsSaveTest, LowDetailAfterFailedMsaaChangeKeepsTheSavedSelection)
{
    for (int original_samples : {-1, 0})
    {
        SCOPED_TRACE(original_samples);
        std::ofstream(file) << "msaa_samples " << original_samples << '\n';
        nitro_utils::FileConfigProvider config(file.string());
        video_options::VideoSettings saved{};
        saved.msaa_samples = original_samples;
        video_options::VideoSettings selected = saved;
        selected.msaa_samples = 4;

        std::filesystem::permissions(file, std::filesystem::perms::owner_read);
        EXPECT_EQ(saved.SaveChanges(config, selected, false), video_options::SaveResult::Failed);
        EXPECT_EQ(saved.msaa_samples, original_samples);

        selected.vid_level = 1;
        EXPECT_EQ(saved.SaveChanges(config, selected, false), video_options::SaveResult::RestartRequired);
        EXPECT_EQ(saved.vid_level, 1);
        EXPECT_EQ(saved.msaa_samples, original_samples);

        std::filesystem::permissions(file, std::filesystem::perms::owner_write, std::filesystem::perm_options::add);
        EXPECT_EQ(saved.SaveChanges(config, selected, false), video_options::SaveResult::Applied);
        config.ReloadFromFile();
        EXPECT_EQ(config.GetValueInt("msaa_samples", -99), original_samples);
    }
}

TEST_F(VideoSettingsSaveTest, RetryingAnEnabledMsaaSelectionSavesItAndRequestsRestart)
{
    std::ofstream(file) << "msaa_samples 0\n";
    nitro_utils::FileConfigProvider config(file.string());
    video_options::VideoSettings saved{};
    saved.msaa_samples = 0;
    video_options::VideoSettings selected = saved;
    selected.msaa_samples = 4;

    std::filesystem::permissions(file, std::filesystem::perms::owner_read);
    EXPECT_EQ(saved.SaveChanges(config, selected, false), video_options::SaveResult::Failed);
    EXPECT_EQ(saved.msaa_samples, 0);

    std::filesystem::permissions(file, std::filesystem::perms::owner_write, std::filesystem::perm_options::add);
    EXPECT_EQ(saved.SaveChanges(config, selected, false), video_options::SaveResult::RestartRequired);
    EXPECT_EQ(saved.msaa_samples, 4);
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt("msaa_samples", -99), 4);
}

TEST_F(VideoSettingsSaveTest, BorderlessKeepsTheSameMsaaPreferenceAsWindowedWithLowDetail)
{
    std::ofstream(file) << "screen_mode 2\nmsaa_samples -1\n";
    nitro_utils::FileConfigProvider config(file.string());
    video_options::VideoSettings saved{};
    saved.screen_mode = video_settings::ScreenMode::Windowed;
    saved.vid_level = 1;
    video_options::VideoSettings selected = saved;
    selected.screen_mode = video_settings::ScreenMode::Borderless;
    selected.msaa_samples = 4;

    ASSERT_EQ(saved.SaveChanges(config, selected, false), video_options::SaveResult::RestartRequired);
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt("msaa_samples", -99), -1);
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), -1);
    EXPECT_EQ(saved.vid_level, 1);
}

TEST_F(VideoSettingsSaveTest, DetailChangeAfterFailedMigrationRequiresClearingBothLegacyLevels)
{
    std::ofstream(file) << "screen_mode 1\nborderless_saved_vid_level 1\npending_windowed_vid_level 1\n";
    nitro_utils::FileConfigProvider config(file.string());
    video_options::VideoSettings saved;
    saved.screen_mode = video_settings::ScreenMode::Borderless;
    saved.vid_level = 1;
    video_options::VideoSettings selected = saved;
    selected.vid_level = 0;

    std::filesystem::permissions(file, std::filesystem::perms::owner_read, std::filesystem::perm_options::replace);
    EXPECT_EQ(saved.SaveChanges(config, selected, false), video_options::SaveResult::Failed);
    EXPECT_EQ(saved.vid_level, 1);
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), 1);
    EXPECT_EQ(config.GetValueInt("pending_windowed_vid_level", -1), 1);

    std::filesystem::permissions(file, std::filesystem::perms::owner_write, std::filesystem::perm_options::add);
    ASSERT_EQ(saved.SaveChanges(config, selected, false), video_options::SaveResult::RestartRequired);
    config.ReloadFromFile();
    EXPECT_EQ(saved.vid_level, 0);
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), -1);
    EXPECT_EQ(config.GetValueInt("pending_windowed_vid_level", -1), -1);
    EXPECT_EQ(config.GetValueInt("screen_mode", -1), 1);
}

TEST_F(VideoSettingsSaveTest, UpdatesEffectiveRootKeysAndKeepsNamedSections)
{
    std::ofstream(file, std::ios::binary) << "\xEF\xBB\xBF"
                                             "screen_mode 0\r\nscreen_mode 2\r\n; comment\r\n[other]\r\nscreen_mode 0";
    nitro_utils::FileConfigProvider config(file.string());
    ASSERT_TRUE(SaveBorderless(config));
    config.ReloadFromFile();

    EXPECT_EQ(config.GetValueInt("screen_mode", -1), 1);
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), 1);
    EXPECT_EQ(config.GetValueInt("other", "screen_mode", -1), 0);

    std::ifstream input(file, std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(input), {});

    EXPECT_TRUE(bytes.starts_with("\xef\xbb\xbf"));
    EXPECT_TRUE(bytes.ends_with("; comment\r\n[other]\r\nscreen_mode 0"));
}

TEST_F(VideoSettingsSaveTest, UpdatesOnlyValueBytesOfExistingRootEntries)
{
    std::ofstream(file, std::ios::binary) << "\xef\xbb\xbf"
                                             "  Screen_Mode  \t \"0\"  ; monitor\r\n"
                                             "\tscreen_mode 2\t// override\n"
                                             "quality 0# detail";
    nitro_utils::FileConfigProvider config(file.string());

    ASSERT_TRUE(config.SaveValues("", {{"screen_mode", "1"}, {"quality", "High Detail"}}));
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt("screen_mode", -1), 1);
    EXPECT_EQ(config.GetValueString("quality", ""), "high detail");

    std::ifstream input(file, std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(input), {});
    EXPECT_EQ(
        bytes,
        "\xef\xbb\xbf"
        "  Screen_Mode  \t \"1\"  ; monitor\r\n"
        "\tscreen_mode 1\t// override\n"
        "quality \"High Detail\"# detail"
    );
}

TEST_F(VideoSettingsSaveTest, MixedCaseRootUpdatesAgreeWithReload)
{
    std::ofstream(file) << "screen_mode 0\n";
    nitro_utils::FileConfigProvider config(file.string());

    ASSERT_TRUE(config.SaveValues("", {{"SCREEN_MODE", "1"}, {"Profile", "First"}, {"PROFILE", "High Detail"}}));
    nitro_utils::FileConfigProvider disk(file.string());
    for (auto* provider : {&config, &disk})
    {
        EXPECT_EQ(provider->GetValueInt("screen_mode", -1), 1);
        EXPECT_EQ(provider->GetValueInt("SCREEN_MODE", -1), 1);
        EXPECT_EQ(provider->GetValueString("profile", ""), "high detail");
        EXPECT_EQ(provider->GetValueString("PROFILE", ""), "high detail");
    }
}

TEST_F(VideoSettingsSaveTest, KeepsCommentMarkersInQuotedValues)
{
    std::ofstream(file, std::ios::binary) << "quality \"a;b\"  ; monitor\n"
                                             "[presets:list] # presets\n"
                                             "default // stock";
    nitro_utils::FileConfigProvider config(file.string());
    EXPECT_EQ(config.GetValueString("quality", ""), "a;b");

    ASSERT_TRUE(config.SaveValues("", {{"quality", "New;#//Value"}, {"note", "a;b"}, {"tag", "#c"}, {"url", "x://d"}}));
    nitro_utils::FileConfigProvider disk(file.string());
    for (auto* provider : {&config, &disk})
    {
        EXPECT_EQ(provider->GetValueString("quality", ""), "new;#//value");
        EXPECT_EQ(provider->GetValueString("note", ""), "a;b");
        EXPECT_EQ(provider->GetValueString("tag", ""), "#c");
        EXPECT_EQ(provider->GetValueString("url", ""), "x://d");
    }
    auto presets = disk.GetList("presets");
    ASSERT_TRUE(presets.has_value());
    EXPECT_EQ(*presets, std::vector<std::string>{"default"});

    std::ifstream input(file, std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(input), {});
    EXPECT_EQ(
        bytes,
        "note \"a;b\"\ntag \"#c\"\nurl \"x://d\"\n"
        "quality \"New;#//Value\"  ; monitor\n"
        "[presets:list] # presets\n"
        "default // stock"
    );
}

#ifdef _WIN32
TEST_F(VideoSettingsSaveTest, FailedReplacementLeavesFileAndMemoryUnchanged)
{
    std::ofstream(file) << "screen_mode 2\nborderless_saved_vid_level 0\n";
    nitro_utils::FileConfigProvider config(file.string());
    HANDLE reader = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    ASSERT_NE(reader, INVALID_HANDLE_VALUE);

    EXPECT_FALSE(SaveBorderless(config));
    EXPECT_FALSE(config.SetValue("", "screen_mode", "1", true));
    EXPECT_FALSE(config.RemoveValue("", "borderless_saved_vid_level", true));
    CloseHandle(reader);
    EXPECT_EQ(config.GetValueInt("screen_mode", -1), 2);
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), 0);

    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt("screen_mode", -1), 2);
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), 0);
    EXPECT_TRUE(SaveBorderless(config));
}
#else
TEST_F(VideoSettingsSaveTest, ReplacementPreservesFilePermissions)
{
    std::ofstream(file) << "screen_mode 2\n";
    std::filesystem::perms permissions = std::filesystem::perms::owner_read | std::filesystem::perms::owner_write;
    std::filesystem::permissions(file, permissions);
    nitro_utils::FileConfigProvider config(file.string());
    ASSERT_TRUE(SaveBorderless(config));
    EXPECT_EQ(std::filesystem::status(file).permissions(), permissions);
}
#endif

TEST_F(VideoSettingsSaveTest, CreatesMissingConfiguration)
{
    nitro_utils::FileConfigProvider config(file.string());
    EXPECT_TRUE(config.RemoveValue("missing", "key", true));
    EXPECT_FALSE(std::filesystem::exists(file));
    ASSERT_TRUE(SaveBorderless(config));
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt("screen_mode", -1), 1);
    EXPECT_EQ(config.GetValueInt("borderless_saved_vid_level", -1), 1);
}

TEST_F(VideoSettingsSaveTest, SingleValueChangesUpdateAllNamedDuplicatesAndPreserveOtherSections)
{
    std::ofstream(file, std::ios::binary) << "Mode root\r\n[video]\r\n  Mode \"old\" ; comment\r\n"
                                             "[video:list]\r\nMode\r\n[video]\r\nMODE other\n";
    nitro_utils::FileConfigProvider config(file.string());

    ASSERT_TRUE(config.SetValue("video", "mode", "New Value", true));
    EXPECT_EQ(config.GetValueString("video", "mode", ""), "New Value");
    std::ifstream input(file, std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(input), {});
    EXPECT_EQ(
        bytes,
        "Mode root\r\n[video]\r\n  Mode \"New Value\" ; comment\r\n"
        "[video:list]\r\nMode\r\n[video]\r\nMODE \"New Value\"\n"
    );
    input.close();

    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueString("video", "mode", ""), "new value");
    ASSERT_TRUE(config.RemoveValue("video", "MODE", true));
    config.ReloadFromFile();
    EXPECT_FALSE(config.GetValue("video", "mode"));
    EXPECT_EQ(config.GetValueString("mode", ""), "root");
    EXPECT_EQ(config.GetList("video"), std::vector<std::string>{"Mode"});
}

TEST_F(VideoSettingsSaveTest, InsertsIntoEmptyAndMissingNamedSections)
{
    std::ofstream(file, std::ios::binary) << "[empty]\r\n[others:list]\r\nfirst";
    nitro_utils::FileConfigProvider config(file.string());

    ASSERT_TRUE(config.SetValue("empty", "first", "1", true));
    ASSERT_TRUE(config.SetValue("new", "second", "2", true));
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueInt("empty", "first", -1), 1);
    EXPECT_EQ(config.GetValueInt("new", "second", -1), 2);
    std::ifstream input(file, std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(input), {});
    EXPECT_EQ(bytes, "[empty]\r\nfirst 1\r\n[others:list]\r\nfirst\r\n[new]\r\nsecond 2\r\n");
}

TEST_F(VideoSettingsSaveTest, FailedSingleChangesKeepDiskAndMemoryOnlyOverrides)
{
    std::ofstream(file) << "[video]\nmode old\n";
    nitro_utils::FileConfigProvider config(file.string());
    ASSERT_TRUE(config.SetValue("video", "mode", "override"));
    std::filesystem::permissions(file, std::filesystem::perms::owner_read, std::filesystem::perm_options::replace);

    EXPECT_FALSE(config.SetValue("video", "mode", "new", true));
    EXPECT_EQ(config.GetValueString("video", "mode", ""), "override");
    EXPECT_FALSE(config.RemoveValue("video", "mode", true));
    EXPECT_EQ(config.GetValueString("video", "mode", ""), "override");
    ASSERT_TRUE(config.RemoveValue("video", "mode"));
    EXPECT_FALSE(config.GetValue("video", "mode"));
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueString("video", "mode", ""), "old");
}

TEST_F(VideoSettingsSaveTest, ExplicitRootHeaderResumesRootAfterNamedSection)
{
    std::ofstream(file, std::ios::binary) << "\xef\xbb\xbf"
                                             "gone 1\r\n[video]\r\nmode named\r\n[]\r\nGONE 2\r\nmode root";
    nitro_utils::FileConfigProvider config(file.string());
    EXPECT_EQ(config.GetValueString("mode", ""), "root");

    ASSERT_TRUE(config.SaveValues("", {{"gone", std::nullopt}, {"mode", "updated"}}));
    config.ReloadFromFile();
    EXPECT_FALSE(config.GetValue("", "gone"));
    EXPECT_EQ(config.GetValueString("mode", ""), "updated");
    EXPECT_EQ(config.GetValueString("video", "mode", ""), "named");
    std::ifstream input(file, std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(input), {});
    EXPECT_EQ(
        bytes,
        "\xef\xbb\xbf"
        "[video]\r\nmode named\r\n[]\r\nmode updated"
    );
}

TEST_F(VideoSettingsSaveTest, ChoosesQuotesThatCanRepresentTheValue)
{
    std::ofstream(file, std::ios::binary) << "name \"old\" ; detail\n";
    nitro_utils::FileConfigProvider config(file.string());
    ASSERT_TRUE(config.SetValue("", "name", "My \"Profile\" #1", true));
    config.ReloadFromFile();
    EXPECT_EQ(config.GetValueString("name", ""), "my \"profile\" #1");

    EXPECT_FALSE(config.SaveValues("", {{"mode", "1"}, {"name", "Both ' and \""}}));
    EXPECT_FALSE(config.GetValue("", "mode"));
    EXPECT_EQ(config.GetValueString("name", ""), "my \"profile\" #1");
    std::ifstream input(file, std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(input), {});
    EXPECT_EQ(bytes, "name 'My \"Profile\" #1' ; detail\n");
}
