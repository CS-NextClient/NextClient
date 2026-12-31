#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "hud/radar/map/layers/MapLayerOverrides.h"

struct BombSite;

struct RadarMapOverrides
{
    std::optional<RadarLayerOverrides> layers;
    std::string bomb_sites;
};

bool MapOverrides_Parse(std::span<const std::string> tokens, RadarMapOverrides& out, std::string& error);
void MapOverrides_AssignSiteLetters(std::span<BombSite> sites, std::string_view letters);
