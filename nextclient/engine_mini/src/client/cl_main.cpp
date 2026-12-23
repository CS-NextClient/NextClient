#include "cl_main.h"

#include <optional>
#include <string_view>

#include <ncl_perf/profiler.h>
#include <next_engine_mini/MaterialEditInterface.h>
#include <next_engine_mini/nclm_proto.h>
#include <hwid_collector/hwid_collector.h>
#include <goldsrc/client_api.h>
#include <goldsrc/cvar.h>
#include <goldsrc/engine/client_state.h>
#include <goldsrc/engine/event.h>
#include <goldsrc/engine/net.h>
#include <goldsrc/engine/resource.h>
#include <goldsrc/limits.h>
#include <goldsrc/types.h>
#include <goldsrc/view.h>

#include "engine.h"
#include "ncl_entity/cl_ncl_entity_sync.h"
#include "graphics/gl_local.h"
#include "console/console.h"
#include "steam/steam_api.h"
#include "common/common.h"
#include "common/model.h"
#include "common/zone.h"
#include "common/cvar.h"
#include "common/com_strings.h"
#include "common/filesystem.h"
#include "common/net_ws.h"
#include "common/net_chan.h"
#include "common/host.h"
#include "common/nclm/NclmBodyReader.h"
#include "common/nclm/NclmBodyWriter.h"

#include "cl_demo.h"
#include "spriteapi.h"
#include "vgui_int.h"
#include "cl_private_resources.h"
#include "cl_string_registry.h"
#include "client.h"
#include "cl_sound.h"
#include "graphics/render/material/material_edit.h"
#include "graphics/render/render_capture.h"
#include "graphics/render/render_device.h"

#include "graphics/render/material/ServerMaterials.h"
#include "graphics/render/StudioIntercept.h"
#include "graphics/render/model/studio_model_cache.h"
#include "graphics/render/RendererLifecycle.h"

namespace
{
    constexpr int kFeatureHeaderBytes = 2 * sizeof(uint8_t) + 2 * sizeof(int32_t);
    constexpr char kRendererFeatures[] = "materials_v1\0advanced_radar_v1";
    std::optional<NextClientVersion> g_ServerModuleVersion;
    std::optional<std::string_view> g_ReportedFeatures;

    void SendVerificationResponse(goldsrc::sizebuf_t* msgbuf, const uint8_t nonce[NCLM_VERIF_PAYLOAD_SIZE_PADDED])
    {
        // Pad the response to the full 256 bytes. This works around a bug in server
        // module 1.5.0, which mis-parses a 196-byte payload and resumes reading at the
        // wrong offset; the padding makes it consume safe trailing bytes instead. It
        // also keeps compatibility with the 1.4.0 module, which expects exactly 256 bytes.
        MSG_WriteByte(msgbuf, clc_ncl_message);
        MSG_WriteLong(msgbuf, NCLM_HEADER_OLD);
        MSG_WriteByte(msgbuf, static_cast<int>(NCLM_C2S::VERIFICATION_RESPONSE));
        MSG_WriteString(msgbuf, va("%d.%d.%d", g_NextClientVersion.major, g_NextClientVersion.minor, g_NextClientVersion.patch));
        MSG_WriteBuf(msgbuf, NCLM_VERIF_PAYLOAD_SIZE_PADDED, const_cast<uint8_t*>(nonce));
    }

    void SendHwidToServer(goldsrc::sizebuf_t* msgbuf, const uint8_t* nonce, size_t nonce_size)
    {
        uint8_t salted_hwid[NCLM_HWID_SIGNATURE_SIZE];
        size_t salted_size = 0;

        std::string hwid_str = hwid::Collect();
        if (hwid_str.size() == NCLM_HWID_SIZE)
        {
            const uint8_t* hwid_data = reinterpret_cast<const uint8_t*>(hwid_str.data());
            salted_size = g_NclmVerificator->SaltHwid(hwid_data, hwid_str.size(), nonce, nonce_size, salted_hwid, sizeof(salted_hwid));

            if (salted_size > sizeof(salted_hwid))
            {
                salted_size = 0;
            }
        }

        MSG_WriteByte(msgbuf, clc_ncl_message);
        MSG_WriteLong(msgbuf, NCLM_HEADER);

        NclmBodyWriter writer(msgbuf);
        writer.WriteByte(static_cast<uint8_t>(NCLM_C2S::HARDWARE_ID));
        if (salted_size > 0)
        {
            writer.WriteBuf(salted_hwid, salted_size);
        }
        writer.Send();
    }

    void SendClientPlatform(goldsrc::sizebuf_t* msgbuf)
    {
#if defined(_WIN32)
        const NCLM_PLATFORM platform = NCLM_PLATFORM::Windows;
#elif defined(__linux__)
        const NCLM_PLATFORM platform = NCLM_PLATFORM::Linux;
#else
#error "Unknown platform for CLIENT_PLATFORM"
#endif

        MSG_WriteByte(msgbuf, clc_ncl_message);
        MSG_WriteLong(msgbuf, NCLM_HEADER);

        NclmBodyWriter writer(msgbuf);
        writer.WriteByte(static_cast<uint8_t>(NCLM_C2S::CLIENT_PLATFORM));
        writer.WriteByte(static_cast<uint8_t>(platform));
        writer.Send();
    }
} // namespace

void CL_UpdateSupportedFeatures()
{
    if (!g_ServerModuleVersion || cls->demoplayback || cls->state < goldsrc::ca_connected)
    {
        return;
    }

    std::string_view features;
    if (render::Device_IsAvailable())
    {
        // The last name uses the literal's terminating NUL.
        features = std::string_view(kRendererFeatures, sizeof(kRendererFeatures));
    }

    if (g_ReportedFeatures == features)
    {
        return;
    }

    goldsrc::sizebuf_t& message = cls->netchan.message;
    int bytes = kFeatureHeaderBytes + static_cast<int>(features.size());
    if ((message.flags & goldsrc::SIZEBUF_OVERFLOWED) || message.maxsize - message.cursize < bytes)
    {
        return;
    }

    MSG_WriteByte(&message, clc_ncl_message);
    MSG_WriteLong(&message, NCLM_HEADER);
    NclmBodyWriter writer(&message);
    writer.WriteByte(static_cast<uint8_t>(NCLM_C2S::SUPPORTED_FEATURES));
    if (!features.empty())
    {
        writer.WriteBuf(reinterpret_cast<const uint8_t*>(features.data()), features.size());
    }
    writer.Send();
    g_ReportedFeatures = features;
}

void SetCareerAudioState(int state)
{
    NCL_PROFILE_SCOPE();

    eng()->SetCareerAudioState.InvokeChained(state);
}

void AddStartupTiming(const char* name)
{
    NCL_PROFILE_SCOPE();

    eng()->AddStartupTiming.InvokeChained(name);
}

void CL_ClearState(goldsrc::qboolean quiet)
{
    NCL_PROFILE_SCOPE();

    eng()->CL_ClearState.InvokeChained(quiet);
}

void CL_Disconnect()
{
    NCL_PROFILE_SCOPE();

    g_ServerModuleVersion.reset();
    g_ReportedFeatures.reset();
    render::GetLifecycle().OnDisconnectBegin();

    cls->connect_time = -99999.0;
    cls->connect_retry = 0;

    PrivateRes_Clear();
    client_stateex.resourcesNeeded.clear();

    *p_g_careerState = goldsrc::CAREER_NONE;

    SetCareerAudioState(0);
    SPR_Shutdown_NoModelFree();
    S_StopAllSounds(true);

    if (cls->demoplayback)
    {
        CL_StopPlayback();
    }
    else if (cls->state == goldsrc::ca_connected || cls->state == goldsrc::ca_active || cls->state == goldsrc::ca_uninitialized ||
             cls->state == goldsrc::ca_connecting)
    {
        if (cls->demorecording)
        {
            CL_Stop_f();
        }

        FS_LogLevelLoadStarted("ExitGame");

        if (cls->passive)
        {
            NET_LeaveGroup(cls->netchan.sock, cls->connect_stream);
            NET_LeaveGroup(cls->netchan.sock, cls->game_stream);
        }
        else if (cls->netchan.remote_address.type != goldsrc::NA_UNUSED)
        {
            char final[32];
            final[0] = goldsrc::clc_stringcmd;
            V_strcpy(&final[1], "dropclient\n");

            Netchan_Transmit(&cls->netchan, 13, reinterpret_cast<uint8_t*>(final));
            Netchan_Transmit(&cls->netchan, 13, reinterpret_cast<uint8_t*>(final));
            Netchan_Transmit(&cls->netchan, 13, reinterpret_cast<uint8_t*>(final));
        }

        cls->state = goldsrc::ca_disconnected;

        goldsrc::netadr_t* cur_addr = p_net_local_adr;
        if (p_g_GameServerAddress->type != goldsrc::NA_LOOPBACK)
        {
            cur_addr = p_g_GameServerAddress;
        }

        SteamUser()->TerminateGameConnection(NET_ToTier1(*cur_addr).GetIPHostByteOrder(), NET_ToTier1(*cur_addr).GetPortHostByteOrder());
        V_memset(p_g_GameServerAddress, 0, sizeof(goldsrc::netadr_t));

        if (Host_IsServerActive())
        {
            Host_ShutdownServer(false);
        }

        // TODO: The original engine calls CloseSecurityModule() here, but there is no hook for it in NextClient yet.
        // Not relevant for CS 1.6, since CS is not shipped as a protected module.
    }

    cls->timedemo = false;
    cls->demoplayback = false;
    cls->signon = 0;

    CL_ClearState(true);

    Netchan_Clear(&cls->netchan);

    scr_downloading->value = -1.0;
    sys_timescale->value = 1.0;
    *p_g_LastScreenUpdateTime = 0.0;

    // GetLocalPlayer() returns cl_entities + stride*(playernum+1) without a
    // null-check on the base; defer the entity-array free past the GameUI
    // notify so a client.dll local-player query during disconnect can't deref
    // a bogus pointer (read AV ~0x0BB8 in client.dll on hot server-switch).
    VGuiWrap2_NotifyOfServerDisconnect();
    StopLoadingProgressBar();

    CL_DeallocateDynamicData();

    hwid::Reset();
    CL_CvarsSandboxClear();
}

void S_BeginPrecaching()
{
    NCL_PROFILE_SCOPE();

    cl->fPrecaching = 1;
}

void S_EndPrecaching()
{
    NCL_PROFILE_SCOPE();

    cl->fPrecaching = 0;
}

void CL_ConnectionlessPacket()
{
    NCL_PROFILE_SCOPE();

    eng()->CL_ConnectionlessPacket.InvokeChained();
}

goldsrc::qboolean CL_IsDevOverviewMode()
{
    NCL_PROFILE_SCOPE();

    return eng()->CL_IsDevOverviewMode.InvokeChained();
}

void CL_SetDevOverView(goldsrc::refdef_t* refdef)
{
    NCL_PROFILE_SCOPE();

    return eng()->CL_SetDevOverView.InvokeChained(refdef);
}

const char* CL_CleanFileName(const char* filename)
{
    NCL_PROFILE_SCOPE();

    const char* pfilename = filename;

    if (COM_CheckString(filename) && filename[0] == '!')
        pfilename = "customization";

    return pfilename;
}

int CL_GetFragmentSize(void* state)
{
    NCL_PROFILE_SCOPE();

    return eng()->CL_GetFragmentSize.InvokeChained(state);
}

void CL_ClearCaches()
{
    NCL_PROFILE_SCOPE();

    for (int i = 1; i < ARRAYSIZE(cl->event_precache) && cl->event_precache[i].pszScript; ++i)
    {
        Mem_Free((void*)cl->event_precache[i].pszScript);
        Mem_Free((void*)cl->event_precache[i].filename);

        Q_memset(&cl->event_precache[i], 0, sizeof(cl->event_precache[i]));
    }
}

void CL_ClearClientState()
{
    NCL_PROFILE_SCOPE();

    // A map reconnect can clear the outgoing buffer while keeping the module session.
    g_ReportedFeatures.reset();
    render::GetLifecycle().OnClientStateClearing();
    CL_NclEntitySyncClear();
    CL_StringRegistryClear();
    render::ServerMaterials_Clear();

    for (auto& frame : cl->frames)
    {
        if (frame.packet_entities.entities)
        {
            Mem_Free(frame.packet_entities.entities);
        }

        frame.packet_entities.entities = nullptr;
        frame.packet_entities.num_entities = 0;
    }

    CL_ClearResourceLists();

    for (auto& player : cl->players)
    {
        COM_ClearCustomizationList(&player.customdata, false);
    }

    CL_ClearCaches();

    Q_memset(cl, 0, sizeof(goldsrc::client_state_t));

    cl->resourcesneeded.pPrev = &cl->resourcesneeded;
    cl->resourcesneeded.pNext = &cl->resourcesneeded;
    cl->resourcesonhand.pPrev = &cl->resourcesonhand;
    cl->resourcesonhand.pNext = &cl->resourcesonhand;

    CL_CreateResourceList();
}

void CL_ConnectClient()
{
    NCL_PROFILE_SCOPE();

    ContinueLoadingProgressBar("ClientConnect", 2, 0.0);

    if (cls->state == goldsrc::ca_connected)
    {
        if (cls->demoplayback == false)
            Con_DPrintf(ConLogType::Info, "Duplicate connect ack. received.  Ignored.\n");

        return;
    }

    cls->userid = 0;
    cls->trueaddress[0] = 0;

    if (Cmd_Argc() > 2)
    {
        cls->userid = V_atoi(Cmd_Argv(1));
        V_strcpy_safe(cls->trueaddress, Cmd_Argv(2));

        if (Cmd_Argc() > 4)
            cls->build_num = V_atoi(Cmd_Argv(4));
    }

    Netchan_Setup(goldsrc::NS_CLIENT, &cls->netchan, *net_from, -1, &cls, CL_GetFragmentSize);

    NET_ClearLagData(true, false);

    if (fs_startup_timings->value != 0.0)
        AddStartupTiming("connection accepted by server");

    if (NET_ToTier1(*net_from).IsLoopback())
        Con_DPrintf(ConLogType::Info, "Connection accepted.\n");
    else
        Con_Printf("Connection accepted by %s\n", NET_AdrToString(*net_from));

    g_ServerModuleVersion.reset();
    g_ReportedFeatures.reset();

    goldsrc::sizebuf_t* msgbuf = &cls->netchan.message;

    if (g_NclmVerificator != nullptr)
    {
        char version[32];
        g_NclmVerificator->GetVersion(version, sizeof(version));

        MSG_WriteByte(msgbuf, clc_ncl_message);
        MSG_WriteLong(msgbuf, NCLM_HEADER_OLD);
        MSG_WriteByte(msgbuf, (int)NCLM_C2S::VERIFICATION_REQUEST);
        MSG_WriteString(msgbuf, version);
    }
    else
    {
        MSG_WriteByte(msgbuf, clc_ncl_message);
        MSG_WriteLong(msgbuf, NCLM_HEADER);
        NclmBodyWriter writer(msgbuf);
        writer.WriteByte((int)NCLM_C2S::DECLARE_VERSION_REQUEST);
        writer.WriteString(va("%d.%d.%d", g_NextClientVersion.major, g_NextClientVersion.minor, g_NextClientVersion.patch));
        writer.Send();
    }

    MSG_WriteByte(msgbuf, goldsrc::clc_stringcmd);
    MSG_WriteString(msgbuf, "new\n");

    cls->state = goldsrc::ca_connected;
    cls->demonum = -1;
    cls->signon = 0;
    cls->lastoutgoingcommand = -1;
    cls->connect_time = *realtime;
    cls->nextcmdtime = *realtime;

    cl->validsequence = 0;
    cl->delta_sequence = -1;
}

bool CL_PrecacheResources()
{
    NCL_PROFILE_SCOPE();

    SetLoadingProgressBarStatusText("#GameUI_PrecachingResources");
    ContinueLoadingProgressBar("ClientConnect", 7, 0.0);

    if (fs_startup_timings->value != (float)0.0)
        AddStartupTiming("begin CL_PrecacheResources()");

    PrivateRes_PrepareToPrecache();

    for (goldsrc::resource_t *pResource = cl->resourcesonhand.pNext, *pNext; pResource != &cl->resourcesonhand; pResource = pNext)
    {
        pNext = pResource->pNext;

        if (FBitSet(pResource->ucFlags, goldsrc::RES_PRECACHED))
            continue;

        switch (pResource->type)
        {
            case goldsrc::t_sound:
                if (FBitSet(pResource->ucFlags, goldsrc::RES_WASMISSING))
                {
                    cl->sound_precache[pResource->nIndex] = nullptr;
                    SetBits(pResource->ucFlags, goldsrc::RES_PRECACHED);
                    break;
                }

                S_BeginPrecaching();
                cl->sound_precache[pResource->nIndex] = S_PrecacheSound(pResource->szFileName);
                S_EndPrecaching();

                if (cl->sound_precache[pResource->nIndex] || !FBitSet(pResource->ucFlags, goldsrc::RES_FATALIFMISSING))
                {
                    SetBits(pResource->ucFlags, goldsrc::RES_PRECACHED);
                    break;
                }

                COM_ExplainDisconnection(true, "Cannot continue without sound %s, disconnecting.", pResource->szFileName);
                CL_Disconnect();
                return false;

            case goldsrc::t_skin:
            case goldsrc::t_generic:
                SetBits(pResource->ucFlags, goldsrc::RES_PRECACHED);
                break;

            case goldsrc::t_model:
                if (pResource->nIndex >= cl->model_precache_count)
                    cl->model_precache_count = std::min(pResource->nIndex + 1, goldsrc::MAX_MODELS);

                if (pResource->szFileName[0] == '*')
                {
                    SetBits(pResource->ucFlags, goldsrc::RES_PRECACHED);
                    break;
                }

                if (fs_lazy_precache->value == 0.0 || !Q_strnicmp(pResource->szFileName, "maps", 4))
                {
                    cl->model_precache[pResource->nIndex] = Mod_ForName(pResource->szFileName, 0, true);
                    if (cl->model_precache[pResource->nIndex])
                        break;
                }
                else
                {
                    cl->model_precache[pResource->nIndex] = Mod_FindName(true, pResource->szFileName);
                }

                if (!cl->model_precache[pResource->nIndex] && pResource->ucFlags)
                {
                    Con_Printf("Model %s not found and not available from server\n", pResource->szFileName);

                    if (FBitSet(pResource->ucFlags, goldsrc::RES_FATALIFMISSING))
                    {
                        COM_ExplainDisconnection(true, "Cannot continue without model %s, disconnecting.", pResource->szFileName);
                        CL_Disconnect();

                        return false;
                    }
                }

                if (!Q_stricmp(pResource->szFileName, "models/player.mdl"))
                    *cl_playerindex = pResource->nIndex;

                SetBits(pResource->ucFlags, goldsrc::RES_PRECACHED);
                break;

            case goldsrc::t_decal:
                if (!FBitSet(pResource->ucFlags, goldsrc::RES_CUSTOM))
                    Draw_DecalSetName(pResource->nIndex, pResource->szFileName);

                SetBits(pResource->ucFlags, goldsrc::RES_PRECACHED);
                break;

            case goldsrc::t_eventscript:
                cl->event_precache[pResource->nIndex].filename = Mem_Strdup(pResource->szFileName);
                cl->event_precache[pResource->nIndex].pszScript = (const char*)COM_LoadFile(pResource->szFileName, 5, 0);

                if (cl->event_precache[pResource->nIndex].pszScript)
                {
                    SetBits(pResource->ucFlags, goldsrc::RES_PRECACHED);
                    break;
                }

                Con_Printf("Script %s not found and not available from server\n", pResource->szFileName);

                if (!FBitSet(pResource->ucFlags, goldsrc::RES_FATALIFMISSING))
                {
                    SetBits(pResource->ucFlags, goldsrc::RES_PRECACHED);
                    break;
                }

                COM_ExplainDisconnection(true, "Cannot continue without script %s, disconnecting.", pResource->szFileName);
                CL_Disconnect();

                return false;
        }
    }

    if (fs_startup_timings->value != 0.0)
        AddStartupTiming("end  CL_PrecacheResources()");

    // To work private resources we need to reinitialize gamedll to pick up new sprites
    eng()->cldll_func->pHudVidInitFunc();

    return true;
}

void CL_HandleNclMessage()
{
    NCL_PROFILE_SCOPE();

    const char* raw_buffer = MSG_ReadString();

    NclmBodyReader body(raw_buffer);
    NCLM_S2C opcode = static_cast<NCLM_S2C>(body.ReadByte());

    switch (opcode)
    {
        case NCLM_S2C::SERVER_HELLO:
            {
                ParseNextClientVersion(body.ReadString(), g_ServerModuleVersion.emplace());
                g_ReportedFeatures.reset();

                goldsrc::sizebuf_t* msgbuf = &cls->netchan.message;
                SendClientPlatform(msgbuf);
                CL_UpdateSupportedFeatures();
                break;
            }

        case NCLM_S2C::VERIFICATION_PAYLOAD:
            {
                std::vector<uint8_t> payload = body.ReadBuf(NCLM_VERIF_ENCRYPTED_PAYLOAD_SIZE);

                if (g_NclmVerificator == nullptr)
                {
                    break;
                }

                uint8_t nonce[NCLM_VERIF_PAYLOAD_SIZE_PADDED];
                V_memset(nonce, 0, sizeof(nonce));

                size_t nonce_size = g_NclmVerificator->DecryptNonce(payload.data(), payload.size(), nonce, sizeof(nonce));
                if (nonce_size != NCLM_VERIF_PAYLOAD_SIZE)
                {
                    break;
                }

                goldsrc::sizebuf_t* msgbuf = &cls->netchan.message;
                SendVerificationResponse(msgbuf, nonce);

                if (g_ServerModuleVersion >= NextClientVersion{1, 6, 0})
                {
                    SendHwidToServer(msgbuf, nonce, nonce_size);
                }
                break;
            }
    }
}

void CL_Send_CvarValue()
{
    NCL_PROFILE_SCOPE();

    // nclm protocol check
    int readcount = *pMsg_readcount;
    long header = MSG_ReadLong();
    if (header == NCLM_HEADER_OLD)
    {
        CL_HandleNclMessage();
        return;
    }
    *pMsg_readcount = readcount;
    // end nclm protocol check

    const char* cvar_name = MSG_ReadString();

    MSG_WriteByte(&cls->netchan.message, goldsrc::clc_cvarvalue);
    if (V_strlen(cvar_name) >= 255)
    {
        MSG_WriteString(&cls->netchan.message, "Bad CVAR request");
        return;
    }

    goldsrc::cvar_t* cvar = Cvar_FindVar(cvar_name);
    if (!cvar)
    {
        MSG_WriteString(&cls->netchan.message, "Bad CVAR request");
        return;
    }

    if (FBitSet(cvar->flags, goldsrc::FCVAR_PRIVILEGED))
        MSG_WriteString(&cls->netchan.message, "CVAR is privileged");
    else if (FBitSet(cvar->flags, goldsrc::FCVAR_SERVER))
        MSG_WriteString(&cls->netchan.message, "CVAR is server-only");
    else if (FBitSet(cvar->flags, goldsrc::FCVAR_PROTECTED))
        MSG_WriteString(&cls->netchan.message, "CVAR is protected");
    else
        MSG_WriteString(&cls->netchan.message, cvar->string);
}

void CL_StopPlayback()
{
    NCL_PROFILE_SCOPE();

    eng()->CL_StopPlayback.InvokeChained();
}
