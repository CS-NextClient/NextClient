#include "LauncherInstanceLinux.h"

#include <cerrno>
#include <charconv>
#include <cctype>
#include <cstdlib>
#include <string_view>
#include <vector>

#include <fcntl.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
    constexpr char kLockVariable[] = "NEXTCLIENT_RELAUNCH_LOCK_FD";
    constexpr int kLockOpenFlags = O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW;

    int TakeInheritedLock(const char* path)
    {
        const char* value = getenv(kLockVariable);
        if (!value)
        {
            return -1;
        }

        std::string_view number(value);
        int fd = -1;
        const char* end = number.data() + number.size();
        std::from_chars_result parsed = std::from_chars(number.data(), end, fd);
        bool valid_number = parsed.ec == std::errc{} && parsed.ptr == end && fd >= 0;
        unsetenv(kLockVariable);

        struct stat inherited{};
        struct stat named{};
        if (!valid_number || fstat(fd, &inherited) != 0 || !S_ISREG(inherited.st_mode) || stat(path, &named) != 0 ||
            inherited.st_dev != named.st_dev || inherited.st_ino != named.st_ino || fcntl(fd, F_SETFD, FD_CLOEXEC) != 0 ||
            flock(fd, LOCK_EX | LOCK_NB) != 0)
        {
            return -1;
        }
        return fd;
    }

    std::vector<std::string> SplitCommandLine(const std::string& command_line)
    {
        std::vector<std::string> arguments;
        std::string current;
        bool in_quotes = false;
        for (char ch : command_line)
        {
            if (ch == '"')
            {
                in_quotes = !in_quotes;
            }
            else if (!in_quotes && std::isspace(static_cast<unsigned char>(ch)))
            {
                if (!current.empty())
                {
                    arguments.push_back(current);
                    current.clear();
                }
            }
            else
            {
                current += ch;
            }
        }
        if (!current.empty())
        {
            arguments.push_back(current);
        }
        return arguments;
    }
} // namespace

LauncherInstanceLinux::~LauncherInstanceLinux()
{
    if (lock_fd_ >= 0)
    {
        close(lock_fd_);
    }
}

bool LauncherInstanceLinux::Acquire(const char* lock_path, bool relaunch)
{
    if (relaunch)
    {
        lock_fd_ = TakeInheritedLock(lock_path);
        if (lock_fd_ >= 0)
        {
            return true;
        }
    }

    int fd;
    for (;;)
    {
        fd = open(lock_path, kLockOpenFlags);
        if (fd >= 0)
        {
            break;
        }
        if (errno != ENOENT)
        {
            return false;
        }

        fd = open(lock_path, kLockOpenFlags | O_CREAT | O_EXCL, 0666);
        if (fd >= 0)
        {
            break;
        }
        if (errno != EEXIST)
        {
            return false;
        }
    }

    struct stat info{};
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || flock(fd, LOCK_EX | LOCK_NB) != 0)
    {
        close(fd);
        return false;
    }

    lock_fd_ = fd;
    return true;
}

std::expected<pid_t, int> LauncherInstanceLinux::Spawn(const std::string& application, const std::string& command_line) const
{
    std::vector<std::string> arguments = SplitCommandLine(command_line);
    std::vector<char*> argv;
    for (std::string& argument : arguments)
    {
        argv.push_back(argument.data());
    }
    argv.push_back(nullptr);

    pid_t pid{};
    if (lock_fd_ < 0)
    {
        int error = posix_spawn(&pid, application.c_str(), nullptr, nullptr, argv.data(), environ);
        if (error != 0)
        {
            return std::unexpected(error);
        }
        return pid;
    }

    std::string prefix = std::string(kLockVariable) + "=";
    std::string inherited = prefix + std::to_string(lock_fd_);
    std::vector<char*> environment;
    for (char** item = environ; *item; ++item)
    {
        if (!std::string_view(*item).starts_with(prefix))
        {
            environment.push_back(*item);
        }
    }
    environment.push_back(inherited.data());
    environment.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    int error = posix_spawn_file_actions_init(&actions);
    if (error != 0)
    {
        return std::unexpected(error);
    }
    // dup2(fd, fd) as a spawn action clears FD_CLOEXEC only in the designated child.
    error = posix_spawn_file_actions_adddup2(&actions, lock_fd_, lock_fd_);
    if (error == 0)
    {
        error = posix_spawn(&pid, application.c_str(), &actions, nullptr, argv.data(), environment.data());
    }
    posix_spawn_file_actions_destroy(&actions);
    if (error != 0)
    {
        return std::unexpected(error);
    }
    return pid;
}
