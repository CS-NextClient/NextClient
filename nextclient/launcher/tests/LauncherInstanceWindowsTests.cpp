#include <cstdio>
#include <format>
#include <memory>
#include <string>
#include <string_view>

#include <Windows.h>

#include "LauncherInstanceWindows.h"

namespace
{
    constexpr DWORD kTimeoutMs = 15000;
    using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;

    Handle OpenGate(const std::string& name)
    {
        return Handle(CreateEventA(nullptr, TRUE, FALSE, name.c_str()), CloseHandle);
    }

    int RunChild(const std::string& name)
    {
        Handle start = OpenGate(name + ".start");
        Handle acquired = OpenGate(name + ".acquired");
        Handle finish = OpenGate(name + ".finish");
        if (WaitForSingleObject(start.get(), kTimeoutMs) != WAIT_OBJECT_0)
        {
            return 1;
        }

        LauncherInstanceWindows instance;
        DWORD status = instance.Acquire(name.c_str(), true);
        if (status != ERROR_SUCCESS)
        {
            return static_cast<int>(status);
        }

        SetEvent(acquired.get());
        return WaitForSingleObject(finish.get(), kTimeoutMs) == WAIT_OBJECT_0 ? 0 : 3;
    }

    int RunParent(const std::string& executable, const std::string& name, std::string_view mode)
    {
        Handle ready = OpenGate(name + ".ready");
        Handle transfer = OpenGate(name + ".transfer");
        LauncherInstanceWindows instance;
        if (instance.Acquire(name.c_str(), false) != ERROR_SUCCESS)
        {
            return 0;
        }

        std::string missing = executable + ".missing";
        std::expected<HANDLE, DWORD> failed = instance.Spawn(missing, missing);
        if (failed || failed.error() != ERROR_FILE_NOT_FOUND)
        {
            return 0;
        }

        SetEvent(ready.get());
        if (WaitForSingleObject(transfer.get(), kTimeoutMs) != WAIT_OBJECT_0)
        {
            return 0;
        }

        Handle child(instance.Spawn(executable, std::format("\"{}\" child {}", executable, name)).value_or(nullptr), CloseHandle);
        if (!child)
        {
            return 0;
        }

        DWORD pid = GetProcessId(child.get());
        if (mode == "parent-crash")
        {
            ExitProcess(pid);
        }

        return static_cast<int>(pid);
    }

    bool RunCompetition(const std::string& executable, const std::string& mode)
    {
        std::string name = std::format("NextClientLauncherTest.{}.{}", GetCurrentProcessId(), mode);
        Handle ready = OpenGate(name + ".ready");
        Handle transfer = OpenGate(name + ".transfer");
        Handle start = OpenGate(name + ".start");
        Handle acquired = OpenGate(name + ".acquired");
        Handle finish = OpenGate(name + ".finish");

        LauncherInstanceWindows sender;
        Handle parent(sender.Spawn(executable, std::format("\"{}\" parent {} {}", executable, name, mode)).value_or(nullptr), CloseHandle);
        if (!parent || WaitForSingleObject(ready.get(), kTimeoutMs) != WAIT_OBJECT_0)
        {
            return false;
        }

        {
            Handle valve(OpenMutexA(SYNCHRONIZE, FALSE, name.c_str()), CloseHandle);
            if (!valve || WaitForSingleObject(valve.get(), 0) != WAIT_TIMEOUT || sender.Acquire(name.c_str(), false) != ERROR_BUSY)
            {
                return false;
            }
        }

        SetEvent(transfer.get());
        DWORD child_pid = 0;
        if (WaitForSingleObject(parent.get(), kTimeoutMs) != WAIT_OBJECT_0 || !GetExitCodeProcess(parent.get(), &child_pid) || !child_pid)
        {
            return false;
        }

        Handle child(OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, child_pid), CloseHandle);
        if (!child || sender.Acquire(name.c_str(), false) != ERROR_BUSY || sender.Acquire(name.c_str(), true) != ERROR_BUSY)
        {
            return false;
        }

        if (mode == "external-owner")
        {
            Handle external(CreateMutexA(nullptr, FALSE, name.c_str()), CloseHandle);
            if (!external || WaitForSingleObject(external.get(), 0) != WAIT_OBJECT_0)
            {
                return false;
            }

            SetEvent(start.get());
            DWORD wait = WaitForSingleObject(child.get(), kTimeoutMs);
            DWORD status = 0;
            bool failed_to_restart = wait == WAIT_OBJECT_0 && GetExitCodeProcess(child.get(), &status) && status == ERROR_TIMEOUT;
            ReleaseMutex(external.get());
            SetEvent(finish.get());
            return failed_to_restart && WaitForSingleObject(acquired.get(), 0) == WAIT_TIMEOUT &&
                   sender.Acquire(name.c_str(), false) == ERROR_SUCCESS;
        }

        if (mode == "child-crash")
        {
            if (!TerminateProcess(child.get(), 3))
            {
                return false;
            }
        }
        else
        {
            SetEvent(start.get());
            if (WaitForSingleObject(acquired.get(), kTimeoutMs) != WAIT_OBJECT_0 || sender.Acquire(name.c_str(), false) != ERROR_BUSY)
            {
                return false;
            }

            SetEvent(finish.get());
        }

        DWORD status = 0;
        return WaitForSingleObject(child.get(), kTimeoutMs) == WAIT_OBJECT_0 && GetExitCodeProcess(child.get(), &status) &&
               status == (mode == "child-crash" ? 3u : 0u) && sender.Acquire(name.c_str(), false) == ERROR_SUCCESS;
    }
} // namespace

int main(int argc, char** argv)
{
    char executable[MAX_PATH]{};
    if (!GetModuleFileNameA(nullptr, executable, MAX_PATH))
    {
        return 1;
    }

    if (argc == 3 && std::string_view(argv[1]) == "child")
    {
        return RunChild(argv[2]);
    }
    if (argc == 4 && std::string_view(argv[1]) == "parent")
    {
        return RunParent(executable, argv[2], argv[3]);
    }

    for (const char* mode : {"relaunch", "parent-crash", "child-crash", "external-owner"})
    {
        if (!RunCompetition(executable, mode))
        {
            std::fprintf(stderr, "Failed launcher handoff: %s\n", mode);
            return 1;
        }
        std::printf("Passed launcher handoff: %s\n", mode);
    }
    return 0;
}
