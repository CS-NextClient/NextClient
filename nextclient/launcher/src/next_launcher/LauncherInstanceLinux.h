#pragma once

#include <expected>
#include <string>

#include <sys/types.h>

class LauncherInstanceLinux
{
private:
    int lock_fd_ = -1;

public:
    LauncherInstanceLinux() = default;
    LauncherInstanceLinux(const LauncherInstanceLinux&) = delete;
    LauncherInstanceLinux& operator=(const LauncherInstanceLinux&) = delete;
    ~LauncherInstanceLinux();

    bool Acquire(const char* lock_path, bool relaunch);
    std::expected<pid_t, int> Spawn(const std::string& application, const std::string& command_line) const;
};
