#include <optional>

#include <gtest/gtest.h>

#include "url_protocol.h"

TEST(ConnectLinkLauncherLinux, PreservesOrdinaryArguments)
{
    char executable[] = "/tmp/Game Folder/cstrike.exe";
    char windowed[] = "-windowed";
    char* argv[] = {executable, windowed, nullptr};

    std::optional<url_protocol::LaunchArguments> launch = url_protocol::ParseLaunchArguments(2, argv);
    ASSERT_TRUE(launch);
    EXPECT_EQ(launch->command_line, "\"/tmp/Game Folder/cstrike.exe\" -windowed");
    EXPECT_FALSE(launch->connect_address);
}

TEST(ConnectLinkLauncherLinux, ExtractsDirectLinkOrDedicatedSwitch)
{
    char executable[] = "./cstrike.exe";
    char link[] = "nextclient://connect/play-test.example/";
    char flag[] = "-nextclient-link";
    char* direct[] = {executable, link, nullptr};
    char* explicit_flag[] = {executable, flag, link, nullptr};

    std::optional<url_protocol::LaunchArguments> launch = url_protocol::ParseLaunchArguments(2, direct);
    ASSERT_TRUE(launch);
    EXPECT_EQ(launch->command_line, executable);
    EXPECT_EQ(launch->connect_address, "play-test.example:27015");

    launch = url_protocol::ParseLaunchArguments(3, explicit_flag);
    ASSERT_TRUE(launch);
    EXPECT_EQ(launch->connect_address, "play-test.example:27015");
}

TEST(ConnectLinkLauncherLinux, RejectsExtraArgumentsOnLinkInvocation)
{
    char executable[] = "./cstrike.exe";
    char link[] = "nextclient://connect/play-test.example";
    char extra[] = "-windowed";
    char* argv[] = {executable, link, extra, nullptr};

    EXPECT_FALSE(url_protocol::ParseLaunchArguments(3, argv));
}
