#pragma once

#include <nitroapi/NitroApiHelper.h>

#include "AvatarRequests.h"
#include "HudBase.h"
#include "ScoreboardVisibility.h"

class HudScoreboardAvatars : public HudBase, private nitroapi::NitroApiHelper
{
    hud::AvatarRequests requests_;
    const goldsrc::cvar_t* show_avatars_{};

public:
    explicit HudScoreboardAvatars(nitroapi::NitroApiInterface* api);
    ~HudScoreboardAvatars() override;

    void Init() override;
    void InitHUDData() override;
    void Update(hud::ScoreboardVisibility& scoreboard);
};
