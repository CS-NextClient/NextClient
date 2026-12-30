#include "ClientLauncher.h"

#include <clocale>
#include <cstdio>
#include <filesystem>
#include <format>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#ifndef _WIN32
#include <cstdlib>
#endif

#include <easylogging++.h>
#include <magic_enum/magic_enum.hpp>
#include <IGameUIFuncs.h>
#include <SDL_hints.h>
#include <SDL_messagebox.h>
#include <SDL_video.h>

#ifdef SENTRY_ENABLE
#include <sentry.h>
#endif

#ifdef UPDATER_ENABLE
#include <updater_gui_app/updater_gui_app.h>
#endif

#include <connect_link/ConnectReceiver.h>
#include <connect_link/connect_link.h>
#include <nitroapi/NitroApiInterface.h>
#include <nitro_utils/config_utils.h>
#include <nitro_utils/string_utils.h>
#include <ncl_perf/profiler.h>
#include <utils/platform.h>
#include <next_launcher/version.h>
#include <next_launcher/video_settings.h>
#include <steam_api_proxy/next_steam_api_proxy.h>

#include "Analytics.h"
#include "DefaultUserInfo.h"
#include "RegistryUserStorage.h"
#include "EngineCommons.h"
#include "EngineSession.h"
#include "exception_handler.h"
#include "launcher_message.h"
#include "url_protocol.h"
#ifdef _WIN32
#include "taskbar_icon.h"
#endif

static const char* NITRO_API_LOG_TAG = "launcher";

namespace
{
    constexpr next_launcher::LauncherMessage kWindowedRestartMessage{
        "GameUI_BorderlessWindowedRestart",
        "Borderless fullscreen is unavailable at this resolution on this graphics driver. The game will restart in a window."
    };
    constexpr next_launcher::LauncherMessage kWindowedNextLaunchMessage{
        "GameUI_BorderlessWindowedNextLaunch",
        "Error initializing Main frame buffer. Borderless fullscreen is unavailable. The next launch will use windowed mode."
    };
    constexpr next_launcher::LauncherMessage kRecoverySaveFailedMessage{
        "GameUI_BorderlessRecoverySaveFailed",
        "Borderless fullscreen is unavailable. The launcher could not save recovery settings to user_game_config.ini."
    };
    constexpr next_launcher::LauncherMessage kConnectRejectedMessage{"NextClient_ConnectLinkRejected", ""};

    constexpr next_launcher::LauncherMessage kConnectRestartedMessage{
        "NextClient_ConnectLinkRestarted", "After the game restarts, open the server link again."
    };

    std::string LoadConnectMessage(const next_launcher::LauncherMessage& message)
    {
        std::filesystem::path resources = GetCurrentProcessDirectoryAbsoulute() / "cstrike/resource";
        std::string_view language = url_protocol::GetMessageLanguage();
        std::string text = next_launcher::LoadLauncherMessage(resources, language, message);
        if (text.empty() && language != "english")
        {
            return next_launcher::LoadLauncherMessage(resources, "english", message);
        }

        return text;
    }

    void SetWindowSamples(int samples)
    {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, samples > 0 ? 1 : 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, samples);
    }

    std::shared_ptr<nitroapi::Unsubscriber> SubscribeWindowMsaa(nitroapi::SDL2Data& sdl, IGameUIFuncs& video, int samples)
    {
        return sdl.SDL_CreateWindowFunc |= [&video, samples, created = false](
            const char* title, int x, int y, int width, int height, uint32_t flags, const auto& next
        ) mutable -> void* {
            if (created || !(flags & SDL_WINDOW_OPENGL))
            {
                return next->Invoke(title, x, y, width, height, flags);
            }

            // GoldSrc creates a hidden window before applying fullscreen or borderless presentation.
            int windowed = 0;
            int video_level = 0;
            video.GetCurrentRenderer(nullptr, 0, &windowed, nullptr, nullptr, &video_level);
            if (!windowed)
            {
                created = true;
                return next->Invoke(title, x, y, width, height, flags);
            }

            SetWindowSamples(video_level > 0 ? 0 : samples);
            void* window = next->Invoke(title, x, y, width, height, flags);
            SetWindowSamples(0);

            created = window != nullptr;
            // GoldSrc retries window creation with a simpler pixel format if the first request fails.
            samples = 0;
            return window;
        };
    }

#ifdef _WIN32
    std::shared_ptr<nitroapi::Unsubscriber> SubscribeSteamAuthFailureExit(nitroapi::EngineData& engine_data)
    {
        return engine_data.Sys_Error |= [](const char* error, const auto& next) {
            if (std::string_view(error) == "Failed to initalize authentication interface. Exiting...\n")
            {
                MessageBoxA(nullptr, error, "Fatal Error", MB_OK | MB_ICONERROR);

                // ExitProcess can block during DLL detach after it stops the other threads.
                TerminateProcess(GetCurrentProcess(), static_cast<UINT>(-1));
            }

            next->Invoke(error);
        };
    }
#endif
} // namespace

ClientLauncher::ClientLauncher(HINSTANCE module_instance, const char* cmd_line, std::optional<std::string> connect_address) :
    module_instance_(module_instance),
    connections_(std::move(connect_address))
{
    ProvisionDefaultConfigs();

    next_client_version_ = {
        NEXT_CLIENT_BUILD_VERSION_MAJOR,
        NEXT_CLIENT_BUILD_VERSION_MINOR,
        NEXT_CLIENT_BUILD_VERSION_PATCH,
        NEXT_CLIENT_BUILD_VERSION_PRERELEASE };

    user_storage_ = std::make_shared<RegistryUserStorage>(kNextClientRegistry);
    user_info_ = std::make_shared<DefaultUserInfo>(user_storage_);
    user_info_client_ = std::make_shared<next_launcher::UserInfoClient>(user_info_.get());
    backend_address_resolver_ = std::make_shared<BackendAddressResolver>(user_info_client_);
    analytics_ = std::make_shared<Analytics>(user_info_client_, backend_address_resolver_);
    config_provider_ = std::make_shared<nitro_utils::FileConfigProvider>("user_game_config.ini");

    hl_registry_ = std::make_shared<CRegistry>(kHlRegistry);
    hl_registry_->Init();

#ifdef _WIN32
    is_relaunch_ = GetEnvironmentVariableA(kRelaunchEnvVar, nullptr, 0) > 0;
#else
    is_relaunch_ = getenv(kRelaunchEnvVar) != nullptr;
#endif

    if (is_relaunch_)
    {
        LOG(INFO) << "Relaunch after restart";
    }

    InitializeCmdLine(cmd_line);


#ifndef _WIN32
    global_lock_acquired_ = instance_.Acquire("/tmp/ValveHalfLifeLauncherMutex.lock", is_relaunch_);
#endif
    g_SaveFullDumps = cmd_line_->CheckParm("-fulldump");
}

ClientLauncher::~ClientLauncher() = default;

#ifdef _WIN32
bool ClientLauncher::SpawnNextProcess(const NextProcess& process) const
{
    std::expected<HANDLE, DWORD> child = instance_.Spawn(process.application, process.command_line);
    if (!child)
    {
        LOG(ERROR) << "Cannot launch " << process.application << ": " << GetWinErrorString(child.error());
        return false;
    }

    CloseHandle(*child);
    return true;
}
#else
bool ClientLauncher::SpawnNextProcess(const NextProcess& process) const
{
    std::expected<pid_t, int> child = instance_.Spawn(process.application, process.command_line);
    if (!child)
    {
        LOG(ERROR) << "Cannot launch " << process.application << ": " << GetWinErrorString(child.error());
    }

    return child.has_value();
}
#endif

bool ClientLauncher::Run()
{
#ifdef _WIN32
    DWORD lock_status = instance_.Acquire("ValveHalfLifeLauncherMutex", is_relaunch_);
    if (lock_status != ERROR_SUCCESS && lock_status != ERROR_BUSY)
    {
        std::string message = lock_status == ERROR_TIMEOUT
            ? "NextClient could not restart because another process is still holding the game launcher mutex. Close the other game and start NextClient again."
            : std::format("NextClient could not acquire the game launcher mutex. {}", GetWinErrorString(lock_status));
        LOG(ERROR) << message;
        MessageBoxA(nullptr, message.c_str(), kErrorTitle, MB_OK | MB_ICONERROR | MB_DEFAULT_DESKTOP_ONLY);
        return false;
    }

    global_lock_acquired_ = lock_status == ERROR_SUCCESS;
#endif

    LOG(INFO) << "Branch: " << user_info_client_->GetUpdateBranch();

    if (config_provider_->GetValueInt("create_console_window", 0))
        CreateConsoleWindowAndRedirectOutput();

    InitializeSentry();
    InitializeAnalytics();
    FixScreenResolution();

    analytics_->SendAnalyticsEvent("startup_init");

    const std::optional<std::string>& connect_address = connections_.get_startup_address();
    if (!global_lock_acquired_ && (connect_address || !cmd_line_->FindParameterValue("-hijack")))
    {
        bool sent = connect_address && connect_link::SendToRunningClient(*connect_address);
        if (!sent)
        {
            if (connect_address)
            {
                std::string message = LoadConnectMessage(kConnectRejectedMessage);
                if (!message.empty())
                {
                    message += "\n\n";
                }
                message += std::format("connect {}", *connect_address);

#ifdef _WIN32
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, kErrorTitle, message.c_str(), nullptr);
#else
                fprintf(stderr, "%s: %s\n", kErrorTitle, message.c_str());
#endif
            }
            else
            {
#ifdef _WIN32
                MessageBoxA(
                    nullptr,
                    "The game could not be started because it is already running.\n"
                    "If it is not, then end the process in the task manager.",
                    kErrorTitle,
                    MB_OK | MB_ICONERROR | MB_DEFAULT_DESKTOP_ONLY
                );
#else
                fprintf(stderr, "%s: The game could not be started because it is already running.\n", kErrorTitle);
#endif
            }
        }

        UninitializeAnalytics();
        UninitializeSentry();
        return !connect_address || sent;
    }

    analytics_->SendAnalyticsEvent("startup_init_post_mutex");

#ifdef _WIN32
    if (global_lock_acquired_)
    {
        url_protocol::RegisterLauncher();
    }
#endif

    // Older launchers set NEXTCLIENT_RELAUNCH during self-update without adding engine defaults.
    PrepareEngineCommandLine();

    UpdaterDoneStatus updater_done = RunStartupUpdater();
    EngineSessionResult run_result = EngineSessionResult::Exit;

    if (updater_done == UpdaterDoneStatus::RunGame)
    {
        run_result = RunEngine();

        if (run_result == EngineSessionResult::Restart)
        {
            next_process_ = BuildRestartProcess();
        }
    }

    UninitializeAnalytics();
    UninitializeSentry();

    if (updater_done == UpdaterDoneStatus::RunNewGame)
    {
        next_process_ = BuildNewGameProcess();
    }

    if (next_process_)
    {
#ifdef _WIN32
        SetEnvironmentVariableA(kRelaunchEnvVar, "1");
#else
        setenv(kRelaunchEnvVar, "1", 1);
#endif
        if (connections_.get_startup_address())
        {
            std::string message = LoadConnectMessage(kConnectRestartedMessage);
#ifdef _WIN32
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, kErrorTitle, message.c_str(), nullptr);
#else
            fprintf(stderr, "%s: %s\n", kErrorTitle, message.c_str());
#endif
        }
    }

    return run_result != EngineSessionResult::Failed && !connections_.HasStartupFailure();
}

UpdaterDoneStatus ClientLauncher::RunStartupUpdater()
{
#ifdef UPDATER_ENABLE
    UpdaterFlags updater_flags{};
    if (global_lock_acquired_ && !cmd_line_->FindParameterValue("-noupdate"))
    {
        updater_flags |= UpdaterFlags::Updater;
    }

    auto [updater_done, available_branches] = RunUpdater(updater_flags);
    available_branches_ = available_branches;

    return updater_done;
#else
    return UpdaterDoneStatus::RunGame;
#endif
}

ClientLauncher::NextProcess ClientLauncher::BuildRestartProcess()
{
    std::string application = GetCurrentProcessPath().string();
    std::string command_line = cmd_line_->GetCmdLine();

    if (!cmd_line_->FindParameterValue("-noupdate"))
    {
        command_line += " -noupdate";
    }

    return { application, command_line };
}

ClientLauncher::NextProcess ClientLauncher::BuildNewGameProcess()
{
    std::string application = GetCurrentProcessPath()
        .filename()
        .replace_extension("")
        .string() + "_new.exe";

    std::string command_line = cmd_line_->GetCmdLine();

    if (!cmd_line_->FindParameterValue("-noupdate"))
    {
        command_line += " -noupdate";
    }

    return { application, command_line };
}

ClientLauncher::EngineSessionResult ClientLauncher::RunEngine()
{
    analytics_->SendAnalyticsEvent("startup_run_engine");

    CheckVideoModeCrash();

    auto [nitro_api, nitro_api_module] = LoadModule<nitroapi::NitroApiInterface>("nitro_api2.dll", NITROAPI_INTERFACE_VERSION);
    if (nitro_api == nullptr)
    {
        return EngineSessionResult::Failed;
    }

    auto [filesystem, filesystem_module] = LoadModule<IFileSystem>("FileSystem_Proxy.dll", FILESYSTEM_INTERFACE_VERSION);
    if (filesystem == nullptr)
    {
        return EngineSessionResult::Failed;
    }

    auto [engine_mini, engine_mini_module] = LoadModule<EngineMiniInterface>("next_engine_mini.dll", ENGINE_MINI_INTERFACE_VERSION);
    if (engine_mini == nullptr)
    {
        return EngineSessionResult::Failed;
    }

    auto [client_mini, client_mini_module] = LoadModule<ClientMiniInterface>("cstrike/cl_dlls/client_mini.dll", CLIENT_MINI_INTERFACE_VERSION);
    if (client_mini == nullptr)
    {
        return EngineSessionResult::Failed;
    }

    auto [gameui_next, gameui_next_module] = LoadModule<IGameUINext>(kGameUiDll, GAMEUI_NEXT_INTERFACE_VERSION);
    if (gameui_next == nullptr)
    {
        return EngineSessionResult::Failed;
    }

    CSysModule* steam_proxy = LoadSteamProxy();
    if (!steam_proxy)
    {
        return EngineSessionResult::Failed;
    }

    filesystem->Mount();
    filesystem->AddSearchPath("", "ROOT");

    nitro_api->WriteLog(NITRO_API_LOG_TAG, sentry_init_log_.c_str());
    nitro_api->SetSEHCallback(ExceptionHandler);
    ncl_perf::Profiling_Start();

    EngineSession session(*config_provider_, *cmd_line_, steam_proxy);
    nitro_api->Initialize(&session.command_line, filesystem, hl_registry_.get());
    SubscribeEngineHooks(session, *nitro_api);

    auto [engine, engine_module] = LoadModule<IEngineAPI>(kEngineDll, VENGINE_LAUNCHER_API_VERSION);
    if (engine == nullptr)
    {
        session.Unsubscribe();
        ncl_perf::Profiling_Stop();
        return EngineSessionResult::Failed;
    }

    SubscribeVideoHooks(session, *nitro_api, engine_module);
    SubscribeConnectHooks(session, *nitro_api, *engine_mini);

    std::string versions = CreateVersionsString(nitro_api, engine_mini, client_mini, gameui_next);
    nitro_api->WriteLog(NITRO_API_LOG_TAG, versions.c_str());

    client_mini->Init(nitro_api);
    engine_mini->Init(nitro_api, next_client_version_, analytics_.get());

    EngineCommons::Init(nitro_api, user_info_client_, versions, available_branches_);

#ifdef _WIN32
    // The client and engine fatal shutdown handlers must run before process termination.
    session.unsubscribers.emplace_back(SubscribeSteamAuthFailureExit(*nitro_api->GetEngineData()));
#endif

    EngineRunResult result = RunEngineMainLoop(session, *engine, filesystem_module);
    EngineCommons::Reset();

    LOG(INFO) << "IEngineAPI::Run done";
    analytics_->AddBreadcrumb("Info", std::format("IEngineAPI::Run done, result: {}", (int)result).c_str());

    client_mini->Uninitialize();
    engine_mini->Uninitialize();
    filesystem->Unmount();
    session.Unsubscribe();

    nitro_api->UnInitialize();
    ncl_perf::Profiling_Stop();

    Sys_UnloadModule(client_mini_module);
    Sys_UnloadModule(engine_mini_module);
    Sys_UnloadModule(engine_module);
    Sys_UnloadModule(gameui_next_module);
    Sys_UnloadModule(filesystem_module);
    Sys_UnloadModule(nitro_api_module);

    EngineSessionResult session_result = FinishEngineSession(session, result);
    if (session_result == EngineSessionResult::Restart)
    {
        cmd_line_->ApplyRestartArguments(session.post_restart_cmd_line);
    }

    return session_result;
}

CSysModule* ClientLauncher::LoadSteamProxy()
{
    CSysModule* module = Sys_LoadModule("steam_api.dll");
    if (!module)
    {
        ReportModuleLoadError("Module steam_api.dll not found");
        return nullptr;
    }

    auto set_handler = reinterpret_cast<NextSteamProxy_SetSEHFunc>(
        GetProcAddress(reinterpret_cast<HMODULE>(module), "NextSteamProxy_SetSEH")
    );
    if (!set_handler)
    {
        ReportModuleLoadError(
            "NextSteamProxy_SetSEH not found in steam_api.dll.\n"
            "Make sure you use the steam_api.dll from NextClient and not the original steam_api.dll"
        );
        return nullptr;
    }

    set_handler(ExceptionHandler);
    return module;
}

void ClientLauncher::ReportModuleLoadError(const std::string& error)
{
    analytics_->SendCrashMonitoringEvent("LoadModule Error", error.c_str(), true);
#ifdef _WIN32
    MessageBoxA(nullptr, error.c_str(), kErrorTitle, MB_OK | MB_ICONERROR | MB_DEFAULT_DESKTOP_ONLY);
#else
    fprintf(stderr, "%s: %s\n", kErrorTitle, error.c_str());
#endif
}

void ClientLauncher::SubscribeEngineHooks(EngineSession& session, nitroapi::NitroApiInterface& api)
{
    nitroapi::EngineData& engine_data = *api.GetEngineData();
    session.unsubscribers.emplace_back(engine_data.Sys_Error |= [this, &session](const char* error, const auto& next) {
        session.connect_receiver.Stop();
        if (session.recovery.IsFramebufferError(error))
        {
            // Sys_Error terminates the process before the engine can execute recovery commands.
            bool saved = session.recovery.SaveWindowedModeForNextLaunch();
            session.recovery_message = session.LoadMessage(saved ? kWindowedNextLaunchMessage : kRecoverySaveFailedMessage);
            Sys_ErrorHandler(session.recovery_message.c_str());

            // The original variadic Sys_Error treats its argument as a printf format.
            nitro_utils::replace_all(session.recovery_message, "%", "%%");
            next->Invoke(session.recovery_message.c_str());
            return;
        }

        Sys_ErrorHandler(error);
        next->Invoke(error);
    });

    session.unsubscribers.emplace_back(api.GetClientData()->HUD_Init += [this] {
        HUD_InitHandler();
    });

#ifdef _WIN32
    session.unsubscribers.emplace_back(
        engine_data.Sys_InitGame += [](char* lpOrgCmdLine, char* pBaseDir, void* pwnd, int bIsDedicated, bool ret) {
            if (ret)
            {
                HWND hwnd = FindCurrentProcessSDLWindow();
                if (hwnd)
                {
                    SetTaskbarIcon(hwnd);
                }
            }
        }
    );
#else
    // The Windows engine finds cl_dlls/GameUI.dll through the filesystem, so the
    // mod's copy wins. hw.so hardcodes Valve's one instead - point it at ours.
    session.unsubscribers.emplace_back(
        engine_data.Sys_LoadModule |= [](const char* module_name, const auto& next) {
            if (std::string_view(module_name) == "valve/cl_dlls/gameui.so")
            {
                return next->Invoke(kGameUiDll);
            }

            return next->Invoke(module_name);
        }
    );

    // steamclient.so puts LC_ALL=C into the environment before Sys_InitGame, so everything that
    // later calls setlocale(..., "") ends up in C, and Sys_InitGame then shows a blocking warning
    // unless the locale is exactly en_US.UTF-8. Put back what hl_linux sets: it keeps UTF-8
    // character classes for non-ASCII text and parses numbers like C.
    session.unsubscribers.emplace_back(
        engine_data.Sys_InitGame |= [](char* lpOrgCmdLine, char* pBaseDir, void* pwnd, int bIsDedicated, const auto& next) {
            setenv("LC_ALL", "en_US.UTF-8", 1);
            setlocale(LC_ALL, "en_US.UTF-8");
            return next->Invoke(lpOrgCmdLine, pBaseDir, pwnd, bIsDedicated);
        }
    );
#endif
}

void ClientLauncher::SubscribeConnectHooks(
    EngineSession& session, nitroapi::NitroApiInterface& api, EngineMiniInterface& engine_mini
)
{
    nitroapi::EngineData& engine_data = *api.GetEngineData();
    nitroapi::ClientData& client_data = *api.GetClientData();
    connect_link::QueueClientCommand queue = [&engine_mini](const char* command) {
        return engine_mini.QueueClientCommand(command);
    };
    auto accept = [this, &session, &engine_data, queue](std::string address) {
        return connections_.Receive(address, queue, session.IsReadyToConnect(*engine_data.eng));
    };

    if (global_lock_acquired_)
    {
        session.unsubscribers.emplace_back(client_data.HUD_Init += [&session, accept] {
            if (!session.connect_receiver.Start(accept))
            {
                LOG(WARNING) << "Could not start the NextClient connection link receiver";
            }
        });
        session.unsubscribers.emplace_back(client_data.HUD_Shutdown += [&session] { session.connect_receiver.Stop(); });
    }

    // CEngine updates GetQuitting() after Host_Frame returns.
    session.unsubscribers.emplace_back(engine_data.Host_Frame += [this, &session, &engine_data, queue](float, int, int*, int result) {
        connections_.SetHostFrameResult(result);
        if (auto rejected = connections_.SubmitStartup(queue, session.IsReadyToConnect(*engine_data.eng)))
        {
            LOG(WARNING) << "Client command buffer rejected connect " << *rejected;
            std::string message = session.LoadMessage(kConnectRejectedMessage);
            if (message.empty())
            {
                message = "NextClient could not queue the connection request.";
            }

            message += std::format("\nconnect {}\n", *rejected);
            engine_data.cl_enginefunc->pfnConsolePrint(message.c_str());
        }

        session.connect_receiver.Poll();
    });
}

void ClientLauncher::SubscribeVideoHooks(EngineSession& session, nitroapi::NitroApiInterface& api, CSysModule* engine_module)
{
    IGameUIFuncs* video = static_cast<IGameUIFuncs*>(Sys_GetFactory(engine_module)(IGAMEUIFUNCS_NAME, nullptr));
    if (session.msaa_samples != video_settings::kDefaultMsaaSamples)
    {
        nitroapi::SDL2Data* sdl = api.GetSDL2Data();
        if (sdl && sdl->SDL_CreateWindowFunc.GetHook() && video)
        {
            session.unsubscribers.emplace_back(SubscribeWindowMsaa(*sdl, *video, session.msaa_samples));
        }
    }

    nitroapi::EngineData& engine_data = *api.GetEngineData();
    if (session.screen_mode == video_settings::ScreenMode::Borderless)
    {
        SubscribeBorderlessHooks(session, engine_data);
    }
    else if (session.screen_mode == video_settings::ScreenMode::Windowed && video && session.recovery.is_level_pending())
    {
        session.restore_windowed_video_level = true;
        session.unsubscribers.emplace_back(engine_data.Host_FrameInternal += [video, &engine_data, &session](float) {
            if (!session.recovery.is_level_pending())
            {
                return;
            }

            int level = 0;
            video->GetCurrentRenderer(nullptr, 0, nullptr, nullptr, nullptr, &level);
            if (const char* command = session.recovery.OnWindowedFrame(level))
            {
                engine_data.cl_enginefunc->pfnClientCmd(command);
            }
        });
    }
}

void ClientLauncher::SubscribeBorderlessHooks(EngineSession& session, nitroapi::EngineData& engine_data)
{
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    auto* hook = engine_data.GL_SetMode.GetHook();
    if (hook && hook->GetOriginalFunctionAddress())
    {
        auto set_mode =
            [&session](void* window, HDC* dc, HGLRC* context, const char* driver, const char* cmd_line, const auto& next) {
                session.recovery.BeginModeSetup();
                goldsrc::qboolean result = next->Invoke(window, dc, context, driver, cmd_line);

                // GoldSrc can report success after falling back to an exclusive display mode.
                uint32_t flags = result ? SDL_GetWindowFlags(static_cast<SDL_Window*>(window)) : 0;
                session.recovery.FinishModeSetup((flags & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP);
                return result;
            };
        session.unsubscribers.emplace_back(engine_data.GL_SetMode |= set_mode);
    }

    auto after_init = [this, &session, &engine_data](char*, char*, void*, int, bool initialized) {
        if (!initialized)
        {
            if (session.recovery.get_mode_status() == video_settings::BorderlessRecovery::ModeStatus::Unavailable)
            {
                bool saved = session.recovery.SaveWindowedModeForNextLaunch();
                session.recovery_message = session.LoadMessage(saved ? kWindowedRestartMessage : kRecoverySaveFailedMessage);
                session.video_failure_result = saved ? EngineSessionResult::Restart : EngineSessionResult::Failed;
            }

            return;
        }

        if (session.recovery.get_mode_status() == video_settings::BorderlessRecovery::ModeStatus::DesktopFullscreen)
        {
            return;
        }

        // GoldSrc rebuilds the startup command buffer before the first frame.
        session.unsubscribers.emplace_back(engine_data.Host_FrameInternal += [this, &engine_data, &session](float) {
            if (session.recovery_message.empty())
            {
                RecoverBorderlessMode(session, *engine_data.cl_enginefunc);
            }
        });
    };
    session.unsubscribers.emplace_back(engine_data.Sys_InitGame += after_init);
}

EngineRunResult ClientLauncher::RunEngineMainLoop(EngineSession& session, IEngineAPI& engine, CSysModule* filesystem_module)
{
    LOG(INFO) << "Engine command line: '" << session.command_line.GetCmdLine() << "'";

    LOG(INFO) << "IEngineAPI::Run";
    analytics_->AddBreadcrumb("Info", "IEngineAPI::Run");

#ifdef _WIN32
    std::string base_dir;
#else
    // Unlike hw.dll, hw.so doesn't work out the game directory by itself; Valve's
    // own hl_linux passes it in here
    std::string base_dir = GetCurrentProcessDirectoryAbsoulute().string();
#endif

    return engine.Run(
        module_instance_,
        base_dir.c_str(),
        session.command_line.GetCmdLine(),
        session.post_restart_cmd_line,
        Sys_GetFactoryThis(),
        Sys_GetFactory(filesystem_module)
    );
}

ClientLauncher::EngineSessionResult ClientLauncher::FinishEngineSession(EngineSession& session, EngineRunResult result)
{
    if (!session.recovery_message.empty())
    {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, kErrorTitle, session.recovery_message.c_str(), nullptr);
    }

    if (!session.recovery.ClearAppliedLevel())
    {
        LOG(WARNING) << "Could not clear the restored video detail level in " << config_provider_->get_file_path();
    }

    config_provider_->ReloadFromFile();

    if (session.video_failure_result)
    {
        return *session.video_failure_result;
    }

    switch (result)
    {
        case ENGRUN_QUITTING:
            return EngineSessionResult::Exit;
        case ENGRUN_UNSUPPORTED_VIDEOMODE:
            return OnVideoModeFailed() ? EngineSessionResult::Restart : EngineSessionResult::Failed;
        default:
            return EngineSessionResult::Restart;
    }
}

void ClientLauncher::PrepareEngineCommandLine()
{
    if (!cmd_line_->FindParameterValue("-game"))
    {
        cmd_line_->AppendParm("-game", "cstrike");
    }

    // disable glBlitFramebuffer feature, because this makes blackscreen on some Nvidia GPU when enables MSSA technology
    if (!cmd_line_->FindParameterValue("-nodirectblit") && !cmd_line_->FindParameterValue("-directblit"))
    {
        cmd_line_->AppendParm("-nodirectblit", nullptr);
    }

    if (!cmd_line_->FindParameterValue("-num_edicts"))
    {
        cmd_line_->AppendParm("-num_edicts", "4096");
    }
}

#ifdef UPDATER_ENABLE
UpdaterResult ClientLauncher::RunUpdater(UpdaterFlags updater_flags)
{
    LOG(INFO) << "Start the Updater GUI App";
    analytics_->SendAnalyticsEvent("startup_run_updater");

    UpdaterResult result = RunUpdaterGuiApp(
        user_info_client_,
        user_storage_,
        analytics_,
        updater_flags,
        config_provider_->GetValueString("language", "english"),
        [this](NextUpdaterEvent event) {
            analytics_->SendAnalyticsLog(AnalyticsLogType::Error, std::format("updater error, state: {}, error: {}", magic_enum::enum_name(event.state), event.error_description).c_str());
        },
        backend_address_resolver_);

    LOG(INFO) << "Updater GUI App result: " << magic_enum::enum_name(result.done_status);

    return result;
}
#endif

void ClientLauncher::CreateConsoleWindowAndRedirectOutput()
{
#ifdef _WIN32
    AllocConsole();

    CPINFOEXA cp_info;
    if (GetCPInfoExA(CP_ACP, 0, &cp_info))
        SetConsoleOutputCP(cp_info.CodePage);

    FILE* dummy_file;
    freopen_s(&dummy_file, "CONOUT$", "w", stdout);
    freopen_s(&dummy_file, "CONOUT$", "w", stderr);
#endif
    // No console to allocate outside Windows - a Linux launch already has stdout/
    // stderr attached to whatever terminal (or none) started it.
}

void ClientLauncher::RecoverBorderlessMode(EngineSession& session, goldsrc::cl_enginefunc_t& engine)
{
    bool saved = session.recovery.SaveWindowedMode();
    session.recovery_message = session.LoadMessage(saved ? kWindowedRestartMessage : kRecoverySaveFailedMessage);
    LOG(WARNING) << session.recovery_message;

    if (!saved)
    {
        session.video_failure_result = EngineSessionResult::Failed;
        engine.pfnClientCmd("quit\n");
        return;
    }

    int detail = config_provider_->GetValueInt(video_settings::kBorderlessVideoLevelKey, -1);
    if (detail >= 0)
    {
        engine.pfnClientCmd(detail ? "_set_vid_level 1\n" : "_set_vid_level 0\n");
    }

    engine.pfnClientCmd("_setrenderer gl windowed\n");
    engine.pfnClientCmd("_restart\n");
}

bool ClientLauncher::OnVideoModeFailed()
{
    hl_registry_->WriteInt("ScreenBPP", 32);
    hl_registry_->WriteInt("ScreenWidth", kDefaultWidth);
    hl_registry_->WriteInt("ScreenHeight", kDefaultHeight);
    hl_registry_->WriteString("EngineDLL", "hw.dll");

#ifdef _WIN32
    return MessageBoxA(
        NULL,
        "The specified rendering mode is not supported.\n"
        "Restart the game?",
        kErrorTitle,
        MB_OKCANCEL | MB_ICONERROR | MB_ICONQUESTION | MB_DEFAULT_DESKTOP_ONLY) == IDOK;
#else
    if (is_relaunch_)
    {
        fprintf(stderr, "%s: The specified rendering mode is not supported after restart.\n", kErrorTitle);
        return false;
    }

    fprintf(stderr, "%s: The specified rendering mode is not supported. Restarting with reset video settings.\n", kErrorTitle);
    return true;
#endif
}

void ClientLauncher::FixScreenResolution()
{
    int w = hl_registry_->ReadInt("ScreenWidth", kDefaultWidth);
    int h = hl_registry_->ReadInt("ScreenHeight", kDefaultHeight);

    if (w < kMinWidth || h < kMinHeight)
    {
        hl_registry_->WriteInt("ScreenWidth", kDefaultWidth);
        hl_registry_->WriteInt("ScreenHeight", kDefaultHeight);
    }
}

#ifdef GAMEANALYTICS_ENABLE

void ClientLauncher::InitializeAnalytics()
{
    std::string client_uid = user_info_client_->GetClientUid();

    gameanalytics::GameAnalytics::setEnabledErrorReporting(false);
    gameanalytics::GameAnalytics::disableDeviceInfo();
    gameanalytics::GameAnalytics::configureUserId(client_uid.c_str());
    gameanalytics::GameAnalytics::configureBuild(NEXT_CLIENT_BUILD_VERSION);
    gameanalytics::GameAnalytics::initialize(GAMEANALYTICS_GAME_KEY, GAMEANALYTICS_SECRET_KEY);

    analytics_->SendBranchEvent();
    analytics_->SendPrimaryBackendEvent();
    analytics_->SendActualBackendEvent();
}

void ClientLauncher::UninitializeAnalytics()
{
    gameanalytics::GameAnalytics::onQuit();
}

#else

void ClientLauncher::InitializeAnalytics() { }
void ClientLauncher::UninitializeAnalytics() { }

#endif

#ifdef SENTRY_ENABLE

void ClientLauncher::InitializeSentry()
{
    CHAR exe_file_path[MAX_PATH];
    GetModuleFileNameA(nullptr, exe_file_path, MAX_PATH);

    std::string client_uid = user_info_client_->GetClientUid();

    sentry_options_t *options = sentry_options_new();
    sentry_options_set_dsn(options, SENTRY_UPLOAD_URL);
    sentry_options_set_handler_path(options, "crashpad_handler.exe");
    sentry_options_set_database_path(options, "crashes");
    sentry_options_set_release(options, SENTRY_PROJECT_NAME "@" NEXT_CLIENT_BUILD_VERSION);
    sentry_options_set_environment(options, SENTRY_ENV);
    sentry_options_set_max_breadcrumbs(options, 100);

    sentry_options_add_attachment(options, "nitro_api.log");
    sentry_options_add_attachment(options, "setting_guard.ini");
    sentry_options_add_attachment(options, "user_game_config.ini");
    sentry_options_add_attachment(options, "launcher.log");
    sentry_options_add_attachment(options, "platform\\config\\backend.json");

    int result = sentry_init(options);

    sentry_value_t user = sentry_value_new_object();
    sentry_value_set_by_key(user, "id", sentry_value_new_string(client_uid.c_str()));
    sentry_value_set_by_key(user, "ip_address", sentry_value_new_string("{{auto}}"));
    sentry_value_set_by_key(user, "Game Dir", sentry_value_new_string(exe_file_path));
    sentry_set_user(user);

    if (result == 0)
        sentry_init_log_ = "Sentry started";
    else
        sentry_init_log_ = std::format("Sentry error: {}", GetWinErrorString(GetLastError()));

}

void ClientLauncher::UninitializeSentry()
{
    sentry_close();
}

#else

void ClientLauncher::InitializeSentry() { }
void ClientLauncher::UninitializeSentry() { }

#endif

void ClientLauncher::HUD_InitHandler()
{
    analytics_->SendAnalyticsEvent("startup_hud_init_post");
}

void ClientLauncher::InitializeCmdLine(const char* cmd_line)
{
    cmd_line_ = std::make_shared<CCommandLine>();

    if (is_relaunch_)
    {
        cmd_line_->CreateCmdLine(cmd_line);
        return;
    }

    std::string launch_parameters = config_provider_->GetValueString("launch_parameters", "");
    cmd_line_->CreateCmdLine(std::format("{} {}", cmd_line, launch_parameters).c_str());
}

void ClientLauncher::CheckVideoModeCrash()
{
    if (hl_registry_->ReadInt("CrashInitializingVideoMode", 0) == 0)
    {
        return;
    }

    hl_registry_->WriteInt("CrashInitializingVideoMode", 0);

#ifdef _WIN32
    if (MessageBoxA(
        NULL,
        "It looks like a previous attempt to run the game failed due to a rendering subsystem error.\n"
        "Reset the game resolution settings and run the game again?",
        kErrorTitle,
        MB_OKCANCEL | MB_ICONERROR | MB_ICONQUESTION | MB_DEFAULT_DESKTOP_ONLY) != IDOK)
    {
        return;
    }
#else
    // No dialog to ask outside Windows - default to resetting, same reasoning as
    // OnVideoModeFailed above.
    fprintf(stderr, "%s: Previous run crashed initializing video mode. Resetting resolution settings.\n", kErrorTitle);
#endif

    hl_registry_->WriteInt("ScreenBPP", 32);
    hl_registry_->WriteInt("ScreenWidth", kDefaultWidth);
    hl_registry_->WriteInt("ScreenHeight", kDefaultHeight);
}

void ClientLauncher::Sys_ErrorHandler(const char* error)
{
    analytics_->SendCrashMonitoringEvent("Sys_Error", error, true);

    // Sys_Error exits from inside IEngineAPI::Run, so the teardown after it never happens.
    EngineCommons::Reset();
}

std::string ClientLauncher::CreateVersionsString(nitroapi::NitroApiInterface* nitro_api,
                                                 EngineMiniInterface* engine_mini,
                                                 ClientMiniInterface* client_mini,
                                                 IGameUINext* gameui_next)
{
    char nitroapi_version[64]; nitro_api->GetVersion(nitroapi_version, sizeof(nitroapi_version));
    char engine_mini_version[64]; engine_mini->GetVersion(engine_mini_version, sizeof(engine_mini_version));
    char client_mini_version[64]; client_mini->GetVersion(client_mini_version, sizeof(client_mini_version));
    char gameui_version[64]; gameui_next->GetVersion(nullptr, nullptr, nullptr, gameui_version, sizeof(gameui_version));

    char versions[512];
    V_snprintf(versions,
               sizeof(versions),
               "nitro_api: %s\nLauncher: %s\nnext_engine_mini: %s\nclient_mini: %s\nGameUI: %s\n",
               nitroapi_version, LAUNCHER_VERSION, engine_mini_version, client_mini_version, gameui_version);

    return versions;
}

void ClientLauncher::ProvisionDefaultConfigs()
{
    namespace fs = std::filesystem;

    for (const char* target : kDefaultConfigs)
    {
        fs::path target_path(target);
        fs::path default_path = fs::path(kDefaultConfigsDir) / target_path.filename();

        std::error_code ec;
        if (fs::exists(target_path, ec))
        {
            continue;
        }

        if (!fs::exists(default_path, ec))
        {
            LOG(WARNING) << "Default config not found: " << default_path.string();
            continue;
        }

        if (fs::path parent = target_path.parent_path(); !parent.empty())
        {
            fs::create_directories(parent, ec);
        }

        if (fs::copy_file(default_path, target_path, ec))
        {
            LOG(INFO) << "Provisioned config from default: " << target;
        }
        else
        {
            LOG(WARNING) << "Failed to provision config '" << target << "': " << ec.message();
        }
    }
}
