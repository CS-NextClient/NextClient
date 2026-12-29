#pragma once

#include <memory>
#include <goldsrc/cvar.h>

#include "HudAmmo.h"
#include "hud/HudAppearance.h"
#include "HudHealth.h"
#include "HudCrosshair.h"
#include "HudDamageIcons.h"
#include "HudDamageDirection.h"
#include "HudRadar.h"
#include "HudRadarAdvanced.h"
#include "HudDeathNotice.h"
#include "ScoreboardVisibility.h"
#include "hud_sprite/hud_sprite_store.h"

class HudScoreboardAvatars;

class GameHud
{
    HudAppearance appearance_;
    hud::ScoreboardVisibility scoreboard_visibility_;
    std::shared_ptr<HudHealth> health_;
    std::shared_ptr<HudCrosshair> crosshair_;
    std::shared_ptr<HudSpriteStore> sprite_store_;
    std::shared_ptr<HudDamageIcons> damage_icons_;
    std::shared_ptr<HudDamageDirection> damage_direction_;
    std::shared_ptr<HudRadar> radar_;
    std::shared_ptr<HudRadarAdvanced> radar_advanced_;
    std::shared_ptr<HudDeathNotice> death_notice_;
    std::shared_ptr<HudAmmo> ammo_;
    std::shared_ptr<HudScoreboardAvatars> scoreboard_avatars_;

    std::vector<std::shared_ptr<HudBase>> all_hud_;

public:
    GameHud(
        nitroapi::NitroApiInterface* nitro_api,
        radar::integration::Performance& performance,
        taskcoro::TaskCoroImplInterface& scheduler
    );
    void Shutdown();

    void Init();
    void VidInit();
    void BeginFrame();
    void Draw(float time);
    void DrawRadar(float time);
    void PrepareRadar();
    void UpdateRadarScoreboard(bool hud_visible);
    void Think(float time);
    void Reset();
    void InitHUDData();		// called every time a server is connected to

    [[nodiscard]] HudAmmo& get_ammo() const
    {
        return *ammo_;
    }

    [[nodiscard]] std::shared_ptr<HudSpriteStore> get_sprite_store() const { return sprite_store_; }
    [[nodiscard]] std::shared_ptr<HudDeathNotice> get_deathnotice() const { return death_notice_; }

private:
    void FetchCvars();

public:
    goldsrc::cvar_t* cl_righthand;
};
