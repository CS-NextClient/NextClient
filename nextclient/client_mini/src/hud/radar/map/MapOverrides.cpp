#include "MapOverrides.h"

#include <algorithm>
#include <utility>

#include "MapObjectives.h"

bool MapOverrides_Parse(std::span<const std::string> tokens, RadarMapOverrides& out, std::string& error)
{
    RadarMapOverrides parsed;
    error.clear();

    if (!tokens.empty() && tokens.front() == "radar_layers")
    {
        if (!MapLayerOverrides_Parse(tokens, parsed.layers.emplace(), error))
        {
            return false;
        }

        out = std::move(parsed);
        return true;
    }

    if (tokens.size() < 3 || tokens[0] != "radar" || tokens[1] != "{" || tokens.back() != "}")
    {
        error = "Expected radar block.";
        return false;
    }

    size_t end = tokens.size() - 1;
    size_t position = 2;

    while (position < end)
    {
        if (tokens[position] == "bomb_sites")
        {
            position++;

            if (!parsed.bomb_sites.empty() || position == end || tokens[position].empty() ||
                tokens[position].size() > RadarMapObjectives::kMaxSites ||
                !std::all_of(tokens[position].begin(), tokens[position].end(), [](char c) { return c >= 'A' && c <= 'Z'; }))
            {
                error = "Expected one bomb_sites value with one uppercase letter per site.";
                return false;
            }

            parsed.bomb_sites = tokens[position++];
            continue;
        }

        if (tokens[position] != "layers" || parsed.layers)
        {
            error = "Expected a single layers block or bomb_sites value.";
            return false;
        }

        size_t consumed = 0;
        if (!MapLayerOverrides_Parse(tokens.subspan(position, end - position), parsed.layers.emplace(), error, &consumed))
        {
            return false;
        }

        position += consumed;
    }

    out = std::move(parsed);
    return true;
}

void MapOverrides_AssignSiteLetters(std::span<BombSite> sites, std::string_view letters)
{
    bool use_letters = !letters.empty() && letters.size() == sites.size();

    if (!use_letters && std::all_of(sites.begin(), sites.end(), [](const BombSite& site) { return site.label[0] != 0; }))
    {
        return;
    }

    // Keep entity order for vertically stacked sites sharing the same world X.
    std::stable_sort(sites.begin(), sites.end(), [](const BombSite& a, const BombSite& b) { return a.pos.x < b.pos.x; });

    for (size_t i = 0; i < sites.size(); i++)
    {
        sites[i].label[0] = use_letters ? letters[i] : (char)('A' + i);
        sites[i].label[1] = '\0';
    }
}
