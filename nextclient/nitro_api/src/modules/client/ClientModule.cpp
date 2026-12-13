#include "ClientModule.h"

#include <utility>

#include <goldsrc/client_api.h>
#include <goldsrc/cstrike/hud_elements.h>
#include <goldsrc/fwd.h>
#include <goldsrc/types.h>

#include "modules/client/studio_animation.h"

namespace nitroapi
{
    namespace
    {
        // Where CHud keeps a member, in the Windows client.dll and in the Linux client.so. GCC
        // aligns the double m_flTimeDelta to 4 rather than 8, which moves everything after it,
        // and the 4-byte wchar_t there makes goldsrc::cstrike::CHudMessage twice as big, which moves the end of
        // the class by a lot more. The Linux numbers are from client.so's debug info, ptype /o CHud.
        constexpr uint32 HudOffset(uint32 windows_offset, uint32 linux_offset)
        {
#ifdef _WIN32

            return windows_offset;
#else

            return linux_offset;
#endif
        }

#ifndef _WIN32
        // the HUD elements are used through our own copies of their classes, which have to match
        static_assert(sizeof(goldsrc::cstrike::CHudAmmo) == 112);
        static_assert(sizeof(goldsrc::cstrike::CHudHealth) == 352);
        static_assert(sizeof(goldsrc::cstrike::CHudNightVision) == 32);
#endif
    } // namespace

    ClientModule::ClientModule(std::shared_ptr<HookStorage> hook_storage, std::shared_ptr<AddressProviderBase> addr_provider) :
        ModuleBase(std::move(hook_storage), std::move(addr_provider))
    {
        client_data_ = std::make_shared<ClientData>();
        client_data_->gHUD = new gamehud_t();
        memset(client_data_->gHUD, 0, sizeof(gamehud_t));

        StudioAnimation_InitializeAccess(studio_animation_);
        RegisterVar(&studio_animation_.right_hand, "cl_righthand");
        RegisterVar(&studio_animation_.shield, "g_bHoldingShield");
        RegisterVar(&studio_animation_.is_czero, "isCZ");
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioSetupBones>(&studio_animation_.StudioSetupBones);
        RegisterStudioMethod<StaticHookId::CGameStudioModelRenderer__StudioSetupBones>(&studio_animation_.GameStudioSetupBones);
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioGetAnim>(&studio_animation_.StudioGetAnim);
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioEstimateInterpolant>(&studio_animation_.StudioEstimateInterpolant);
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioEstimateFrame>(&studio_animation_.StudioEstimateFrame);
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioSlerpBones>(&studio_animation_.StudioSlerpBones);
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioCalcBoneAdj>(&studio_animation_.StudioCalcBoneAdj);
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioCalcBoneQuaterion>(&studio_animation_.StudioCalcBoneQuaterion);
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioCalcBonePosition>(&studio_animation_.StudioCalcBonePosition);
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioCalcRotations>(&studio_animation_.StudioCalcRotations);
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioSaveBones>(&studio_animation_.StudioSaveBones);
        RegisterStudioMethod<StaticHookId::CStudioModelRenderer__StudioMergeBones>(&studio_animation_.StudioMergeBones);

        RegisterVar(&client_data_->hud_weapons, "gWR");
        RegisterVar(&client_data_->g_iShotsFired, "g_iShotsFired");
        RegisterVar(&client_data_->g_PlayerExtraInfo, "g_PlayerExtraInfo");
        RegisterVar(&client_data_->gEngfuncs, "gEngfuncs");
        RegisterVar(&client_data_->g_sayTextLine, "g_sayTextLine");
        RegisterVar(&client_data_->line_height, "line_height");

        RegisterFuncCdecl<StaticHookId::UserMsg_MOTD>(&client_data_->UserMsg_MOTD);
        RegisterFuncCdecl<StaticHookId::UserMsg_AmmoX>(&client_data_->UserMsg_AmmoX);
        RegisterFuncCdecl<StaticHookId::UserMsg_SetFOV>(&client_data_->UserMsg_SetFOV);
        RegisterFuncCdecl<StaticHookId::UserMsg_CurWeapon>(&client_data_->UserMsg_CurWeapon);
        RegisterFuncCdecl<StaticHookId::UserMsg_InitHUD>(&client_data_->UserMsg_InitHUD);
        RegisterFuncCdecl<StaticHookId::UserMsg_DeathMsg>(&client_data_->UserMsg_DeathMsg);
        RegisterFuncCdecl<StaticHookId::UserMsg_TextMsg>(&client_data_->UserMsg_TextMsg);
        RegisterFuncCdecl<StaticHookId::UserMsg_BombDrop>(&client_data_->UserMsg_BombDrop);
        RegisterFuncCdecl<StaticHookId::UserMsg_BombPickup>(&client_data_->UserMsg_BombPickup);
        RegisterFuncCdecl<StaticHookId::UserMsg_HostagePos>(&client_data_->UserMsg_HostagePos);
        RegisterFuncCdecl<StaticHookId::UserMsg_HostageK>(&client_data_->UserMsg_HostageK);
        RegisterFuncCdecl<StaticHookId::UserMsg_ResetHUD>(&client_data_->UserMsg_ResetHUD);
        RegisterFuncCdecl<StaticHookId::UserMsg_Radar>(&client_data_->UserMsg_Radar);
        RegisterFuncCdecl<StaticHookId::ScrollTextUp>(&client_data_->ScrollTextUp);

        RegisterFuncCdecl<StaticHookId::CLDLL_Initialize>(&client_data_->CLDLL_Initialize);
        RegisterFuncCdecl<StaticHookId::HUD_Init>(&client_data_->HUD_Init);
        RegisterFuncCdecl<StaticHookId::HUD_VidInit>(&client_data_->HUD_VidInit);
        RegisterFuncCdecl<StaticHookId::HUD_Redraw>(&client_data_->HUD_Redraw);
        RegisterFuncCdecl<StaticHookId::HUD_UpdateClientData>(&client_data_->HUD_UpdateClientData);
        RegisterFuncCdecl<StaticHookId::HUD_Reset>(&client_data_->HUD_Reset);
        RegisterFuncCdecl<StaticHookId::HUD_PlayerMove>(&client_data_->HUD_PlayerMove);
        RegisterFuncCdecl<StaticHookId::HUD_PlayerMoveInit>(&client_data_->HUD_PlayerMoveInit);
        RegisterFuncCdecl<StaticHookId::HUD_PlayerMoveTexture>(&client_data_->HUD_PlayerMoveTexture);
        RegisterFuncCdecl<StaticHookId::IN_ActivateMouse>(&client_data_->IN_ActivateMouse);
        RegisterFuncCdecl<StaticHookId::IN_DeactivateMouse>(&client_data_->IN_DeactivateMouse);
        RegisterFuncCdecl<StaticHookId::IN_MouseEvent>(&client_data_->IN_MouseEvent);
        RegisterFuncCdecl<StaticHookId::IN_ClearStates>(&client_data_->IN_ClearStates);
        RegisterFuncCdecl<StaticHookId::IN_Accumulate>(&client_data_->IN_Accumulate);
        RegisterFuncCdecl<StaticHookId::CL_CreateMove>(&client_data_->CL_CreateMove);
        RegisterFuncCdecl<StaticHookId::CL_IsThirdPerson>(&client_data_->CL_IsThirdPerson);
        RegisterFuncCdecl<StaticHookId::CL_CameraOffset>(&client_data_->CL_CameraOffset);
        RegisterFuncCdecl<StaticHookId::KB_Find>(&client_data_->KB_Find);
        RegisterFuncCdecl<StaticHookId::CAM_Think>(&client_data_->CAM_Think);
        RegisterFuncCdecl<StaticHookId::V_CalcRefdef>(&client_data_->V_CalcRefdef);
        RegisterFuncCdecl<StaticHookId::HUD_AddEntity>(&client_data_->HUD_AddEntity);
        RegisterFuncCdecl<StaticHookId::HUD_CreateEntities>(&client_data_->HUD_CreateEntities);
        RegisterFuncCdecl<StaticHookId::HUD_DrawNormalTriangles>(&client_data_->HUD_DrawNormalTriangles);
        RegisterFuncCdecl<StaticHookId::HUD_DrawTransparentTriangles>(&client_data_->HUD_DrawTransparentTriangles);
        RegisterFuncCdecl<StaticHookId::HUD_StudioEvent>(&client_data_->HUD_StudioEvent);
        RegisterFuncCdecl<StaticHookId::HUD_PostRunCmd>(&client_data_->HUD_PostRunCmd);
        RegisterFuncCdecl<StaticHookId::HUD_Shutdown>(&client_data_->HUD_Shutdown);
        RegisterFuncCdecl<StaticHookId::HUD_TxferLocalOverrides>(&client_data_->HUD_TxferLocalOverrides);
        RegisterFuncCdecl<StaticHookId::HUD_ProcessPlayerState>(&client_data_->HUD_ProcessPlayerState);
        RegisterFuncCdecl<StaticHookId::HUD_TxferPredictionData>(&client_data_->HUD_TxferPredictionData);
        RegisterFuncCdecl<StaticHookId::Demo_ReadBuffer>(&client_data_->Demo_ReadBuffer);
        RegisterFuncCdecl<StaticHookId::HUD_ConnectionlessPacket>(&client_data_->HUD_ConnectionlessPacket);
        RegisterFuncCdecl<StaticHookId::HUD_GetHullBounds>(&client_data_->HUD_GetHullBounds);
        RegisterFuncCdecl<StaticHookId::HUD_Frame>(&client_data_->HUD_Frame);
        RegisterFuncCdecl<StaticHookId::HUD_Key_Event>(&client_data_->HUD_Key_Event);
        RegisterFuncCdecl<StaticHookId::HUD_TempEntUpdate>(&client_data_->HUD_TempEntUpdate);
        RegisterFuncCdecl<StaticHookId::HUD_GetUserEntity>(&client_data_->HUD_GetUserEntity);
        RegisterFuncCdecl<StaticHookId::HUD_VoiceStatus>(&client_data_->HUD_VoiceStatus);
        RegisterFuncCdecl<StaticHookId::HUD_DirectorMessage>(&client_data_->HUD_DirectorMessage);
        RegisterFuncCdecl<StaticHookId::HUD_GetStudioModelInterface>(&client_data_->HUD_GetStudioModelInterface);

        if (IsWindows())
        {
            RegisterFuncThiscall<StaticHookId::CHudBattery__Draw>(&client_data_->CHudBattery__Draw);
            RegisterFuncThiscall<StaticHookId::CHudAccountBalance__Draw>(&client_data_->CHudAccountBalance__Draw);
            RegisterFuncThiscall<StaticHookId::CHudAmmo__Draw>(&client_data_->CHudAmmo__Draw);
            RegisterFuncThiscall<StaticHookId::CHudAmmo__DrawWList>(&client_data_->CHudAmmo__DrawWList);
            RegisterFuncThiscall<StaticHookId::CHudAmmoSecondary__Draw>(&client_data_->CHudAmmoSecondary__Draw);
            RegisterFuncThiscall<StaticHookId::CHudRoundTimer__Draw>(&client_data_->CHudRoundTimer__Draw);
            RegisterFuncThiscall<StaticHookId::CHudStatusIcons__Draw>(&client_data_->CHudStatusIcons__Draw);
            RegisterFuncThiscall<StaticHookId::CHudProgressBar__Draw>(&client_data_->CHudProgressBar__Draw);
            RegisterFuncThiscall<StaticHookId::CHudFlashlight__Draw>(&client_data_->CHudFlashlight__Draw);
            RegisterFuncThiscall<StaticHookId::CHudTrain__Draw>(&client_data_->CHudTrain__Draw);
            RegisterFuncThiscall<StaticHookId::CHudAmmo__DrawCrosshair>(&client_data_->CHudAmmo__DrawCrosshair);
            RegisterFuncThiscall<StaticHookId::CHudHealth__Draw>(&client_data_->CHudHealth__Draw);
            RegisterFuncThiscall<StaticHookId::CHudHealth__DrawRadar>(&client_data_->CHudHealth__DrawRadar);
            RegisterFuncThiscall<StaticHookId::CHudHealth__GetAllPlayersInfo>(&client_data_->CHudHealth__GetAllPlayersInfo);
            RegisterFuncThiscall<StaticHookId::CHudDeathNotice__Draw>(&client_data_->CHudDeathNotice__Draw);
            RegisterFuncThiscall<StaticHookId::CHudSayText__EnsureTextFitsInOneLineAndWrapIfHaveTo>(
                &client_data_->CHudSayText__EnsureTextFitsInOneLineAndWrapIfHaveTo
            );
            RegisterFuncThiscall<StaticHookId::SayTextLine__Colorize>(&client_data_->SayTextLine__Colorize);
            RegisterFuncThiscall<StaticHookId::CHudVGUI2Print__GetStringSize>(&client_data_->CHudVGUI2Print__GetStringSize);
        }
        else
        {
            RegisterFuncCdecl<StaticHookId::CHudBattery__Draw>(&client_data_->CHudBattery__Draw);
            RegisterFuncCdecl<StaticHookId::CHudAccountBalance__Draw>(&client_data_->CHudAccountBalance__Draw);
            RegisterFuncCdecl<StaticHookId::CHudAmmo__Draw>(&client_data_->CHudAmmo__Draw);
            RegisterFuncCdecl<StaticHookId::CHudAmmo__DrawWList>(&client_data_->CHudAmmo__DrawWList);
            RegisterFuncCdecl<StaticHookId::CHudAmmoSecondary__Draw>(&client_data_->CHudAmmoSecondary__Draw);
            RegisterFuncCdecl<StaticHookId::CHudRoundTimer__Draw>(&client_data_->CHudRoundTimer__Draw);
            RegisterFuncCdecl<StaticHookId::CHudStatusIcons__Draw>(&client_data_->CHudStatusIcons__Draw);
            RegisterFuncCdecl<StaticHookId::CHudProgressBar__Draw>(&client_data_->CHudProgressBar__Draw);
            RegisterFuncCdecl<StaticHookId::CHudFlashlight__Draw>(&client_data_->CHudFlashlight__Draw);
            RegisterFuncCdecl<StaticHookId::CHudTrain__Draw>(&client_data_->CHudTrain__Draw);
            RegisterFuncCdecl<StaticHookId::CHudAmmo__DrawCrosshair>(&client_data_->CHudAmmo__DrawCrosshair);
            RegisterFuncCdecl<StaticHookId::CHudHealth__Draw>(&client_data_->CHudHealth__Draw);
            RegisterFuncCdecl<StaticHookId::CHudHealth__DrawRadar>(&client_data_->CHudHealth__DrawRadar);
            RegisterFuncCdecl<StaticHookId::CHudHealth__GetAllPlayersInfo>(&client_data_->CHudHealth__GetAllPlayersInfo);
            RegisterFuncCdecl<StaticHookId::CHudDeathNotice__Draw>(&client_data_->CHudDeathNotice__Draw);
            RegisterFuncCdecl<StaticHookId::CHudSayText__EnsureTextFitsInOneLineAndWrapIfHaveTo>(
                &client_data_->CHudSayText__EnsureTextFitsInOneLineAndWrapIfHaveTo
            );
            RegisterFuncCdecl<StaticHookId::SayTextLine__Colorize>(&client_data_->SayTextLine__Colorize);
            RegisterFuncCdecl<StaticHookId::CHudVGUI2Print__GetStringSize>(&client_data_->CHudVGUI2Print__GetStringSize);
        }
    }

    ClientModule::~ClientModule()
    {
        client_data_->studio_animation = nullptr;

        for (const auto& unsub : unsubscribers_)
        {
            unsub->Unsubscribe();
        }
    }

    void ClientModule::OnLibraryLoaded(nitro_utils::SysModule hModule)
    {
        ModuleBase::OnLibraryLoaded(hModule);

        uint32 hud = addr_provider_->FindAddress(hModule, "gHUD");

        client_data_->gHUD->m_pHudList = reinterpret_cast<goldsrc::cstrike::HUDLIST**>(hud + 0x0);
        client_data_->gHUD->m_pSpriteList = reinterpret_cast<goldsrc::client_sprite_t**>(hud + 0xC);
        client_data_->gHUD->m_iSpriteCount = (int*)(hud + 0x10);
        client_data_->gHUD->m_iSpriteCountAllRes = (int*)(hud + 0x14);
        client_data_->gHUD->m_flMouseSensitivity = (float*)(hud + 0x18);
        client_data_->gHUD->m_flTime = (float*)(hud + 0x24);
        client_data_->gHUD->m_fOldTime = (float*)(hud + 0x28);
        client_data_->gHUD->m_flTimeDelta = (double*)(hud + HudOffset(0x30, 0x2C));
        client_data_->gHUD->m_vecOrigin = (Vector*)(hud + HudOffset(0x38, 0x34));
        client_data_->gHUD->m_vecAngles = (Vector*)(hud + HudOffset(0x44, 0x40));
        client_data_->gHUD->m_iKeyBits = (int*)(hud + HudOffset(0x50, 0x4C));
        client_data_->gHUD->m_iHideHUDDisplay = (int*)(hud + HudOffset(0x54, 0x50));
        client_data_->gHUD->m_iFOV = (int*)(hud + HudOffset(0x58, 0x54));
        client_data_->gHUD->m_Teamplay = (int*)(hud + HudOffset(0x5C, 0x58));
        client_data_->gHUD->m_iRes = (int*)(hud + HudOffset(0x60, 0x5C));
        client_data_->gHUD->m_pPlayerFOV = reinterpret_cast<int (*)[64]>(hud + HudOffset(0x6C, 0x68));
        client_data_->gHUD->m_iFontHeight = (int*)(hud + HudOffset(0x16C, 0x168));
        client_data_->gHUD->m_iFontEngineHeight = (int*)(hud + HudOffset(0x170, 0x16C));
        client_data_->gHUD->m_rghSprites = reinterpret_cast<goldsrc::HSPRITE_t**>(hud + HudOffset(0x178, 0x174));
        client_data_->gHUD->m_rgrcRects = reinterpret_cast<goldsrc::wrect_t**>(hud + HudOffset(0x17C, 0x178));

        client_data_->gHUD->m_rgszSpriteNames = reinterpret_cast<char**>(hud + HudOffset(0x180, 0x17C));
        client_data_->gHUD->m_iWeaponBits = (int*)(hud + HudOffset(0x4748, 0x6B40));
        client_data_->gHUD->m_fPlayerDead = (bool*)(hud + HudOffset(0x474C, 0x6B44));

        // Commented offsets below confirmed against client.dll (Windows) by disassembly; Linux (client.so) not checked.
        // UNVERIFIED = offset not confirmed by disassembly and likely wrong; verify before enabling.

        //        client_data_->gHUD->m_iIntermission = (int*)(hud + 0x6B4C); // UNVERIFIED
        client_data_->gHUD->m_HUD_number_0 = (int*)(hud + HudOffset(0x4754, 0x6B4C));
        //        client_data_->gHUD->m_flCheatCheckTime = (float*)(hud + 0x4758);
        //        client_data_->gHUD->m_flExpensiveCheckTime = (float*)(hud + 0x475C);
        //        client_data_->gHUD->m_bRenderGunSmoke = (bool*)(hud + 0x6B5C); // UNVERIFIED
        //        client_data_->gHUD->m_fGLTEXSORT = (float*)(hud + 0x6B60); // UNVERIFIED
        //        client_data_->gHUD->m_flGLZMAX = (float*)(hud + 0x6B64); // UNVERIFIED
        //        client_data_->gHUD->m_bSoftwaremode = (bool*)(hud + 0x6B68); // UNVERIFIED
        //        client_data_->gHUD->m_bShowTimer = (bool*)(hud + 0x6B69); // UNVERIFIED
        //        client_data_->gHUD->m_autoBuyStringSent = (bool*)(hud + 0x6B6A); // UNVERIFIED
        //        client_data_->gHUD->m_rebuyStringSent = (bool*)(hud + 0x6B6C); // UNVERIFIED
        client_data_->gHUD->m_Ammo = (goldsrc::cstrike::CHudAmmo*)(hud + HudOffset(0x184, 0x180));
        client_data_->gHUD->m_Health = (goldsrc::cstrike::CHudHealth*)(hud + HudOffset(0x1F4, 0x1F0));
        client_data_->gHUD->m_Spectator = (goldsrc::cstrike::CHudSpectator*)(hud + HudOffset(0x358, 0x350));
        //        client_data_->gHUD->m_Geiger = (goldsrc::cstrike::CHudGeiger*)(hud + 0x1AC0);
        client_data_->gHUD->m_Battery = reinterpret_cast<goldsrc::cstrike::CHudBattery*>(hud + HudOffset(0x1AD8, 0x1AD0));
        //        client_data_->gHUD->m_Train = (goldsrc::cstrike::CHudTrain*)(hud + 0x1B08);
        //        client_data_->gHUD->m_Flash = (goldsrc::cstrike::CHudFlashlight*)(hud + 0x1B24);
        //        client_data_->gHUD->m_Message = (goldsrc::cstrike::CHudMessage*)(hud + 0x1B64);
        //        client_data_->gHUD->m_StatusBar = (goldsrc::cstrike::CHudStatusBar*)(hud + 0x3CCC);
        //        client_data_->gHUD->m_DeathNotice = (goldsrc::cstrike::CHudDeathNotice*)(hud + 0x3E08);
        //        client_data_->gHUD->m_SayText = (goldsrc::cstrike::CHudSayText*)(hud + 0x3E30);
        //        client_data_->gHUD->m_Menu = (goldsrc::cstrike::CHudMenu*)(hud + 0x3E4C);
        client_data_->gHUD->m_AmmoSecondary = reinterpret_cast<goldsrc::cstrike::CHudAmmoSecondary*>(hud + HudOffset(0x3E70, 0x5E68));
        //        client_data_->gHUD->m_TextMessage = (goldsrc::cstrike::CHudTextMessage*)(hud + 0x5E98); // UNVERIFIED
        //        client_data_->gHUD->m_StatusIcons = (goldsrc::cstrike::CHudStatusIcons*)(hud + 0x3E9C);
        client_data_->gHUD->m_accountBalance = reinterpret_cast<goldsrc::cstrike::CHudAccountBalance*>(hud + HudOffset(0x3FA0, 0x5F98));
        //        client_data_->gHUD->m_roundTimer = (goldsrc::cstrike::CHudRoundTimer*)(hud + 0x3FA0);
        //        client_data_->gHUD->m_progressBar = (goldsrc::cstrike::CHudProgressBar*)(hud + 0x3FDC);
        client_data_->gHUD->m_NightVision = (goldsrc::cstrike::CHudNightVision*)(hud + HudOffset(0x4048, 0x6040));
        //        client_data_->gHUD->m_careerTaskTimer = (goldsrc::cstrike::CHudCareerTaskTimer*)(hud + 0x400C);
        //        client_data_->gHUD->m_scenarioStatus = (goldsrc::cstrike::CHudScenarioStatus*)(hud + 0x4068);
        //        client_data_->gHUD->m_sniperScope = (goldsrc::cstrike::CHudSniperScope*)(hud + 0x40DC);
        client_data_->gHUD->m_VGUI2Print = (goldsrc::cstrike::CHudVGUI2Print*)(hud + HudOffset(0x4104, 0x60FC));
        client_data_->gHUD->m_scrinfo = reinterpret_cast<goldsrc::SCREENINFO*>(hud + HudOffset(0x4534, 0x692C));

        if (StudioAnimation_IsResolved(studio_animation_))
        {
            client_data_->studio_animation = &studio_animation_;
        }
        else
        {
            LOG(WARNING) << "Studio animation bindings could not be resolved.";
        }
    }

    void ClientModule::OnLibraryUnload()
    {
        client_data_->studio_animation = nullptr;

        delete client_data_->gHUD;
        client_data_->gHUD = nullptr;

        ModuleBase::OnLibraryUnload();
    }
} // namespace nitroapi
