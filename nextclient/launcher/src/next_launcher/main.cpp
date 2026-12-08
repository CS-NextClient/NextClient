#ifdef _WIN32
    #include <Windows.h>
#endif

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

#include <easylogging++.h>
#include <next_launcher/version.h>
#include <taskcoro/TaskCoro.h>
#include <taskcoro/impl/TaskCoroImpl.h>
#include <utils/platform.h>

#include "ClientLauncher.h"
#include "url_protocol.h"

INITIALIZE_EASYLOGGINGPP

namespace
{
    std::shared_ptr<taskcoro::TaskCoroImpl> g_TaskCoroImpl;

    void InitializeLauncher(const std::string& log_filename)
    {
        // A protocol launch or a shortcut can supply a different working directory.
        std::error_code error;
        std::filesystem::current_path(GetCurrentProcessDirectory(), error);

        el::Configurations config;
        config.setToDefault();
        config.set(el::Level::Global, el::ConfigurationType::Filename, log_filename);
        config.set(el::Level::Global, el::ConfigurationType::MaxLogFileSize, std::to_string(MAX_LOGFILE_SIZE));
        config.set(el::Level::Global, el::ConfigurationType::Format, "%datetime [%level] %msg");
        el::Loggers::reconfigureLogger(el::base::consts::kDefaultLoggerId, config);

        LOG(INFO) << "-----------------------------------------------";
        LOG(INFO) << "Start " << GetCurrentProcessPath().filename();
        LOG(INFO) << "Version: " << NEXT_CLIENT_BUILD_VERSION;
    }

    void SetupLocale()
    {
        setlocale(LC_CTYPE, "");
        setlocale(LC_TIME, "");
        setlocale(LC_COLLATE, "");
        setlocale(LC_MONETARY, "");
    }

    void SetupTaskCoro()
    {
        g_TaskCoroImpl = std::make_shared<taskcoro::TaskCoroImpl>(std::this_thread::get_id(), false);
        taskcoro::TaskCoro::Initialize(g_TaskCoroImpl);
    }

    void ReleaseTaskCoro()
    {
        taskcoro::TaskCoro::UnInitialize();
        g_TaskCoroImpl = nullptr;
    }

    int RunLauncher(HINSTANCE module_instance, std::optional<url_protocol::LaunchArguments> launch)
    {
        if (!launch)
        {
            LOG(WARNING) << "Ignored an invalid NextClient connection link.";
            return EXIT_FAILURE;
        }

        SetupTaskCoro();
        SetupLocale();

        std::optional<ClientLauncher> launcher(
            std::in_place, module_instance, launch->command_line.c_str(), std::move(launch->connect_address)
        );
        bool success = launcher->Run();
        std::optional<ClientLauncher::NextProcess> next_process = launcher->next_process();
        if (next_process)
        {
            el::Loggers::flushAll();
            bool spawned = launcher->SpawnNextProcess(*next_process);
            success = success && spawned;
        }

        launcher.reset();
        ReleaseTaskCoro();
        LOG(INFO) << "Exit";

        return success ? EXIT_SUCCESS : EXIT_FAILURE;
    }
} // namespace

#ifdef _WIN32
int WINAPI wWinMain(_In_ HINSTANCE hInstance, _In_opt_ HINSTANCE hPrevInstance, _In_ PWSTR lpCmdLine, _In_ int nCmdShow)
{
    InitializeLauncher((GetCurrentProcessDirectoryAbsoulute() / ELPP_DEFAULT_LOG_FILE).string());

    return RunLauncher(hInstance, url_protocol::ParseLaunchArguments(lpCmdLine));
}
#else
int main(int argc, char** argv)
{
    InitializeLauncher(ELPP_DEFAULT_LOG_FILE);

    return RunLauncher(nullptr, url_protocol::ParseLaunchArguments(argc, argv));
}
#endif
