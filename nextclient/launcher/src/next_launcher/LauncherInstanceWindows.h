#pragma once

#include <expected>
#include <string>

#include <Windows.h>

class LauncherInstanceWindows
{
private:
    HANDLE mutex_{};
    HANDLE reservation_{};

public:
    LauncherInstanceWindows() = default;
    LauncherInstanceWindows(const LauncherInstanceWindows&) = delete;
    LauncherInstanceWindows& operator=(const LauncherInstanceWindows&) = delete;
    ~LauncherInstanceWindows();

    DWORD Acquire(const char* mutex_name, bool relaunch);
    std::expected<HANDLE, DWORD> Spawn(const std::string& application, std::string command_line) const;
};
