#include "url_protocol.h"

#include <chrono>
#include <filesystem>
#include <format>
#include <thread>
#include <utility>

#include <easylogging++.h>

#include <connect_link/connect_link.h>
#include <connect_link/url_protocol_registry.h>
#include <utils/platform.h>

namespace
{
    constexpr DWORD kModulePathCapacity = 32768;
    constexpr wchar_t kScheme[] = L"nextclient";
    constexpr std::wstring_view kUpdateSuffix = L"_new.exe";

#ifdef UPDATER_ENABLE
    bool InstallUpdatedLauncher(const std::filesystem::path& source, const std::filesystem::path& destination)
    {
        // The parent process can still have the stable executable open during relaunch.
        std::error_code error;
        for (int attempt = 0; attempt < 5; ++attempt)
        {
            if (attempt > 0)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }

            if (std::filesystem::copy_file(source, destination, std::filesystem::copy_options::overwrite_existing, error))
            {
                return true;
            }
        }

        LOG(WARNING) << "Cannot install the updated launcher: " << error.message();
        return false;
    }
#endif
} // namespace

std::string_view url_protocol::GetMessageLanguage()
{
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN ? "russian" : "english";
}

std::optional<url_protocol::LaunchArguments> url_protocol::ParseLaunchArguments(std::wstring_view arguments)
{
    std::optional<std::wstring_view> url = connect_link::FindLaunchUrl(arguments);
    if (!url)
    {
        return LaunchArguments{GetCommandLineA(), std::nullopt};
    }

    std::optional<std::string> address = connect_link::ParseConnectUrl(*url);
    if (!address)
    {
        return std::nullopt;
    }

    return LaunchArguments{std::format("\"{}\"", GetCurrentProcessPath().string()), std::move(address)};
}

void url_protocol::RegisterLauncher()
{
    std::wstring executable(kModulePathCapacity, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, executable.data(), kModulePathCapacity);
    if (length == 0 || length == kModulePathCapacity)
    {
        LOG(WARNING) << "Cannot get the executable path for NextClient URL registration.";
        return;
    }

    executable.resize(length);
    if (executable.ends_with(kUpdateSuffix))
    {
#ifdef UPDATER_ENABLE
        std::wstring stable = executable.substr(0, executable.size() - kUpdateSuffix.size()) + L".exe";
        if (!InstallUpdatedLauncher(executable, stable))
        {
            return;
        }

        executable = std::move(stable);
#else
        return;
#endif
    }
#ifdef UPDATER_ENABLE
    else
    {
        std::filesystem::path staged = std::filesystem::path(executable).replace_extension();
        staged += kUpdateSuffix;
        std::error_code error;
        std::filesystem::remove(staged, error);
        if (error)
        {
            LOG(WARNING) << "Cannot remove the previous launcher update: " << error.message();
        }
    }
#endif

    std::wstring command = std::format(L"\"{}\" {} \"%1\"", executable, connect_link::kLaunchSwitch);
    std::wstring icon = std::format(L"\"{}\",0", executable);
    std::wstring application_name = std::format(L"NextClient ({})", executable);
    LSTATUS status = connect_link::RegisterUrlProtocol(kScheme, L"URL:NextClient Protocol", command, icon, application_name);

    if (status != ERROR_SUCCESS)
    {
        LOG(WARNING) << "Cannot register the NextClient URL protocol. Registry error: " << status;
    }
}
