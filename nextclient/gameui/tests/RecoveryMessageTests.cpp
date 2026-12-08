#include <filesystem>
#include <string>

#include <gtest/gtest.h>

#include "next_launcher/launcher_message.h"

namespace
{
    const std::filesystem::path kResources = NEXTCLIENT_ASSETS_DIR "/cstrike/resource";
    constexpr next_launcher::LauncherMessage kNextLaunch{"GameUI_BorderlessWindowedNextLaunch", "missing next launch message"};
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
    constexpr next_launcher::LauncherMessage kMessages[] = {
        {"GameUI_BorderlessWindowedRestart", "missing restart message"},
        kNextLaunch,
        {"GameUI_BorderlessRecoverySaveFailed", "missing save error"},
    };
} // namespace

TEST(RecoveryMessageTest, ReadsAllRecoveryMessagesWithoutVgui)
{
    for (const next_launcher::LauncherMessage& message : kMessages)
    {
        std::string english = next_launcher::LoadLauncherMessage(kResources, "english", message);
        ASSERT_NE(english, message.fallback) << message.token;

        for (std::string_view language : kLanguages)
        {
            std::string text = next_launcher::LoadLauncherMessage(kResources, language, message);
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
    std::string russian = next_launcher::LoadLauncherMessage(kResources, "russian", kNextLaunch);
    std::u8string_view windowed = u8"\u0432 \u043e\u043a\u043d\u0435";
    EXPECT_NE(russian.find(std::string(windowed.begin(), windowed.end())), std::string::npos);
}

TEST(RecoveryMessageTest, KeepsAnEnglishExplanationWhenTheCatalogOrTokenIsMissing)
{
    EXPECT_EQ(next_launcher::LoadLauncherMessage(kResources, "unavailable", kNextLaunch), kNextLaunch.fallback);
    EXPECT_EQ(next_launcher::LoadLauncherMessage(kResources, "", kNextLaunch), kNextLaunch.fallback);

    next_launcher::LauncherMessage missing{"MissingRecoveryToken", "Video mode unavailable"};
    EXPECT_EQ(next_launcher::LoadLauncherMessage(kResources, "russian", missing), missing.fallback);
}

TEST(RecoveryMessageTest, ReadsConnectionMessagesBeforeVguiStarts)
{
    for (const char* token : {"NextClient_ConnectLinkRejected", "NextClient_ConnectLinkRestarted"})
    {
        next_launcher::LauncherMessage message{token, ""};
        std::string english = next_launcher::LoadLauncherMessage(kResources, "english", message);
        std::string russian = next_launcher::LoadLauncherMessage(kResources, "russian", message);
        EXPECT_FALSE(english.empty()) << token;
        EXPECT_FALSE(russian.empty()) << token;
        EXPECT_NE(english, russian) << token;
    }
}
