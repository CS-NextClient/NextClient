#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <gtest/gtest.h>

#include "LauncherInstanceLinux.h"

namespace
{
    constexpr char kChildSwitch[] = "--adopt-test-lock";

    int RunChild(const char* lock_path, int gate)
    {
        pollfd ready{gate, POLLIN, 0};
        char signal{};
        if (poll(&ready, 1, 10000) != 1 || read(gate, &signal, 1) != 1)
        {
            return 1;
        }

        LauncherInstanceLinux child;
        return child.Acquire(lock_path, true) ? 0 : 1;
    }

    bool ExitedSuccessfully(pid_t child)
    {
        int status = 0;
        return waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }
} // namespace

TEST(LauncherInstanceLinuxTest, HoldsTheInstanceLockForTheSpawnedProcess)
{
    char directory[] = "/tmp/nextclient-launcher-test-XXXXXX";
    ASSERT_NE(mkdtemp(directory), nullptr);
    std::string path = std::string(directory) + "/instance.lock";

    int gate[2];
    ASSERT_EQ(pipe(gate), 0);
    std::optional<LauncherInstanceLinux> owner(std::in_place);
    ASSERT_TRUE(owner->Acquire(path.c_str(), false));
    std::string command = std::string("/proc/self/exe ") + kChildSwitch + " " + path + " " + std::to_string(gate[0]);
    std::expected<pid_t, int> spawned = owner->Spawn("/proc/self/exe", command);
    ASSERT_TRUE(spawned);
    owner.reset();
    close(gate[0]);

    pid_t contender = fork();
    ASSERT_GE(contender, 0);
    if (contender == 0)
    {
        LauncherInstanceLinux other;
        _exit(other.Acquire(path.c_str(), false) ? 1 : 0);
    }

    EXPECT_TRUE(ExitedSuccessfully(contender));
    EXPECT_EQ(write(gate[1], "x", 1), 1);
    close(gate[1]);
    EXPECT_TRUE(ExitedSuccessfully(*spawned));

    LauncherInstanceLinux successor;
    EXPECT_TRUE(successor.Acquire(path.c_str(), false));
    std::filesystem::remove_all(directory);
}

TEST(LauncherInstanceLinuxTest, LocksReadableFileLeftByAnotherUser)
{
    if (geteuid() != 0)
    {
        GTEST_SKIP() << "Switching to a second UID requires root";
    }

    char directory[] = "/tmp/nextclient-lock-owner-XXXXXX";
    ASSERT_NE(mkdtemp(directory), nullptr);
    ASSERT_EQ(chmod(directory, 0755), 0);
    std::string path = std::string(directory) + "/instance.lock";
    int file = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0644);
    ASSERT_GE(file, 0);
    ASSERT_EQ(fchmod(file, 0644), 0);
    close(file);

    pid_t child = fork();
    ASSERT_GE(child, 0);
    if (child == 0)
    {
        if (setgid(65534) != 0 || setuid(65534) != 0)
        {
            _exit(1);
        }
        LauncherInstanceLinux first;
        LauncherInstanceLinux second;
        _exit(first.Acquire(path.c_str(), false) && !second.Acquire(path.c_str(), false) ? 0 : 1);
    }
    EXPECT_TRUE(ExitedSuccessfully(child));
    std::filesystem::remove_all(directory);
}

TEST(LauncherInstanceLinuxTest, RejectsFifoWithoutWaitingForAWriter)
{
    char directory[] = "/tmp/nextclient-lock-fifo-XXXXXX";
    ASSERT_NE(mkdtemp(directory), nullptr);
    std::string path = std::string(directory) + "/instance.lock";
    ASSERT_EQ(mkfifo(path.c_str(), 0600), 0);

    pid_t child = fork();
    ASSERT_GE(child, 0);
    if (child == 0)
    {
        alarm(5);
        LauncherInstanceLinux owner;
        _exit(owner.Acquire(path.c_str(), false) ? 1 : 0);
    }
    EXPECT_TRUE(ExitedSuccessfully(child));
    std::filesystem::remove_all(directory);
}

int main(int argc, char** argv)
{
    if (argc == 4 && std::string_view(argv[1]) == kChildSwitch)
    {
        return RunChild(argv[2], std::atoi(argv[3]));
    }
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
