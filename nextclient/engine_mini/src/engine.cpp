#include "engine.h"

#include <IGameConsole.h>
#include <Registry.h>
#include <easylogging++.h>
#include <graphics/gl_draw.h>
#include <cvars/cvar_defaults.h>
#include <next_engine_mini/engine_mini.h>
#include <nitro_utils/PtrValidator.h>
#include <nitro_utils/poor_reflection_utils.h>
#include <nitro_utils/string_utils.h>
#include <service/matchmaking/MatchmakingService.h>
#include <service/matchmaking/MatchmakingSteamComp.h>
#include <service/discord/DiscordPresence.h>
#include <taskcoro/TaskCoro.h>
#include <taskcoro/impl/TaskCoroImpl.h>
#include <tier2/tier2.h>
#include <goldsrc/client_api.h>
#include <goldsrc/cvar.h>
#include <goldsrc/engine/client_state.h>
#include <goldsrc/engine/cmd.h>
#include <goldsrc/engine/model.h>
#include <goldsrc/engine/net.h>
#include <goldsrc/engine/server_state.h>
#include <goldsrc/engine/sound.h>
#include <goldsrc/engine/video.h>
#include <goldsrc/entity.h>
#include <goldsrc/keys.h>
#include <goldsrc/server_api.h>
#include <goldsrc/studio_api.h>
#include <goldsrc/types.h>
#include <goldsrc/view.h>
#include "graphics/render/render_device.h"

#include "common/common.h"
#include "common/net_chan.h"
#include "common/net_ws.h"
#include "common/model.h"
#include "common/zone.h"
#include "common/host.h"
#include "common/sys_dll.h"
#include "graphics/gl_local.h"
#include "graphics/detailtexture.h"
#include "graphics/color_scheme.h"
#include "graphics/text/text_render.h"
#include "graphics/text/text_surface.h"
#include "graphics/vgui2.h"
#include "graphics/preview/preview.h"
#include "graphics/preview/preview_model.h"
#include "graphics/render/StudioIntercept.h"
#include "graphics/render/model/studio_model_cache.h"
#include "graphics/render/StudioDraw.h"
#include "graphics/render/effects/studio_effects.h"
#include "graphics/render/RendererLifecycle.h"
#include "client/client.h"
#include "client/cl_demo.h"
#include "client/cl_main.h"
#include "client/download.h"
#include "client/spriteapi.h"
#include "client/ncl_entity/cl_ncl_entity_sync.h"
#include "client/ncl_entity/cl_ncl_entity_sync_overlay.h"
#include "client/ncl_entity/WeaponSyncSystem.h"
#include "client/ncl_entity/MaterialSyncSystem.h"
#include "client/cl_private_resources.h"
#include "client/cl_parsefn.h"
#include "client/cl_game.h"
#include "client/cl_string_registry.h"
#include "graphics/render/material/material_edit.h"
#include "graphics/render/render_state.h"
#include "graphics/render/render_capture.h"
#include "graphics/render/material/ServerMaterials.h"
#include "binding/jsapi/jsapi.h"
#include "common/cvar.h"
#include "service/matchmaking/sourcequery/MultiSourceQuery.h"
#include "console/ClientCommandBuffer.h"
#include "console/console.h"
#include "console/protector.h"
#include "cstrike_hack.h"
#include "client/cl_sound.h"
#include "client/ncl_entity/PlayerSyncSystem.h"
#include "performance/performance_integration.h"
#include "performance/PerformanceMonitor.h"
#include <ncl_perf/profiler.h>

NextClientVersion g_NextClientVersion;

nitroapi::NitroApiInterface* g_NitroApi;
std::shared_ptr<nitro_utils::ConfigProviderInterface> g_SettingGuard;
std::shared_ptr<nitro_utils::ConfigProviderInterface> g_UserConfig;
IRegistry* registry;
IFileSystem* g_pFileSystem;
IFileSystemNext* g_pFileSystemNext;
AnalyticsInterface* g_Analytics;
IGameUI* g_pGameUi;
IGameConsole* g_GameConsole;
IGameConsoleNext* g_GameConsoleNext;
vgui2::ILocalize* g_pLocalize;

goldsrc::cl_enginefunc_t gEngfuncs;
goldsrc::enginefuncs_t g_engfuncs;
goldsrc::modfuncs_t g_modfuncs;
goldsrc::sizebuf_t* net_message;
goldsrc::netadr_t* net_from;
int* pMsg_readcount;
double* realtime;
double* host_frametime;
goldsrc::qboolean* gfExtendedError;
char* gszDisconnectReason;
char* gDownloadFile;
goldsrc::client_state_t* cl;
client_stateex_t client_stateex;
goldsrc::cmd_source_t* cmd_source;
goldsrc::cldll_func_t cl_funcs;
goldsrc::client_static_t* cls;
goldsrc::server_static_t* g_psvs;
goldsrc::server_t* g_psv;
goldsrc::qboolean* g_bMajorMapChange;
goldsrc::CareerStateType* p_g_careerState;
goldsrc::model_t** loadmodel;
int* cl_playerindex;
goldsrc::cl_entity_t** p_cl_entities;
bool* p_noclip_anglehack;
goldsrc::cache_user_t** p_loadcache;
unsigned char** p_loadbuf;
int* p_loadsize;
goldsrc::qboolean* p_host_initialized;
goldsrc::cl_enginefunc_dst_t* p_g_engdstAddrs;
goldsrc::viddef_t* p_vid;
int* p_currenttexture;
goldsrc::cl_entity_t** p_currententity;
float* p_r_blend;
vec3_t* p_r_entorigin;
goldsrc::qboolean* p_g_bUserFogOn;
int* p_numTransObjs;
goldsrc::transObjRef** p_transObjects;
goldsrc::qboolean* p_mtexenabled;
goldsrc::cl_entity_t* p_r_worldentity;
goldsrc::qboolean* p_mirror;
int* p_c_brush_polys;
int* p_c_alias_polys;
int* p_cl_numvisedicts;
goldsrc::cl_entity_t** p_cl_visedicts;
goldsrc::qboolean* p_isFogEnabled;
goldsrc::refdef_t* r_refdef;
float* p_g_SND_VoiceOverdrive;
int* p_cszrawsentences;
char* (*p_rgpszrawsentence)[goldsrc::CVOXFILESENTENCEMAX];
float* p_scr_fov_value;
goldsrc::dlight_t (*p_cl_elights)[kMaxElights];
float* p_scr_con_current;
goldsrc::keydest_t* p_key_dest;
goldsrc::sfx_t** p_known_sfx;
int* p_num_sfx;
int* p_gHostSpawnCount;
goldsrc::netadr_t* p_net_local_adr;
int* p_ip_sockets;
int* p_ipx_sockets;
goldsrc::netadr_t* p_g_GameServerAddress;
float* p_g_LastScreenUpdateTime;
int* p_maxTransObjs;

goldsrc::cvar_t* fs_startup_timings;
goldsrc::cvar_t* fs_lazy_precache;
goldsrc::cvar_t* fs_precache_timings;
goldsrc::cvar_t* fs_perf_warnings;
goldsrc::cvar_t* cl_download_ingame;
goldsrc::cvar_t* cl_shownet;
goldsrc::cvar_t* cl_timeout;
goldsrc::cvar_t* scr_downloading;
goldsrc::cvar_t* host_framerate;
goldsrc::cvar_t* sys_ticrate;
goldsrc::cvar_t* gl_vsync;
goldsrc::cvar_t* snd_show;
goldsrc::cvar_t* chase_active;
goldsrc::cvar_t* fps_override;
goldsrc::cvar_t* fps_max;
goldsrc::cvar_t* sys_timescale;
goldsrc::cvar_t* developer;
goldsrc::cvar_t* sv_cheats;
goldsrc::cvar_t* gl_dither_cvar;
goldsrc::cvar_t* gl_spriteblend;
goldsrc::cvar_t* r_drawentities;
goldsrc::cvar_t* r_norefresh;
goldsrc::cvar_t* r_speeds;
goldsrc::cvar_t* viewmodel_fov;

bool g_bIsDedicatedServer;
goldsrc::r_studio_interface_t* pStudioAPI;

static std::unique_ptr<service::matchmaking::MatchmakingSteamComp> g_pMatchmakingServers;

static std::shared_ptr<taskcoro::TaskCoroImpl> g_pTaskCoroImpl;
static std::vector<std::shared_ptr<nitroapi::Unsubscriber>> g_Unsubs;

nitroapi::NitroApiInterface* napi() { return g_NitroApi; }
nitroapi::EngineData* eng() { return g_NitroApi->GetEngineData(); }
nitroapi::ClientData* client() { return g_NitroApi->GetClientData(); }
nitroapi::SDL2Data* sdl2() { return g_NitroApi->GetSDL2Data(); }

NclmVerificatorInterface* g_NclmVerificator;

static void EngineMiniStopWorkers()
{
    MultiSourceQuery::UpdateLogging(false);
    g_pMatchmakingServers = nullptr;
    taskcoro::TaskCoro::UnInitialize();
    g_pTaskCoroImpl = nullptr;
}

static void UnsubscribeGameHooks()
{
    for (const auto& unsubscriber : g_Unsubs)
    {
        unsubscriber->Unsubscribe();
    }
    g_Unsubs.clear();
}

static void EngineMiniUninitialize()
{
    // A failed game startup can bypass Host_Shutdown.
    UnsubscribeGameHooks();
    Preview_UnbindEngine();
    performance::runtime::Shutdown();
    CL_DeleteHttpDownloadManager();
    KV_UninitializeKeyValuesSystem();

#ifdef _WIN32
    JSAPI_Shutdown();
#endif

    // MultiSourceQuery's thread only exits once its owner is destroyed, and
    // TaskCoro::UnInitialize waits for every thread it runs
    EngineMiniStopWorkers();

    g_NitroApi = nullptr;
    g_SettingGuard = nullptr;
    g_UserConfig = nullptr;
    g_pFileSystem = nullptr;
    g_pFileSystemNext = nullptr;
    g_pGameUi = nullptr;
    g_GameConsole = nullptr;
    g_GameConsoleNext = nullptr;
    g_pLocalize = nullptr;

    Q_memset(&gEngfuncs, 0, sizeof(gEngfuncs));
    Q_memset(&g_engfuncs, 0, sizeof(g_engfuncs));
    net_message = nullptr;
    net_from = nullptr;
    pMsg_readcount = nullptr;
    realtime = nullptr;
    host_frametime = nullptr;
    gfExtendedError = nullptr;
    gszDisconnectReason = nullptr;
    gDownloadFile = nullptr;
    cl = nullptr;
    cmd_source = nullptr;
    Q_memset(&cl_funcs, 0, sizeof(cl_funcs));
    cls = nullptr;
    g_psvs = nullptr;
    g_psv = nullptr;
    g_bMajorMapChange = nullptr;
    p_g_careerState = nullptr;
    loadmodel = nullptr;
    cl_playerindex = nullptr;
    p_loadcache = nullptr;
    p_loadbuf = nullptr;
    p_loadsize = nullptr;
    p_host_initialized = nullptr;
    p_g_engdstAddrs = nullptr;
    p_vid = nullptr;
    p_currenttexture = nullptr;
    p_currententity = nullptr;
    p_r_blend = nullptr;
    p_r_entorigin = nullptr;
    p_g_bUserFogOn = nullptr;
    p_numTransObjs = nullptr;
    p_transObjects = nullptr;
    p_mtexenabled = nullptr;
    p_r_worldentity = nullptr;
    p_mirror = nullptr;
    p_c_brush_polys = nullptr;
    p_c_alias_polys = nullptr;
    p_cl_numvisedicts = nullptr;
    p_cl_visedicts = nullptr;
    p_isFogEnabled = nullptr;
    r_refdef = nullptr;
    p_g_SND_VoiceOverdrive = nullptr;
    p_cszrawsentences = nullptr;
    p_rgpszrawsentence = nullptr;
    p_cl_elights = nullptr;
    p_scr_fov_value = nullptr;
    p_scr_con_current = nullptr;
    p_key_dest = nullptr;
    p_known_sfx = nullptr;
    p_num_sfx = nullptr;
    p_gHostSpawnCount = nullptr;
    p_net_local_adr = nullptr;
    p_ip_sockets = nullptr;
    p_ipx_sockets = nullptr;
    p_g_GameServerAddress = nullptr;
    p_g_LastScreenUpdateTime = nullptr;
    p_maxTransObjs = nullptr;

    fs_startup_timings = nullptr;
    fs_lazy_precache = nullptr;
    fs_precache_timings = nullptr;
    cl_download_ingame = nullptr;
    cl_shownet = nullptr;
    cl_timeout = nullptr;
    scr_downloading = nullptr;
    host_framerate = nullptr;
    sys_ticrate = nullptr;
    gl_vsync = nullptr;
    fps_override = nullptr;
    fps_max = nullptr;
    sys_timescale = nullptr;
    developer = nullptr;
    sv_cheats = nullptr;
    gl_spriteblend = nullptr;
    r_drawentities = nullptr;
    r_norefresh = nullptr;
    r_speeds = nullptr;

    p_cl_entities = nullptr;
    p_noclip_anglehack = nullptr;

    p_cmd_argc = nullptr;
    p_cmd_argv = nullptr;
    p_cvar_vars = nullptr;
}

static void EngineMiniInitialize(nitroapi::NitroApiInterface* nitro_api, NextClientVersion next_client_version, AnalyticsInterface* analytics)
{
    ConfigureEngineElppLogger();

    g_pTaskCoroImpl = std::make_shared<taskcoro::TaskCoroImpl>(std::this_thread::get_id());
    taskcoro::TaskCoro::Initialize(g_pTaskCoroImpl);

    g_NitroApi = nitro_api;
    performance::runtime::Bind(nitro_api);
    g_NextClientVersion = next_client_version;
    g_Analytics = analytics;

    g_pMatchmakingServers = std::make_unique<service::matchmaking::MatchmakingSteamComp>();
    
    registry = new CRegistry("Software\\Valve\\Half-Life\\Settings");
    registry->Init();
}

static void OnGameUninitializing()
{
    render::GetLifecycle().BeginShutdown();

    if (g_Analytics)
        g_Analytics->AddBreadcrumb("info", BREADCRUMBS_TAG " OnGameUninitializing");
    
    // Notify the server of disconnect when the game is closed via the window's X button.
    if (cls && (cls->state == goldsrc::ca_connected || cls->state == goldsrc::ca_active || cls->state == goldsrc::ca_uninitialized ||
                cls->state == goldsrc::ca_connecting))
        CL_Disconnect();

    if (g_pTaskCoroImpl)
        g_pTaskCoroImpl->ShutdownUpdateExecutor();

    render::GetLifecycle().ReleaseLiveContext();
    performance::runtime::Shutdown();

    DiscordPresence_Shutdown();
    PROTECTOR_Shutdown();
    CL_CvarsSandboxShutdown();
    CL_StringRegistryShutdown();
    CL_NclEntitySyncOverlayShutdown();
    CL_NclEntitySyncShutdown();

    UnsubscribeGameHooks();
}

static void OnGameInitializing(void* mainwindow, HDC* pmaindc, HGLRC* pbaseRC, const char* pszDriver, const char* pszCmdLine, bool result)
{
    if (g_Analytics)
        g_Analytics->AddBreadcrumb("info", BREADCRUMBS_TAG " OnGameInitializing");

    nitro_utils::PtrValidator v;

    v.Assign(p_currenttexture, GET_VARIABLE_NAME(p_currenttexture), eng()->currenttexture);
    v.Assign(cl, GET_VARIABLE_NAME(cl), eng()->client_state);
    v.Assign(cls, GET_VARIABLE_NAME(cls), eng()->client_static);

#ifdef _WIN32
    CreateInterfaceFn gameui_factory = Sys_GetFactory("gameui.dll");
#else
    CreateInterfaceFn gameui_factory = Sys_GetFactory("gameui.so");
#endif
    v.Assign(g_pGameUi, GET_VARIABLE_NAME(g_pGameUi), (IGameUI*)InitializeInterface(GAMEUI_INTERFACE_VERSION_GS, &gameui_factory, 1));
    v.Assign(g_GameConsoleNext, GET_VARIABLE_NAME(g_GameConsoleNext), (IGameConsoleNext*)InitializeInterface(GAMECONSOLE_NEXT_INTERFACE_VERSION, &gameui_factory, 1));
    v.Assign(g_GameConsole, GET_VARIABLE_NAME(g_GameConsole), (IGameConsole*)InitializeInterface(GAMECONSOLE_INTERFACE_VERSION_GS, &gameui_factory, 1));

    CreateInterfaceFn filesystem_factory = Sys_GetFactory("FileSystem_Proxy.dll");
    v.Assign(g_pFileSystem, GET_VARIABLE_NAME(g_pFileSystem), (IFileSystem*)filesystem_factory(FILESYSTEM_INTERFACE_VERSION, NULL));
    v.Assign(g_pFileSystemNext, GET_VARIABLE_NAME(g_pFileSystemNext), (IFileSystemNext*)filesystem_factory(FILESYSTEM_NEXT_INTERFACE_VERSION, NULL));

    g_pFileSystem->AddSearchPathNoWrite("\\cstrike_downloads_private", "GAME");

    ColorScheme_ApplyAlias();

    if (v.Validate(eng()->cl_enginefunc, GET_VARIABLE_NAME(gEngfuncs)))
    {
        std::memcpy(&gEngfuncs, eng()->cl_enginefunc, sizeof(gEngfuncs));
        performance::runtime::BindPresentation();
    }

    if (v.Validate(eng()->enginefuncs, GET_VARIABLE_NAME(g_engfuncs)))
        std::memcpy(&g_engfuncs, eng()->enginefuncs, sizeof(g_engfuncs));

    if (v.Validate(eng()->modfuncs, GET_VARIABLE_NAME(g_modfuncs)))
        std::memcpy(&g_modfuncs, eng()->modfuncs, sizeof(g_modfuncs));

    if (v.Validate(eng()->cldll_func, GET_VARIABLE_NAME(cl_funcs)))
        std::memcpy(&cl_funcs, eng()->cldll_func, sizeof(cl_funcs));

    v.Assign(g_SettingGuard, GET_VARIABLE_NAME(g_SettingGuard), std::make_shared<nitro_utils::FileConfigProvider>("setting_guard.ini"));
    v.Assign(g_UserConfig, GET_VARIABLE_NAME(g_UserConfig), std::make_shared<nitro_utils::FileConfigProvider>("user_game_config.ini"));
    v.Assign(net_message, GET_VARIABLE_NAME(net_message), eng()->net_message);
    v.Assign(net_from, GET_VARIABLE_NAME(net_from), eng()->net_from);
    v.Assign(pMsg_readcount, GET_VARIABLE_NAME(pMsg_readcount), eng()->msg_readcount);
    v.Assign(realtime, GET_VARIABLE_NAME(realtime), eng()->realtime);
    v.Assign(host_frametime, GET_VARIABLE_NAME(host_frametime), eng()->host_frametime);
    v.Assign(gfExtendedError, GET_VARIABLE_NAME(gfExtendedError), eng()->gfExtendedError);
    v.Assign(gszDisconnectReason, GET_VARIABLE_NAME(gszDisconnectReason), eng()->gszDisconnectReason);
    v.Assign(gDownloadFile, GET_VARIABLE_NAME(gDownloadFile), eng()->gDownloadFile);
    v.Assign(cmd_source, GET_VARIABLE_NAME(cmd_source), eng()->cmd_source);
    v.Assign(g_psvs, GET_VARIABLE_NAME(g_psvs), eng()->server_static);
    v.Assign(g_psv, GET_VARIABLE_NAME(g_psvs), eng()->server);
    v.Assign(g_bMajorMapChange, GET_VARIABLE_NAME(g_bMajorMapChange), eng()->bMajorMapChange);
    v.Assign(p_g_careerState, GET_VARIABLE_NAME(g_careerState), eng()->careerState);
    v.Assign(loadmodel, GET_VARIABLE_NAME(loadmodel), eng()->loadmodel);
    v.Assign(cl_playerindex, GET_VARIABLE_NAME(cl_playerindex), eng()->cl_playerindex);
    v.Assign(p_loadcache, GET_VARIABLE_NAME(pLoadcache), eng()->loadcache);
    v.Assign(p_loadbuf, GET_VARIABLE_NAME(pLoadbuf), eng()->loadbuf);
    v.Assign(p_loadsize, GET_VARIABLE_NAME(pLoadsize), eng()->loadsize);
    v.Assign(p_host_initialized, GET_VARIABLE_NAME(p_host_initialized), eng()->host_initialized);
    v.Assign(p_g_engdstAddrs, GET_VARIABLE_NAME(p_g_engdstAddrs), eng()->g_engdstAddrs);
    v.Assign(p_vid, GET_VARIABLE_NAME(p_vid), eng()->vid);
    v.Assign(p_currententity, GET_VARIABLE_NAME(p_currententity), eng()->currententity);
    v.Assign(p_r_blend, GET_VARIABLE_NAME(p_r_blend), eng()->r_blend);
    v.Assign(p_r_entorigin, GET_VARIABLE_NAME(p_r_entorigin), eng()->r_entorigin);
    v.Assign(p_g_bUserFogOn, GET_VARIABLE_NAME(p_g_bUserFogOn), eng()->g_bUserFogOn);
    v.Assign(p_numTransObjs, GET_VARIABLE_NAME(p_numTransObjs), eng()->numTransObjs);
    v.Assign(p_transObjects, GET_VARIABLE_NAME(p_transObjects), eng()->transObjects);
    v.Assign(p_mtexenabled, GET_VARIABLE_NAME(p_mtexenabled), eng()->mtexenabled);
    v.Assign(p_r_worldentity, GET_VARIABLE_NAME(p_r_worldentity), eng()->r_worldentity);
    v.Assign(p_mirror, GET_VARIABLE_NAME(p_mirror), eng()->mirror);
    v.Assign(p_c_brush_polys, GET_VARIABLE_NAME(p_c_brush_polys), eng()->c_brush_polys);
    v.Assign(p_c_alias_polys, GET_VARIABLE_NAME(p_c_alias_polys), eng()->c_alias_polys);
    v.Assign(p_cl_numvisedicts, GET_VARIABLE_NAME(p_cl_numvisedicts), eng()->cl_numvisedicts);
    v.Assign(p_cl_visedicts, GET_VARIABLE_NAME(p_cl_visedicts), eng()->cl_visedicts);
    v.Assign(p_isFogEnabled, GET_VARIABLE_NAME(p_isFogEnabled), eng()->isFogEnabled);
    v.Assign(r_refdef, GET_VARIABLE_NAME(p_r_refdef), eng()->r_refdef);
    v.Assign(p_scr_fov_value, GET_VARIABLE_NAME(p_scr_fov_value), eng()->scr_fov_value);
    v.Assign(p_g_SND_VoiceOverdrive, GET_VARIABLE_NAME(p_g_SND_VoiceOverdrive), eng()->g_SND_VoiceOverdrive);
    v.Assign(p_cszrawsentences, GET_VARIABLE_NAME(p_cszrawsentences), eng()->cszrawsentences);
    v.Assign(p_rgpszrawsentence, GET_VARIABLE_NAME(p_rgpszrawsentence), eng()->rgpszrawsentence);
    v.Assign(p_cl_elights, GET_VARIABLE_NAME(p_cl_elights), eng()->cl_elights);
    v.Assign(p_scr_con_current, GET_VARIABLE_NAME(p_scr_con_current), eng()->scr_con_current);
    v.Assign(scr_downloading, GET_VARIABLE_NAME(scr_downloading), eng()->scr_downloading);
    v.Assign(p_cl_entities, GET_VARIABLE_NAME(p_cl_entities), eng()->cl_entities);
    v.Assign(p_noclip_anglehack, GET_VARIABLE_NAME(p_noclip_anglehack), eng()->noclip_anglehack);
    v.Assign(developer, GET_VARIABLE_NAME(developer), eng()->developer);
    v.Assign(p_cmd_argc, GET_VARIABLE_NAME(p_cmd_argc), eng()->cmd_argc);
    v.Assign(p_cmd_argv, GET_VARIABLE_NAME(p_cmd_argv), eng()->cmd_argv);
    v.Assign(p_cvar_vars, GET_VARIABLE_NAME(p_cvar_vars), eng()->cvar_vars);
    v.Assign(p_key_dest, GET_VARIABLE_NAME(p_key_dest), eng()->key_dest);
    v.Assign(p_known_sfx, GET_VARIABLE_NAME(p_known_sfx), eng()->known_sfx);
    v.Assign(p_num_sfx, GET_VARIABLE_NAME(p_num_sfx), eng()->num_sfx);
    v.Validate(eng()->channels, "channels");
    v.Validate(eng()->total_channels, "total_channels");
    v.Assign(p_gHostSpawnCount, GET_VARIABLE_NAME(p_gHostSpawnCount), eng()->gHostSpawnCount);
    v.Assign(p_net_local_adr, GET_VARIABLE_NAME(p_net_local_adr), eng()->net_local_adr);
    v.Assign(p_ip_sockets, GET_VARIABLE_NAME(p_ip_sockets), eng()->ip_sockets);
#ifdef _WIN32
    v.Assign(p_ipx_sockets, GET_VARIABLE_NAME(p_ipx_sockets), eng()->ipx_sockets);
#else
    // The Linux engine has no IPX support at all, so these sockets are never open
    static int no_ipx_sockets[goldsrc::NS_MAX]{};
    p_ipx_sockets = no_ipx_sockets;
#endif
    v.Assign(p_g_GameServerAddress, GET_VARIABLE_NAME(p_g_GameServerAddress), eng()->g_GameServerAddress);
    v.Assign(p_g_LastScreenUpdateTime, GET_VARIABLE_NAME(p_g_LastScreenUpdateTime), eng()->g_LastScreenUpdateTime);
    v.Assign(p_maxTransObjs, GET_VARIABLE_NAME(p_maxTransObjs), eng()->maxTransObjs);

    if (v.HasNullPtr())
    {
        std::string error = std::format(BREADCRUMBS_TAG " OnGameInitializing: PtrValidator failed: {}", nitro_utils::join(v.GetNullPtrNames().cbegin(), v.GetNullPtrNames().cend(), ", "));
        nitroapi::NitroApiInterface* nitro_api = g_NitroApi;

        EngineMiniUninitialize();

        nitro_api->GetEngineData()->Sys_Error.InvokeChained(error.c_str());
        return;
    }

    Con_Init();
    SetCStrikeFlags();

    //
    // Hooks that completely replace engine functions
    //
    g_Unsubs.emplace_back(eng()->NET_SendPacket              |= [](goldsrc::netsrc_t sock, int length, void* data, goldsrc::netadr_t to, const auto& next) { NET_SendPacket(sock, length, data, to); });
    g_Unsubs.emplace_back(eng()->Netchan_CopyFileFragments   |= [](goldsrc::netchan_t* chan, const auto& next)                                  { return Netchan_CopyFileFragments(chan); } );
    g_Unsubs.emplace_back(eng()->SVC_TimeScale               |= [](const auto& next)                                                   { CL_Parse_Timescale(); });
    g_Unsubs.emplace_back(eng()->SVC_SendCvarValue           |= [](const auto& next)                                                   { CL_Send_CvarValue(); });
    g_Unsubs.emplace_back(eng()->CL_HTTPUpdate               |= [](const auto& next)                                                   { CL_HTTPUpdate(); } );
    g_Unsubs.emplace_back(eng()->CL_HTTPStop_f               |= [](const auto& next)                                                   { CL_HTTPStop_f(); } );
    g_Unsubs.emplace_back(eng()->CL_StartResourceDownloading |= [](const char* msg, int custom, const auto& next)                      { CL_StartResourceDownloading(msg, custom); });
    // When svc_filetxferfailed ends the download queue, stock precaching skips private resource aliases.
    g_Unsubs.emplace_back(eng()->CL_ProcessFile_0 |= [](goldsrc::qboolean received, const char* filename, const auto&) {
        CL_ProcessFile_0(received, filename);
    });
    g_Unsubs.emplace_back(eng()->CL_ReadPackets              |= [](const auto& next)                                                   { CL_ReadPackets(); });
    g_Unsubs.emplace_back(eng()->CL_DemoParseSound |= [](const auto&) {
        CL_DemoParseSound();
    });
    g_Unsubs.emplace_back(eng()->CL_RequestMissingResources  |= [](const auto& next)                                                   { return CL_RequestMissingResources(); });
    g_Unsubs.emplace_back(eng()->CL_Disconnect               |= [](const auto& next)                                                   { return CL_Disconnect(); });
    g_Unsubs.emplace_back(eng()->CL_ClearState |= [](goldsrc::qboolean quiet, const auto& next) {
        render::GetLifecycle().OnClientStateClearing();
        next->Invoke(quiet);
    });
    g_Unsubs.emplace_back(eng()->Host_Map_f                  |= [](const auto& next)                                                   { Host_Map_f(); });
    g_Unsubs.emplace_back(eng()->Host_FilterTime             |= [](float delay, const auto& next)                                      { return Host_FilterTime(delay); });
    g_Unsubs.emplace_back(eng()->Mod_ClearAll                |= [](const auto& next)                                                   { Mod_ClearAll(); });
    g_Unsubs.emplace_back(eng()->Mod_FindName |=
                          [](goldsrc::qboolean trackCRC, const char* name, const auto& next) { return Mod_FindName(trackCRC, name); });
    g_Unsubs.emplace_back(eng()->Mod_Print                   |= [](const auto& next)                                                   { Mod_Print(); });
    g_Unsubs.emplace_back(eng()->Mod_ValidateCRC             |= [](const char* name, goldsrc::CRC32_t crc, const auto& next)                    { return Mod_ValidateCRC(name, crc); });
    g_Unsubs.emplace_back(eng()->Mod_NeedCRC                 |= [](const char* name, goldsrc::qboolean needCRC, const auto& next)               { Mod_NeedCRC(name, needCRC); });
    g_Unsubs.emplace_back(eng()->Mod_LoadModel               |= [](goldsrc::model_t* mod, goldsrc::qboolean crash, goldsrc::qboolean trackCRC, const auto& next)  { return Mod_LoadModel(mod, crash, trackCRC); });
#ifndef _WIN32
    // GCC split hw.so's Mod_LoadModel into a Mod_LoadModel.part.2 clone that these two jump
    // into directly, skipping the hooked entry and handing our mod_known entries to the engine's loader
    g_Unsubs.emplace_back(eng()->Mod_ForName                 |= [](const char* name, goldsrc::qboolean crash, goldsrc::qboolean trackCRC, const auto& next) { return Mod_ForName(name, crash, trackCRC); });
    g_Unsubs.emplace_back(eng()->Mod_Extradata               |= [](goldsrc::model_t* mod, const auto& next)                                     { return Mod_Extradata(mod); });
#endif
    g_Unsubs.emplace_back(eng()->SPR_Init                    |= [](const auto& next)                                                   { return SPR_Init(); });
    g_Unsubs.emplace_back(eng()->SPR_Shutdown                |= [](const auto& next)                                                   { return SPR_Shutdown(); });
    g_Unsubs.emplace_back(eng()->SPR_Shutdown_NoModelFree    |= [](const auto& next)                                                   { return SPR_Shutdown_NoModelFree(); });
    g_Unsubs.emplace_back(eng()->SPR_Load                    |= [](const char* str, const auto& next)                                  { return SPR_Load(str); });
    g_Unsubs.emplace_back(eng()->SPR_Draw |=
                          [](int frame, int x, int y, const goldsrc::wrect_t* prc, const auto& next) { SPR_Draw(frame, x, y, prc); });
    g_Unsubs.emplace_back(eng()->SPR_DrawAdditive |= [](int frame, int x, int y, const goldsrc::wrect_t* prc, const auto& next) {
        SPR_DrawAdditive(frame, x, y, prc);
    });
    g_Unsubs.emplace_back(eng()->SPR_DrawHoles |=
                          [](int frame, int x, int y, const goldsrc::wrect_t* prc, const auto& next) { SPR_DrawHoles(frame, x, y, prc); });
    g_Unsubs.emplace_back(
        eng()->SPR_DrawGeneric |=
        [](int frame, int x, int y, const goldsrc::wrect_t* prc, int src, int dest, int width, int height, const auto& next) {
            SPR_DrawGeneric(frame, x, y, prc, src, dest, width, height);
        });
    g_Unsubs.emplace_back(eng()->SPR_EnableScissor           |= [](int x, int y, int width, int height, const auto& next)              { SPR_EnableScissor(x, y, width, height); });
    g_Unsubs.emplace_back(eng()->SPR_DisableScissor          |= [](const auto& next)                                                   { SPR_DisableScissor(); });
    g_Unsubs.emplace_back(eng()->SPR_Set |=
                          [](goldsrc::HSPRITE_t hsprite, int r, int g, int b, const auto& next) { SPR_Set(hsprite, r, g, b); });
    g_Unsubs.emplace_back(eng()->SPR_Width |=
                          [](goldsrc::HSPRITE_t hsprite, int frame, const auto& next) { return SPR_Width(hsprite, frame); });
    g_Unsubs.emplace_back(eng()->SPR_Height |=
                          [](goldsrc::HSPRITE_t hsprite, int frame, const auto& next) { return SPR_Height(hsprite, frame); });
    g_Unsubs.emplace_back(eng()->SPR_Frames |= [](goldsrc::HSPRITE_t hsprite, const auto& next) { return SPR_Frames(hsprite); });
    g_Unsubs.emplace_back(eng()->SPR_GetModelPointer |=
                          [](goldsrc::HSPRITE_t hsprite, const auto& next) { return SPR_GetModelPointer(hsprite); });
    g_Unsubs.emplace_back(eng()->R_StudioReloadSkin |= [](goldsrc::model_t* pModel, int index, goldsrc::skin_t* pskin, const auto& next) {
        return R_StudioReloadSkin(pModel, index, pskin);
    });
    g_Unsubs.emplace_back(eng()->SetCrosshair |= [](goldsrc::HSPRITE_t hspr, goldsrc::wrect_t rc, int r, int g, int b, const auto& next) {
        SetCrosshair(hspr, rc, r, g, b);
    });
    g_Unsubs.emplace_back(eng()->DrawCrosshair               |= [](int x, int y, const auto& next)                                     { DrawCrosshair(x, y); });
    g_Unsubs.emplace_back(eng()->R_RenderView                |= [](const auto& next)                                                   { R_RenderView(); });
    g_Unsubs.emplace_back(eng()->GL_Init                     |= [](const auto& next)                                                   { GL_Init(); next->Invoke(); });
    g_Unsubs.emplace_back(eng()->GL_Config                   |= [](const auto& next)                                                   { GL_Config(); });
    g_Unsubs.emplace_back(eng()->GL_SelectTexture            |= [](GLenum target, const auto& next)                                    { GL_SelectTexture(target); });
    g_Unsubs.emplace_back(eng()->CL_ConnectClient            |= [](const auto& next)                                                   { CL_ConnectClient(); });
    g_Unsubs.emplace_back(eng()->CL_ClearClientState         |= [](const auto& next)                                                   { CL_ClearClientState(); });
    g_Unsubs.emplace_back(eng()->GL_LoadTexture              |= [](const char* identifier, int textureType, int width, int height, uint8_t* data, int mipmap, int iType, uint8_t* pPal, const auto& next)  { return GL_LoadTexture(identifier, (GL_TEXTURETYPE)textureType, width, height, data, mipmap, iType, pPal); });
    g_Unsubs.emplace_back(eng()->GL_LoadTexture2             |= [](const char* identifier, int textureType, int width, int height, uint8_t* data, int mipmap, int iType, uint8_t* pPal, int filter, const auto& next)  { return GL_LoadTexture2(identifier, (GL_TEXTURETYPE)textureType, width, height, data, mipmap, iType, pPal, filter); });
    g_Unsubs.emplace_back(eng()->GL_UnloadTextures           |= [](const auto& next)                                                   { GL_UnloadTextures(); });
    g_Unsubs.emplace_back(eng()->GL_UnloadTexture            |= [](const char* identifier, const auto& next)                           { GL_UnloadTexture(identifier); });
    g_Unsubs.emplace_back(eng()->GL_Bind                     |= [](int texnum, const auto& next)                                       { GL_Bind(texnum); });
    g_Unsubs.emplace_back(eng()->Draw_Init                   |= [](const auto& next)                                                   { Draw_Init(); });
#ifdef _WIN32
    // The engine resolves its surface here, and schemes create their fonts right after, so this is
    // the last moment at which the text slots can be replaced before the first font is made.
    g_Unsubs.emplace_back(eng()->VGui_InitInterfacesList      += [](const char*, void*, int, bool)                                      { VGUI2_InstallTextSurface(); });
#endif
    g_Unsubs.emplace_back(eng()->Draw_Shutdown |= [](const auto& next) { Draw_Shutdown(); });
    g_Unsubs.emplace_back(eng()->Draw_PicFromWad             |= [](const char* name, const auto& next)                                 { return Draw_PicFromWad(name); });
    g_Unsubs.emplace_back(eng()->V_UpdatePalette             |= [](const auto& next)                                                   { V_UpdatePalette(); });
    g_Unsubs.emplace_back(eng()->V_CheckGamma                |= [](const auto& next)                                                   { return V_CheckGamma(); });
    g_Unsubs.emplace_back(eng()->BuildGammaTable |= [](float g, const auto& next) {
        render::Studio_Flush(render::StudioFlushReason::Resource);
        next->Invoke(g);
        BuildGammaTable(g);
    });
    g_Unsubs.emplace_back(eng()->DT_Initialize |= [](const auto&) { DT_Initialize(); });
    g_Unsubs.emplace_back(eng()->DT_SetRenderState           |= [](int diffuseId, const auto& next)                                    { return DT_SetRenderState(diffuseId); });
    g_Unsubs.emplace_back(eng()->DT_LoadDetailTexture        |= [](const char *diffuseName, int diffuseId, const auto& next)           { DT_LoadDetailTexture(diffuseName, diffuseId); });
    g_Unsubs.emplace_back(eng()->R_ForceCVars                |= [](goldsrc::qboolean mp, const auto& next)                                      { R_ForceCVars(mp); });
#ifndef _WIN32
    // R_Clear and R_SetupFrame call this split-out body directly, and only in multiplayer
    g_Unsubs.emplace_back(eng()->R_ForceCVars_part           |= [](const auto& next)                                                   { R_ForceCVars(true); });
#endif

    //
    // The rest of the hooks and subscribers
    //
    g_Unsubs.emplace_back(eng()->SVC_StuffText |= [](const auto& next) {
        int read_count = *pMsg_readcount;
        std::string cmd = MSG_ReadString();
        *pMsg_readcount = read_count;

        PrivateRes_ParseDownloadPath(cmd);
        next->Invoke();
    });

    g_Unsubs.emplace_back(eng()->SVC_ResourceLocation |= [](const auto &next) {
        int read_count = *pMsg_readcount;
        std::string url = MSG_ReadString();
        *pMsg_readcount = read_count;

        CL_HTTPSetDownloadUrl(url);
        next->Invoke();
    });

    g_Unsubs.emplace_back(eng()->SVC_SetView |= [](const auto& next) {
        int old_viewentity = cl->viewentity;
        next->Invoke();

        S_MoveVoiceChannels(
            {*eng()->channels, static_cast<std::size_t>(*eng()->total_channels)},
            old_viewentity,
            cl->viewentity
        );
    });

    g_Unsubs.emplace_back(eng()->CL_HTTPCancel_f += []() {
        CL_HTTPCancel_f();
    });

    g_Unsubs.emplace_back(eng()->Cbuf_AddText += [](const char *text, goldsrc::sizebuf_t *buf, char* result) {
        // for cases when client downloading files through dlfile
        // give him a chance to use http download again
        // called directly: pfnClientCmd adds a command and its "\n" in two Cbuf_AddText calls and
        // this runs in between, so a queued "httpstop" glued onto the console's "disconnect"
        if (std::strncmp(text, "disconnect", 10) == 0)
            CL_HTTPStop_f();
    });

    g_Unsubs.emplace_back(eng()->Sys_InitGame += [](char *pOrgCmdLine, char *pBaseDir, void *pwnd, int bIsDedicated, bool ret) {
        g_bIsDedicatedServer = bIsDedicated;
    });

    g_Unsubs.emplace_back(eng()->Cvar_Command |= [](const auto& next) -> goldsrc::qboolean {
        const auto cvar_name = g_engfuncs.pfnCmd_Argv(0);
        const auto cvar = g_engfuncs.pfnCVarGetPointer(cvar_name);

        if (cvar != nullptr && cvar->flags & goldsrc::FCVAR_CHEAT)
        {
            if (!Host_IsSinglePlayerGame() && sv_cheats->value == 0 && !cls->spectator && !cls->demoplayback)
            {
                Con_Printf("Can't use cheat cvar %s with disabled cheats\n", cvar_name);
                return TRUE;
            }
        }

        return next->Invoke();
    });

    g_Unsubs.emplace_back(eng()->AppendTEntity += [](goldsrc::cl_entity_t* ent) {
        AppendTEntity_Subscriber(ent);
    });

    g_Unsubs.emplace_back(eng()->Con_MessageMode_f += []() {
        if (*p_key_dest == goldsrc::key_message)
        {
            gEngfuncs.pfnServerCmd("client_chat_open");
        }
    });

    g_Unsubs.emplace_back(eng()->Con_MessageMode2_f += []() {
        if (*p_key_dest == goldsrc::key_message)
        {
            gEngfuncs.pfnServerCmd("client_chat_team_open");
        }
    });

    g_Unsubs.emplace_back(eng()->Key_Message += [](int key) {
        if (*p_key_dest != goldsrc::key_message)
        {
            gEngfuncs.pfnServerCmd("client_chat_close");
        }
    });

    g_Unsubs.emplace_back(client()->HUD_GetStudioModelInterface |= [](int version, goldsrc::r_studio_interface_t** ppinterface, goldsrc::engine_studio_api_t* pstudio, const auto& next) {
        // The client copies the table when it answers, so the patch has to be in before the call.
        render::Studio_PatchApi(pstudio);
        PreviewModel_PatchStudioApi(pstudio);

        return next->Invoke(version, ppinterface, pstudio);
    });

    g_Unsubs.emplace_back(client()->HUD_GetStudioModelInterface += [](int version, goldsrc::r_studio_interface_t **ppinterface, goldsrc::engine_studio_api_t *pstudio, int result) {
        pStudioAPI = *ppinterface;
        PreviewModel_BindStudioInterface(pStudioAPI);
    });

    g_Unsubs.emplace_back(
        client()->HUD_StudioEvent |= [](const goldsrc::mstudioevent_s* event, const goldsrc::cl_entity_t* entity, const auto& next) {
            render::StudioQueuePause pause;
            next->Invoke(event, entity);
        }
    );

    g_Unsubs.emplace_back(eng()->Host_FrameInternal += [](float delta) {
        if (g_pTaskCoroImpl)
        {
            g_pTaskCoroImpl->Update();
        }

        CL_UpdateSupportedFeatures();
        DiscordPresence_Frame();
    });

    g_Unsubs.emplace_back(eng()->S_StartDynamicSound |= S_StartDynamicSoundHook);
    
    GL_SetMode_Subscriber(mainwindow, pmaindc, pbaseRC, pszDriver, pszCmdLine, result);
    if (result)
    {
        performance::runtime::ContextCreated();
    }
}

static bool OnGameInitialized()
{
    render::Renderer_InitializeMaterialFiles(gEngfuncs.pfnGetGameDirectory());
    nitro_utils::PtrValidator v;

#ifdef _WIN32
    CreateInterfaceFn vgui2_factory = Sys_GetFactory("vgui2.dll");
#else
    CreateInterfaceFn vgui2_factory = Sys_GetFactory("vgui2.so");
#endif
    g_pLocalize = v.Validate((vgui2::ILocalize*)InitializeInterface(VGUI_LOCALIZE_INTERFACE_VERSION, &vgui2_factory, 1), GET_VARIABLE_NAME(localize));
    g_pLocalize->AddFile(g_pFileSystem, "resource/nextclient_%language%.txt");

    KV_InitKeyValuesSystem2(vgui2_factory);

    v.Assign(fs_startup_timings, GET_VARIABLE_NAME(fs_startup_timings), g_engfuncs.pfnCVarGetPointer("fs_startup_timings"));
    v.Assign(fs_lazy_precache, GET_VARIABLE_NAME(fs_lazy_precache), g_engfuncs.pfnCVarGetPointer("fs_lazy_precache"));
    v.Assign(fs_precache_timings, GET_VARIABLE_NAME(fs_precache_timings), g_engfuncs.pfnCVarGetPointer("fs_precache_timings"));
    v.Assign(fs_perf_warnings, GET_VARIABLE_NAME(fs_perf_warnings), g_engfuncs.pfnCVarGetPointer("fs_perf_warnings"));
    v.Assign(cl_download_ingame, GET_VARIABLE_NAME(cl_download_ingame), g_engfuncs.pfnCVarGetPointer("cl_download_ingame"));
    v.Assign(cl_shownet, GET_VARIABLE_NAME(cl_shownet), g_engfuncs.pfnCVarGetPointer("cl_shownet"));
    v.Assign(cl_timeout, GET_VARIABLE_NAME(cl_timeout), g_engfuncs.pfnCVarGetPointer("cl_timeout"));
    v.Assign(host_framerate, GET_VARIABLE_NAME(host_framerate), g_engfuncs.pfnCVarGetPointer("host_framerate"));
    v.Assign(sys_ticrate, GET_VARIABLE_NAME(sys_ticrate), g_engfuncs.pfnCVarGetPointer("sys_ticrate"));
    v.Assign(fps_override, GET_VARIABLE_NAME(fps_override), g_engfuncs.pfnCVarGetPointer("fps_override"));
    v.Assign(fps_max, GET_VARIABLE_NAME(fps_max), g_engfuncs.pfnCVarGetPointer("fps_max"));
    v.Assign(sv_cheats, GET_VARIABLE_NAME(sv_cheats), g_engfuncs.pfnCVarGetPointer("sv_cheats"));
    v.Assign(r_drawentities, GET_VARIABLE_NAME(r_drawentities), g_engfuncs.pfnCVarGetPointer("r_drawentities"));
    v.Assign(r_norefresh, GET_VARIABLE_NAME(r_norefresh), g_engfuncs.pfnCVarGetPointer("r_norefresh"));
    v.Assign(r_speeds, GET_VARIABLE_NAME(r_speeds), g_engfuncs.pfnCVarGetPointer("r_speeds"));
    v.Assign(gl_dither_cvar, GET_VARIABLE_NAME(gl_dither), g_engfuncs.pfnCVarGetPointer("gl_dither"));
    v.Assign(gl_spriteblend, GET_VARIABLE_NAME(gl_spriteblend), g_engfuncs.pfnCVarGetPointer("gl_spriteblend"));
    v.Assign(gl_vsync, GET_VARIABLE_NAME(gl_vsync), g_engfuncs.pfnCVarGetPointer("gl_vsync"));
    v.Assign(snd_show, GET_VARIABLE_NAME(snd_show), g_engfuncs.pfnCVarGetPointer("snd_show"));
    v.Assign(chase_active, GET_VARIABLE_NAME(chase_active), g_engfuncs.pfnCVarGetPointer("chase_active"));
    
    v.Assign(sys_timescale, GET_VARIABLE_NAME(sys_timescale), eng()->sys_timescale);
    sys_timescale->flags |= goldsrc::FCVAR_CHEAT;
    Cvar_RegisterVariable(sys_timescale);

    if (v.HasNullPtr())
    {
        std::string error = std::format(BREADCRUMBS_TAG " OnGameInitialize: PtrValidator failed: {}", nitro_utils::join(v.GetNullPtrNames().cbegin(), v.GetNullPtrNames().cend(), ", "));
        nitroapi::NitroApiInterface* nitro_api = g_NitroApi;

        EngineMiniUninitialize();

        nitro_api->GetEngineData()->Sys_Error.InvokeChained(error.c_str());
        return false;
    }

    performance::runtime::PresentationInitialized();
    viewmodel_fov = gEngfuncs.pfnRegisterVariable(cvars::kViewmodelFov.name, cvars::kViewmodelFov.value, goldsrc::FCVAR_ARCHIVE);

    const goldsrc::cvar_t* debug_multi_source_query =
        gEngfuncs.pfnRegisterVariable("ncl_debug_multisourcequery", "0", goldsrc::FCVAR_ARCHIVE);
    g_Unsubs.emplace_back(eng()->Host_FrameInternal += [debug_multi_source_query](float) {
        MultiSourceQuery::UpdateLogging(debug_multi_source_query->value != 0.0f);
    });

    Preview_Init();

    CL_CreateHttpDownloadManager(g_pGameUi, g_pLocalize, g_SettingGuard);
#ifdef _WIN32
    JSAPI_Init();
#endif
    CL_CvarsSandboxInit();
    CL_StringRegistryInit();
    CL_NclEntitySyncInit();
    CL_NclEntitySyncRegisterType(static_cast<uint8_t>(ncl_entity::EntityTypeId::Player), std::make_unique<PlayerSyncSystem>());
    CL_NclEntitySyncRegisterType(static_cast<uint8_t>(ncl_entity::EntityTypeId::Weapon), std::make_unique<WeaponSyncSystem>());
    CL_NclEntitySyncRegisterType(
        static_cast<uint8_t>(ncl_entity::EntityTypeId::Material),
        std::make_unique<MaterialSyncSystem>(render::GetServerMaterials(), CL_GetStringRegistry())
    );
    CL_NclEntitySyncOverlayInit();
    PROTECTOR_Init(g_SettingGuard);
    DiscordPresence_Init();
    return true;
}

class EngineMini : public EngineMiniInterface
{
    std::vector<std::shared_ptr<nitroapi::Unsubscriber>> unsubs_{};
    bool is_uninitializing_{};
    console::ClientCommandBuffer command_buffer_;

public:
    void Init(nitroapi::NitroApiInterface* nitro_api, NextClientVersion client_version, AnalyticsInterface* analytics) override
    {
        if (analytics)
            analytics->AddBreadcrumb("info", BREADCRUMBS_TAG " EngineMini::Init");

        is_uninitializing_ = false;
        EngineMiniInitialize(nitro_api, client_version, analytics);

        nitroapi::EngineData* engine_data = nitro_api->GetEngineData();

        unsubs_.emplace_back(engine_data->COM_InitArgv |= [](int argc, char** argv, const auto& next) {
            COM_InitArgv(argc, argv);
            next->Invoke(argc, argv);
        });

        unsubs_.emplace_back(engine_data->GL_SetMode += [](void* mainwindow, HDC* pmaindc, HGLRC* pbaseRC, const char* pszDriver, const char* pszCmdLine, bool result) {
            OnGameInitializing(mainwindow, pmaindc, pbaseRC, pszDriver, pszCmdLine, result);
        });

        unsubs_.emplace_back(engine_data->Sys_InitGame += [this, engine_data](char*, char*, void*, int, bool initialized) {
            if (initialized && OnGameInitialized() && !is_uninitializing_)
            {
                command_buffer_.Bind(engine_data->cmd_text, engine_data->cl_enginefunc);
            }
        });

        unsubs_.emplace_back(engine_data->Host_Shutdown |= [this](const auto& next) {
            command_buffer_.Reset();
            if (!is_uninitializing_)
            {
                is_uninitializing_ = true;
                OnGameUninitializing();
            }

            next->Invoke();

            SPR_ResetState();
            Mod_ResetState();
        });

        unsubs_.emplace_back(engine_data->Sys_Error |= [this](const char* error, const auto& next) {
            command_buffer_.Reset();
            render::GetLifecycle().OnFatalShutdown();
            CL_DeleteHttpDownloadManager();
            DiscordPresence_Shutdown();
            EngineMiniStopWorkers();
            ncl_perf::Profiling_Stop();
            next->Invoke(error);
        });
    }

    void Uninitialize() override
    {
        command_buffer_.Reset();

        if (g_Analytics)
            g_Analytics->AddBreadcrumb("info", BREADCRUMBS_TAG " EngineMini::Uninitialize");

        for (auto &unsubscriber : unsubs_)
            unsubscriber->Unsubscribe();
        unsubs_.clear();

        EngineMiniUninitialize();
    }

    void GetVersion(char* buffer, int size) override
    {
        if (buffer != nullptr)
            snprintf(buffer, size, "%s", ENGINE_MINI_INTERFACE_VERSION ", " __DATE__ " " __TIME__);
    }

    HttpDownloadManagerInterface* GetHttpDownloadManager() override
    {
        return CL_GetHttpDownloadManager();
    }

    bool AddDownloadLogger(DownloadFileLoggerInterface* logger) override
    {
        return CL_AddDownloadFileLogger(logger);
    }

    bool RemoveDownloadLogger(DownloadFileLoggerInterface* logger) override
    {
        return CL_RemoveDonwloadFileLogger(logger);
    }

    bool AddCmdLogger(CommandLoggerInterface* logger) override
    {
        return PROTECTOR_AddCmdLogger(logger);
    }

    bool RemoveCmdLogger(CommandLoggerInterface* logger) override
    {
        return PROTECTOR_RemoveCmdLogger(logger);
    }

    MatchmakingServersInterface* GetSteamMatchmakingServers() override
    {
        return g_pMatchmakingServers.get();
    }
    
    void SetNclmVerificator(NclmVerificatorInterface* handler) override
    {
        g_NclmVerificator = handler;
    }

    TextRenderInterface* GetTextRender() override
    {
#ifdef _WIN32
        return TextRender_Get();
#else
        return nullptr;
#endif
    }

    render::MaterialEditInterface* GetMaterialEdit() override
    {
        return render::MaterialEdit_Get();
    }

    bool QueueClientCommand(const char* command) override
    {
        return command_buffer_.Queue(command);
    }

    bool IsServerControlledCvar(const char* name) const override
    {
        return CL_IsServerControlledCvar(name);
    }
};

EXPOSE_SINGLE_INTERFACE(EngineMini, EngineMiniInterface, ENGINE_MINI_INTERFACE_VERSION);

namespace performance
{
    static IBaseInterface* CreatePerformanceMonitorInterface()
    {
        return reinterpret_cast<IBaseInterface*>(&performance::GetMonitor());
    }
    EXPOSE_INTERFACE_FN(CreatePerformanceMonitorInterface, PerformanceMonitorInterface, PERFORMANCE_MONITOR_INTERFACE_VERSION);
} // namespace performance
