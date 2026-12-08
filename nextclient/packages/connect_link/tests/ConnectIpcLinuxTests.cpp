#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <gtest/gtest.h>

#include <connect_link/ConnectReceiver.h>

namespace
{
    class ConnectIpcLinux : public testing::Test
    {
    private:
        std::optional<std::string> previous_runtime_directory_;

    protected:
        std::filesystem::path runtime_directory_;
        std::string endpoint_;
        std::filesystem::path socket_directory_;
        std::filesystem::path alternate_directory_;

        void SetUp() override
        {
            char directory[] = "/tmp/nextclient-ipc-test-XXXXXX";
            ASSERT_NE(mkdtemp(directory), nullptr);
            runtime_directory_ = directory;
            endpoint_ = runtime_directory_.filename().string();

            const char* previous = std::getenv("XDG_RUNTIME_DIR");
            if (previous != nullptr)
            {
                previous_runtime_directory_ = previous;
            }
            ASSERT_EQ(setenv("XDG_RUNTIME_DIR", directory, 1), 0);

            std::filesystem::path socket_directory = "/tmp/nextclient-connect-" + std::to_string(geteuid()) + "-" + endpoint_;
            ASSERT_EQ(std::filesystem::symlink_status(socket_directory).type(), std::filesystem::file_type::not_found);
            std::filesystem::path alternate = socket_directory.string() + ".1";
            ASSERT_EQ(std::filesystem::symlink_status(alternate).type(), std::filesystem::file_type::not_found);
            socket_directory_ = std::move(socket_directory);
            alternate_directory_ = std::move(alternate);
        }

        void TearDown() override
        {
            if (runtime_directory_.empty())
            {
                return;
            }

            if (previous_runtime_directory_)
            {
                EXPECT_EQ(setenv("XDG_RUNTIME_DIR", previous_runtime_directory_->c_str(), 1), 0);
            }
            else
            {
                EXPECT_EQ(unsetenv("XDG_RUNTIME_DIR"), 0);
            }
            std::filesystem::remove_all(runtime_directory_);
            if (!socket_directory_.empty())
            {
                std::filesystem::remove_all(socket_directory_);
                std::filesystem::remove_all(alternate_directory_);
            }
        }
    };

    std::string g_AcceptedAddress;

    bool AcceptAddress(std::string address)
    {
        g_AcceptedAddress = std::move(address);
        return true;
    }

    bool SendWhilePolling(
        connect_link::ConnectReceiver& receiver,
        std::string_view address,
        std::string_view endpoint,
        const char* runtime_directory = nullptr
    )
    {
        pid_t child = fork();
        if (child == 0)
        {
            if (runtime_directory != nullptr &&
                (setenv("XDG_RUNTIME_DIR", runtime_directory, 1) != 0 || setenv("HOME", runtime_directory, 1) != 0))
            {
                _exit(1);
            }
            _exit(connect_link::SendToRunningClient(address, endpoint) ? 0 : 1);
        }
        if (child < 0)
        {
            return false;
        }

        int status = 0;
        pid_t finished = waitpid(child, &status, WNOHANG);
        while (finished == 0)
        {
            receiver.Poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            finished = waitpid(child, &status, WNOHANG);
        }

        return finished == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }
} // namespace

TEST_F(ConnectIpcLinux, RejectsInvalidAddressAndReleasesEndpointOnStop)
{
    connect_link::ConnectReceiver receiver;
    ASSERT_TRUE(receiver.Start(AcceptAddress, endpoint_));

    g_AcceptedAddress.clear();
    EXPECT_FALSE(SendWhilePolling(receiver, "test.example invalid", endpoint_));
    EXPECT_TRUE(g_AcceptedAddress.empty());

    EXPECT_TRUE(SendWhilePolling(receiver, "play-test.example", endpoint_));
    EXPECT_EQ(g_AcceptedAddress, "play-test.example:27015");

    receiver.Stop();
    EXPECT_FALSE(connect_link::SendToRunningClient("test.example", endpoint_));

    ASSERT_TRUE(receiver.Start(AcceptAddress, endpoint_));
    EXPECT_TRUE(SendWhilePolling(receiver, "play-test.example:27017", endpoint_));
    EXPECT_EQ(g_AcceptedAddress, "play-test.example:27017");
}

TEST_F(ConnectIpcLinux, DiscardsRequestAfterSenderTimesOut)
{
    connect_link::ConnectReceiver receiver;
    ASSERT_TRUE(receiver.Start(AcceptAddress, endpoint_));
    g_AcceptedAddress.clear();

    pid_t child = fork();
    ASSERT_GE(child, 0);
    if (child == 0)
    {
        _exit(connect_link::SendToRunningClient("play-test.example", endpoint_) ? 0 : 1);
    }

    int status = 0;
    ASSERT_EQ(waitpid(child, &status, 0), child);
    ASSERT_TRUE(WIFEXITED(status));
    ASSERT_EQ(WEXITSTATUS(status), 1);

    receiver.Poll();
    EXPECT_TRUE(g_AcceptedAddress.empty());
}

TEST_F(ConnectIpcLinux, DeliversAcrossDifferentHomeAndRuntimeDirectories)
{
    connect_link::ConnectReceiver receiver;
    ASSERT_TRUE(receiver.Start(AcceptAddress, endpoint_));
    g_AcceptedAddress.clear();

    std::filesystem::path sender_directory = runtime_directory_ / "sender";
    ASSERT_EQ(mkdir(sender_directory.c_str(), S_IRWXU), 0);
    EXPECT_TRUE(SendWhilePolling(receiver, "test.example:27017", endpoint_, sender_directory.c_str()));
    EXPECT_EQ(g_AcceptedAddress, "test.example:27017");
}

TEST_F(ConnectIpcLinux, RejectsSocketDirectorySymlink)
{
    ASSERT_EQ(symlink(runtime_directory_.c_str(), socket_directory_.c_str()), 0);

    connect_link::ConnectReceiver receiver;
    EXPECT_FALSE(receiver.Start(AcceptAddress, endpoint_));
    EXPECT_TRUE(std::filesystem::is_empty(runtime_directory_));
}

TEST_F(ConnectIpcLinux, FindsExistingPrivateDirectoryWhenEarlierNameIsFree)
{
    ASSERT_EQ(mkdir(alternate_directory_.c_str(), S_IRWXU), 0);

    connect_link::ConnectReceiver receiver;
    ASSERT_TRUE(receiver.Start(AcceptAddress, endpoint_));
    EXPECT_TRUE(std::filesystem::is_socket(alternate_directory_ / "connect.sock"));
    EXPECT_TRUE(SendWhilePolling(receiver, "test.example", endpoint_, runtime_directory_.c_str()));
}

TEST_F(ConnectIpcLinux, SkipsForeignDirectoryAndRemainsReachableWhenItIsRemoved)
{
    if (geteuid() != 0)
    {
        GTEST_SKIP() << "Changing the owner of the test fixture requires root";
    }

    ASSERT_EQ(mkdir(socket_directory_.c_str(), S_IRWXU), 0);
    ASSERT_EQ(chown(socket_directory_.c_str(), 65534, static_cast<gid_t>(-1)), 0);
    connect_link::ConnectReceiver receiver;
    ASSERT_TRUE(receiver.Start(AcceptAddress, endpoint_));
    EXPECT_TRUE(std::filesystem::is_socket(alternate_directory_ / "connect.sock"));
    ASSERT_EQ(rmdir(socket_directory_.c_str()), 0);

    connect_link::ConnectReceiver duplicate;
    EXPECT_FALSE(duplicate.Start(AcceptAddress, endpoint_));
    EXPECT_TRUE(SendWhilePolling(receiver, "test.example:27017", endpoint_));
    EXPECT_EQ(g_AcceptedAddress, "test.example:27017");
}

TEST_F(ConnectIpcLinux, RejectsGroupWritableSocketDirectory)
{
    ASSERT_EQ(mkdir(socket_directory_.c_str(), S_IRWXU), 0);
    ASSERT_EQ(chmod(socket_directory_.c_str(), S_IRWXU | S_IRWXG), 0);

    connect_link::ConnectReceiver receiver;
    EXPECT_FALSE(receiver.Start(AcceptAddress, endpoint_));
    EXPECT_TRUE(std::filesystem::is_empty(socket_directory_));
}

TEST_F(ConnectIpcLinux, SenderChecksPermissionsOfActiveSocketDirectory)
{
    connect_link::ConnectReceiver receiver;
    ASSERT_TRUE(receiver.Start(AcceptAddress, endpoint_));
    ASSERT_EQ(chmod(socket_directory_.c_str(), S_IRWXU | S_IRWXG), 0);

    g_AcceptedAddress.clear();
    EXPECT_FALSE(SendWhilePolling(receiver, "test.example", endpoint_));
    EXPECT_TRUE(g_AcceptedAddress.empty());
}

TEST_F(ConnectIpcLinux, PreservesAnActiveSocketAndReplacesItAfterAnUncleanExit)
{
    connect_link::ConnectReceiver receiver;
    connect_link::ConnectReceiver duplicate;
    ASSERT_TRUE(receiver.Start(AcceptAddress, endpoint_));
    EXPECT_TRUE(std::filesystem::is_socket(socket_directory_ / "connect.sock"));
    EXPECT_FALSE(duplicate.Start(AcceptAddress, endpoint_));
    EXPECT_TRUE(SendWhilePolling(receiver, "test.example", endpoint_));
    receiver.Stop();
    EXPECT_TRUE(duplicate.Start(AcceptAddress, endpoint_));
    duplicate.Stop();

    pid_t child = fork();
    if (child == 0)
    {
        _exit(duplicate.Start(AcceptAddress, endpoint_) ? 0 : 1);
    }
    EXPECT_GT(child, 0);
    if (child > 0)
    {
        int status = 0;
        EXPECT_EQ(waitpid(child, &status, 0), child);
        EXPECT_TRUE(WIFEXITED(status));
        EXPECT_EQ(WEXITSTATUS(status), 0);
        EXPECT_TRUE(std::filesystem::is_socket(socket_directory_ / "connect.sock"));
        EXPECT_TRUE(receiver.Start(AcceptAddress, endpoint_));
        EXPECT_TRUE(SendWhilePolling(receiver, "test.example", endpoint_));
        receiver.Stop();
    }
}
