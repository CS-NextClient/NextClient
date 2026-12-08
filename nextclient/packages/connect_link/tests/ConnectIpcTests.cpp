#include <string>
#include <utility>

#include <Windows.h>
#include <gtest/gtest.h>

#include <connect_link/ConnectReceiver.h>

namespace
{
    std::string g_AcceptedAddress;

    bool AcceptAddress(std::string address)
    {
        g_AcceptedAddress = std::move(address);
        return true;
    }
} // namespace

TEST(ConnectIpc, DeliversOnlyValidAddressWhileReceiverIsActive)
{
    connect_link::ConnectReceiver receiver;
    std::string endpoint = "NextClientConnectLinkTest-" + std::to_string(GetCurrentProcessId());
    ASSERT_TRUE(receiver.Start(AcceptAddress, endpoint));

    g_AcceptedAddress.clear();
    EXPECT_FALSE(connect_link::SendToRunningClient("test.example invalid", endpoint));
    EXPECT_TRUE(g_AcceptedAddress.empty());

    EXPECT_TRUE(connect_link::SendToRunningClient("play-test.example", endpoint));
    EXPECT_EQ(g_AcceptedAddress, "play-test.example:27015");

    receiver.Stop();
    EXPECT_FALSE(connect_link::SendToRunningClient("test.example", endpoint));
    EXPECT_EQ(g_AcceptedAddress, "play-test.example:27015");
}
