#include "LauncherInstanceWindows.h"

#include <memory>
#include <vector>

namespace
{
    constexpr DWORD kRelaunchMutexTimeoutMs = 5000;

    struct Reservation
    {
        LUID id;
        HANDLE volatile child_handle;
    };

    using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
    using View = std::unique_ptr<Reservation, decltype(&UnmapViewOfFile)>;

    View MapReservation(HANDLE mapping, DWORD access)
    {
        return View(static_cast<Reservation*>(MapViewOfFile(mapping, access, 0, 0, sizeof(Reservation))), UnmapViewOfFile);
    }

    bool TakeInheritedReservation(Reservation& current)
    {
        HANDLE candidate = InterlockedCompareExchangePointer(&current.child_handle, nullptr, nullptr);
        DWORD flags = 0;
        if (!candidate || !GetHandleInformation(candidate, &flags) || !(flags & HANDLE_FLAG_INHERIT))
        {
            return false;
        }

        // Handle numbers are process-local. Only the designated child inherits a handle to this same mapping.
        View inherited = MapReservation(candidate, FILE_MAP_READ);
        if (!inherited || inherited->id.HighPart != current.id.HighPart || inherited->id.LowPart != current.id.LowPart)
        {
            return false;
        }

        InterlockedExchangePointer(&current.child_handle, nullptr);
        CloseHandle(candidate);
        return true;
    }
} // namespace

LauncherInstanceWindows::~LauncherInstanceWindows()
{
    if (mutex_)
    {
        ReleaseMutex(mutex_);
        CloseHandle(mutex_);
        CloseHandle(reservation_);
    }
}

DWORD LauncherInstanceWindows::Acquire(const char* mutex_name, bool relaunch)
{
    std::string reservation_name = std::string(mutex_name) + ".NextClientReservation";
    Handle mapping(
        CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Reservation), reservation_name.c_str()), CloseHandle
    );
    bool existing = GetLastError() == ERROR_ALREADY_EXISTS;
    if (!mapping)
    {
        return GetLastError();
    }

    View state = MapReservation(mapping.get(), FILE_MAP_WRITE);
    if (!state)
    {
        return GetLastError();
    }

    if (existing)
    {
        if (!relaunch || !TakeInheritedReservation(*state))
        {
            return ERROR_BUSY;
        }
    }
    else if (!AllocateLocallyUniqueId(&state->id))
    {
        return GetLastError();
    }

    Handle mutex(CreateMutexA(nullptr, FALSE, mutex_name), CloseHandle);
    if (!mutex)
    {
        return GetLastError();
    }

    // An inherited reservation survives the parent's exit, including an abandoned Valve mutex.
    DWORD result = WaitForSingleObject(mutex.get(), relaunch ? kRelaunchMutexTimeoutMs : 0);
    if (result == WAIT_TIMEOUT)
    {
        return existing ? ERROR_TIMEOUT : ERROR_BUSY;
    }
    if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED)
    {
        return GetLastError();
    }

    mutex_ = mutex.release();
    reservation_ = mapping.release();
    return ERROR_SUCCESS;
}

std::expected<HANDLE, DWORD> LauncherInstanceWindows::Spawn(const std::string& application, std::string command_line) const
{
    STARTUPINFOEXA startup{};
    startup.StartupInfo.cb = sizeof(STARTUPINFOA);
    Handle child_mapping(nullptr, CloseHandle);
    View state(nullptr, UnmapViewOfFile);
    std::vector<unsigned char> storage;
    std::unique_ptr<_PROC_THREAD_ATTRIBUTE_LIST, decltype(&DeleteProcThreadAttributeList)> attributes(
        nullptr, DeleteProcThreadAttributeList
    );
    DWORD flags = NORMAL_PRIORITY_CLASS;

    HANDLE duplicate = nullptr;
    if (reservation_)
    {
        HANDLE process = GetCurrentProcess();
        if (!DuplicateHandle(process, reservation_, process, &duplicate, 0, TRUE, DUPLICATE_SAME_ACCESS))
        {
            return std::unexpected(GetLastError());
        }
        child_mapping.reset(duplicate);

        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        storage.resize(size);
        auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (!InitializeProcThreadAttributeList(list, 1, 0, &size))
        {
            return std::unexpected(GetLastError());
        }
        attributes.reset(list);
        if (!UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &duplicate, sizeof(duplicate), nullptr, nullptr))
        {
            return std::unexpected(GetLastError());
        }

        state = MapReservation(reservation_, FILE_MAP_WRITE);
        if (!state)
        {
            return std::unexpected(GetLastError());
        }

        InterlockedExchangePointer(&state->child_handle, duplicate);
        startup.StartupInfo.cb = sizeof(startup);
        startup.lpAttributeList = list;
        flags |= EXTENDED_STARTUPINFO_PRESENT;
    }

    PROCESS_INFORMATION child{};
    if (!CreateProcessA(
            application.c_str(),
            command_line.data(),
            nullptr,
            nullptr,
            reservation_ != nullptr,
            flags,
            nullptr,
            nullptr,
            &startup.StartupInfo,
            &child
        ))
    {
        DWORD error = GetLastError();
        if (state)
        {
            InterlockedExchangePointer(&state->child_handle, nullptr);
        }
        return std::unexpected(error);
    }

    CloseHandle(child.hThread);
    return child.hProcess;
}
