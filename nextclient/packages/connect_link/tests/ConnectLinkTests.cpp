#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include <connect_link/connect_link.h>

TEST(ConnectLink, ParsesShellInvocationWithDefaultPort)
{
    auto url = connect_link::FindLaunchUrl(L"-nextclient-link \"NEXTCLIENT://connect/play-test.example/\"");
    ASSERT_TRUE(url);
    EXPECT_EQ(connect_link::ParseConnectUrl(*url), "play-test.example:27015");
}

TEST(ConnectLink, ParsesDirectInvocationWithExplicitPort)
{
    auto url = connect_link::FindLaunchUrl(L" \"nextclient://connect/127.0.0.1:65535\" ");
    ASSERT_TRUE(url);
    EXPECT_EQ(connect_link::ParseConnectUrl(*url), "127.0.0.1:65535");
    EXPECT_FALSE(connect_link::FindLaunchUrl(L"-windowed +connect 127.0.0.1"));
}

TEST(ConnectLink, RejectsInvalidShellPayloadAsAWhole)
{
    for (std::wstring_view command_line : {
             L"-nextclient-link",
             L"-nextclient-link \"nextclient://connect/test.example\" extra",
             L"-nextclient-link \"nextclient://connect/test.example extra\"",
             L"-nextclient-link \"nextclient://connect/test.example",
         })
    {
        auto url = connect_link::FindLaunchUrl(command_line);
        ASSERT_TRUE(url);
        EXPECT_FALSE(connect_link::ParseConnectUrl(*url));
    }
}

TEST(ConnectLink, RejectsUnsupportedAndMalformedAddresses)
{
    for (std::wstring_view url : {
             L"nextclient://unknown/test.example",
             L"nextclient://connect/",
             L"nextclient://connect/test.example:",
             L"nextclient://connect/test.example:0",
             L"nextclient://connect/test.example:65536",
             L"nextclient://connect/test.example:1a",
             L"nextclient://connect/-test.example",
             L"nextclient://connect/test..example",
             L"nextclient://connect/test.example/path",
             L"nextclient://connect/test.example?query",
             L"nextclient://connect/t\u00e9st.example",
             L"nextclient://connect/[::1]:27015",
         })
    {
        EXPECT_FALSE(connect_link::ParseConnectUrl(url));
    }
}

TEST(ConnectLink, RejectsAddressesThatGoldSrcWouldTruncate)
{
    std::string host = std::string(60, 'a') + "." + std::string(60, 'b');
    EXPECT_EQ(connect_link::NormalizeAddress(host), host + ":27015");
    EXPECT_FALSE(connect_link::NormalizeAddress(host + "b"));
}

TEST(ConnectLink, RejectsSingleLabelHostsStartingWithADigit)
{
    EXPECT_FALSE(connect_link::ParseConnectUrl(L"nextclient://connect/1arena:27017"));
    EXPECT_FALSE(connect_link::ParseConnectUrl(L"nextclient://connect/01"));
    EXPECT_FALSE(connect_link::ParseConnectUrl(L"nextclient://connect/0x1"));
    EXPECT_EQ(connect_link::ParseConnectUrl(L"nextclient://connect/1arena.example:27017"), "1arena.example:27017");
    EXPECT_EQ(connect_link::ParseConnectUrl(L"nextclient://connect/arena1"), "arena1:27015");
}

TEST(ConnectLink, RejectsEmbeddedNullInMessagePayload)
{
    constexpr char address[] = "test.example\0suffix";
    EXPECT_FALSE(connect_link::NormalizeAddress(std::string_view(address, sizeof(address) - 1)));
}
