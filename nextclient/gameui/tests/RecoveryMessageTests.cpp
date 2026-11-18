#include <filesystem>
#include <string>

#include <gtest/gtest.h>

#include "next_launcher/recovery_message.h"

namespace
{
    const std::filesystem::path kResources = NEXTCLIENT_ASSETS_DIR "/cstrike/resource";
    constexpr video_settings::RecoveryMessage kNextLaunch{"GameUI_BorderlessWindowedNextLaunch", "missing next launch message"};
    constexpr std::string_view kLanguages[] = {
        "english",
        "brazilian",
        "italian",
        "portuguese",
        "russian",
        "schinese",
        "spanish",
        "turkish",
        "ukrainian",
    };
    constexpr video_settings::RecoveryMessage kMessages[] = {
        {"GameUI_BorderlessWindowedRestart", "missing restart message"},
        kNextLaunch,
        {"GameUI_BorderlessRecoverySaveFailed", "missing save error"},
    };
} // namespace

TEST(RecoveryMessageTest, ReadsAllRecoveryMessagesWithoutVgui)
{
    for (const video_settings::RecoveryMessage& message : kMessages)
    {
        std::string english = video_settings::LoadRecoveryMessage(kResources, "english", message);
        ASSERT_NE(english, message.fallback) << message.token;

        for (std::string_view language : kLanguages)
        {
            std::string text = video_settings::LoadRecoveryMessage(kResources, language, message);
            EXPECT_NE(text, message.fallback) << language << " " << message.token;
            if (language != "english")
            {
                EXPECT_NE(text, english) << language << " " << message.token;
            }
        }
    }
}

TEST(RecoveryMessageTest, ReturnsOwnedUtf8TextForTheStockErrorDialog)
{
    std::string russian = video_settings::LoadRecoveryMessage(kResources, "russian", kNextLaunch);
    std::u8string_view windowed = u8"\u0432 \u043e\u043a\u043d\u0435";
    EXPECT_NE(russian.find(std::string(windowed.begin(), windowed.end())), std::string::npos);
}

TEST(RecoveryMessageTest, KeepsAnEnglishExplanationWhenTheCatalogOrTokenIsMissing)
{
    EXPECT_EQ(video_settings::LoadRecoveryMessage(kResources, "unavailable", kNextLaunch), kNextLaunch.fallback);
    EXPECT_EQ(video_settings::LoadRecoveryMessage(kResources, "", kNextLaunch), kNextLaunch.fallback);

    video_settings::RecoveryMessage missing{"MissingRecoveryToken", "Video mode unavailable"};
    EXPECT_EQ(video_settings::LoadRecoveryMessage(kResources, "russian", missing), missing.fallback);
}
