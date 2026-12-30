#include <filesystem>
#include <string>

#include <gtest/gtest.h>

#include "next_launcher/launcher_message.h"

namespace
{
    const std::filesystem::path kResources = NEXTCLIENT_ASSETS_DIR "/cstrike/resource";
    constexpr next_launcher::LauncherMessage kBorderlessLabel{"GameUI_DisplayBorderless", "missing label"};
} // namespace

TEST(LauncherMessageTest, ReadsTheBorderlessLabelFromUtf16AsUtf8)
{
    std::string russian = next_launcher::LoadLauncherMessage(kResources, "russian", kBorderlessLabel);
    std::u8string_view borderless = u8"\u041e\u043a\u043d\u043e \u0431\u0435\u0437 \u0440\u0430\u043c\u043a\u0438";
    EXPECT_EQ(russian, std::string(borderless.begin(), borderless.end()));
}

TEST(LauncherMessageTest, UsesTheFallbackWhenTheCatalogOrTokenIsMissing)
{
    EXPECT_EQ(next_launcher::LoadLauncherMessage(kResources, "unavailable", kBorderlessLabel), kBorderlessLabel.fallback);

    next_launcher::LauncherMessage missing{"MissingToken", "Fallback text"};
    EXPECT_EQ(next_launcher::LoadLauncherMessage(kResources, "russian", missing), missing.fallback);
}

TEST(LauncherMessageTest, ReadsConnectionMessagesBeforeVguiStarts)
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
