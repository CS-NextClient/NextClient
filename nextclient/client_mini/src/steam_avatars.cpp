#include "steam_avatars.h"

#ifdef _WIN32

void SteamAvatars_Init() {}

#else

#include <chrono>
#include <cstdint>
#include <mutex>
#include <unordered_map>

#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>

namespace
{
    // ISteamFriends (SteamFriends013, the version libsteam_api.so of CS 1.6 hands out) vtable slots.
    constexpr int kSlotSmallAvatar = 27;
    constexpr int kSlotMediumAvatar = 28;
    constexpr int kSlotLargeAvatar = 29;
    constexpr int kSlotRequestUserInformation = 30;

    constexpr std::chrono::seconds kRetryAfter{30};
    constexpr size_t kMaxTrackedUsers = 4096; // a server holds at most 32 players

    // i386: the methods are cdecl with `this` first; CSteamID is a trivially copyable 8-byte value.
    using AvatarFn = int (*)(void* self, uint64_t steam_id);
    using RequestUserInformationFn = bool (*)(void* self, uint64_t steam_id, bool require_name_only);

    AvatarFn g_OrigSmall = nullptr;
    AvatarFn g_OrigMedium = nullptr;
    AvatarFn g_OrigLarge = nullptr;
    RequestUserInformationFn g_RequestUserInformation = nullptr;

    std::mutex g_Mutex;
    std::unordered_map<uint64_t, std::chrono::steady_clock::time_point> g_LastRequest;

    bool IsIndividualAccount(uint64_t steam_id)
    {
        // universe 1 (public), account type 1 (individual) in the top 12 bits, non-zero account
        return (steam_id >> 52) == 0x011 && (steam_id & 0xFFFFFFFFull) != 0;
    }

    int RequestIfMissing(void* self, uint64_t steam_id, int avatar_handle)
    {
        // A positive handle is an image (Steam's default picture while it downloads, then the real
        // one); -1 means Steam is already loading it. Only 0 needs a request.
        if (avatar_handle != 0 || !IsIndividualAccount(steam_id))
            return avatar_handle;

        const auto now = std::chrono::steady_clock::now();
        {
            std::lock_guard lock(g_Mutex);
            if (g_LastRequest.size() >= kMaxTrackedUsers)
                g_LastRequest.clear();

            auto [entry, first_time] = g_LastRequest.try_emplace(steam_id, now);
            if (!first_time)
            {
                if (now - entry->second < kRetryAfter)
                    return avatar_handle;
                entry->second = now;
            }
        }

        // false = download the avatar too, not only the name
        g_RequestUserInformation(self, steam_id, false);
        return avatar_handle;
    }

    int HookSmall(void* self, uint64_t steam_id) { return RequestIfMissing(self, steam_id, g_OrigSmall(self, steam_id)); }
    int HookMedium(void* self, uint64_t steam_id) { return RequestIfMissing(self, steam_id, g_OrigMedium(self, steam_id)); }
    int HookLarge(void* self, uint64_t steam_id) { return RequestIfMissing(self, steam_id, g_OrigLarge(self, steam_id)); }

    // The vtable lives in steamclient.so's read-only data: open its pages for the write, then restore.
    bool WriteSlots(void** vtable, void* small, void* medium, void* large)
    {
        const auto page = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));
        const auto first = reinterpret_cast<uintptr_t>(&vtable[kSlotSmallAvatar]) & ~(page - 1);
        const auto last = reinterpret_cast<uintptr_t>(&vtable[kSlotLargeAvatar + 1]);
        const size_t length = last - first;

        if (mprotect(reinterpret_cast<void*>(first), length, PROT_READ | PROT_WRITE) != 0)
            return false;

        vtable[kSlotSmallAvatar] = small;
        vtable[kSlotMediumAvatar] = medium;
        vtable[kSlotLargeAvatar] = large;

        mprotect(reinterpret_cast<void*>(first), length, PROT_READ);
        return true;
    }
}

void SteamAvatars_Init()
{
    if (g_OrigMedium)
        return;

    void* steam_api = dlopen("libsteam_api.so", RTLD_NOW | RTLD_NOLOAD);
    if (!steam_api)
        return;

    auto steam_friends = reinterpret_cast<void* (*)()>(dlsym(steam_api, "SteamFriends"));
    void* friends = steam_friends ? steam_friends() : nullptr;
    dlclose(steam_api); // drops only the reference RTLD_NOLOAD added
    if (!friends)
        return;

    auto vtable = *static_cast<void***>(friends);
    if (vtable[kSlotMediumAvatar] == reinterpret_cast<void*>(&HookMedium))
        return;

    auto orig_small = reinterpret_cast<AvatarFn>(vtable[kSlotSmallAvatar]);
    auto orig_medium = reinterpret_cast<AvatarFn>(vtable[kSlotMediumAvatar]);
    auto orig_large = reinterpret_cast<AvatarFn>(vtable[kSlotLargeAvatar]);
    g_RequestUserInformation = reinterpret_cast<RequestUserInformationFn>(vtable[kSlotRequestUserInformation]);

    // the originals have to be in place before any call can land in a hook
    g_OrigSmall = orig_small;
    g_OrigLarge = orig_large;
    g_OrigMedium = orig_medium;

    if (!WriteSlots(vtable, reinterpret_cast<void*>(&HookSmall), reinterpret_cast<void*>(&HookMedium),
                    reinterpret_cast<void*>(&HookLarge)))
        g_OrigMedium = nullptr; // not patched, let a later call try again
}

#endif
