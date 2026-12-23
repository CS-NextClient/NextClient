#pragma once

#include <span>
#include <string>
#include <unordered_map>

#include "hud/radar/control/Control.h"
#include "hud/radar/RadarFrame.h"
#include "hud/radar/render/RadarDraw.h"

namespace goldsrc
{
    struct model_t;
}

class ServerLayer
{
    std::unordered_map<std::string, int> handles_;

public:
    void BeginFrame(const radar::control::State& state);
    void ResetSprites();
    void DrawSprites(const RadarFrame& frame, std::span<const radar::control::Sprite> sprites, bool upper);
    void DrawInterference(const RadarFrame& frame, RadarSignalMarker marker = {});
    void DrawCover(const RadarFrame& frame, const radar::control::Cover& cover);

private:
    const goldsrc::model_t* FindOrLoadModel(const std::string& asset);
};
