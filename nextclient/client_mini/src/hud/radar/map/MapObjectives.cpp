#include "MapObjectives.h"

#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <span>

#include "main.h"

#include <strtools.h>
#include <goldsrc/client_api.h>
#include <goldsrc/engine/model.h>
#include <goldsrc/format/bsp.h>

#include "MapOverrides.h"
#include "hud/radar/RadarLimits.h"
#include "hud/radar/integration/RadarUtil.h"

namespace
{
    // CHostage::Precache gives a hostage this model when its map entity names none.
    constexpr char kHostageDefaultModel[] = "models/scientist.mdl";
} // namespace

void RadarMapObjectives::EnsureLoaded(std::string_view letters)
{
    goldsrc::model_t* world = gEngfuncs.hudGetModelByIndex(1);

    if (!world || !world->entities || !world->submodels)
    {
        if (loaded_map_[0] || site_count_ || hostage_count_ || !hostage_models_.empty())
        {
            ++revision_;
        }
        std::fill(std::begin(sites_), std::end(sites_), BombSite{});
        site_count_ = 0;
        hostage_count_ = 0;
        hostage_models_.clear();
        loaded_map_[0] = '\0';
        loaded_letters_.clear();
        return;
    }

    if (std::strcmp(world->name, loaded_map_) == 0 && loaded_letters_ == letters)
    {
        return;
    }

    V_strcpy_safe(loaded_map_, world->name);
    loaded_letters_ = letters;

    std::fill(std::begin(sites_), std::end(sites_), BombSite{});
    site_count_ = 0;
    hostage_count_ = 0;
    hostage_models_.clear();
    Parse(world);

    if (!letters.empty() && letters.size() != (size_t)site_count_)
    {
        gEngfuncs.Con_Printf("radar: %s: bomb_sites count differs from the map, using automatic labels.\n", loaded_map_);
    }

    MapOverrides_AssignSiteLetters({sites_, (size_t)site_count_}, letters);
    ++revision_;
}

char* RadarMapObjectives::ParseEntityKeys(char* data, EntityKeys& out)
{
    char token[kComParseTokenSize];

    out = EntityKeys{};

    while (true)
    {
        data = gEngfuncs.COM_ParseFile(data, token);

        if (!data || token[0] == '}')
        {
            return data;
        }

        char key[64];
        V_strcpy_safe(key, token);

        data = gEngfuncs.COM_ParseFile(data, token);

        if (!data)
        {
            return data;
        }

        if (!std::strcmp(key, "classname"))
        {
            V_strcpy_safe(out.classname, token);
        }
        else if (!std::strcmp(key, "model"))
        {
            V_strcpy_safe(out.model, token);
        }
        else if (!std::strcmp(key, "target"))
        {
            V_strcpy_safe(out.target, token);
        }
        else if (!std::strcmp(key, "targetname"))
        {
            V_strcpy_safe(out.targetname, token);
        }
        else if (!std::strcmp(key, "origin"))
        {
            char* p = token;
            out.origin[0] = std::strtof(p, &p);
            out.origin[1] = std::strtof(p, &p);
            out.origin[2] = std::strtof(p, &p);
            out.has_origin = true;
        }
    }
}

bool RadarMapObjectives::BombSiteBounds(goldsrc::model_t* world, const EntityKeys& keys, ncl_math::Aabb3& out)
{
    if (keys.model[0] == '*')
    {
        int n = atoi(keys.model + 1);

        if (n < 0 || n >= world->numsubmodels)
        {
            return false;
        }

        goldsrc::dmodel_t& sm = world->submodels[n];
        out = {ncl_math::Vector3::Ref(sm.mins), ncl_math::Vector3::Ref(sm.maxs)};

        return true;
    }

    if (keys.has_origin)
    {
        out = {ncl_math::Vector3::Ref(keys.origin), ncl_math::Vector3::Ref(keys.origin)};

        return true;
    }

    return false;
}

void RadarMapObjectives::Parse(goldsrc::model_t* world)
{
    char* data = world->entities;
    char token[kComParseTokenSize];
    char site_names[kMaxSites][32] = {};

    while ((data = gEngfuncs.COM_ParseFile(data, token)) != nullptr)
    {
        if (token[0] != '{')
        {
            continue;
        }

        EntityKeys keys;
        data = ParseEntityKeys(data, keys);

        // Both classnames map to CHostage server-side (hostage.cpp LINK_ENTITY_TO_CLASS).
        if (!std::strcmp(keys.classname, "hostage_entity") || !std::strcmp(keys.classname, "monster_scientist"))
        {
            hostage_count_++;

            const char* model = keys.model[0] ? keys.model : kHostageDefaultModel;

            if (std::ranges::find(hostage_models_, model) == hostage_models_.end())
            {
                hostage_models_.emplace_back(model);
            }

            continue;
        }

        bool is_site =
            !std::strcmp(keys.classname, "func_bomb_target") || !std::strcmp(keys.classname, "info_bomb_target");

        if (!is_site)
        {
            continue;
        }

        ncl_math::Aabb3 bounds;

        if (!BombSiteBounds(world, keys, bounds))
        {
            continue;
        }

        // Several brushes can make up one site (de_prodigy target1 x3); merge by name so it counts once.
        const char* site_name = keys.target[0] ? keys.target : keys.targetname;

        bool merged = false;

        if (site_name[0])
        {
            for (int i = 0; i < site_count_; i++)
            {
                if (!stricmp(site_names[i], site_name))
                {
                    sites_[i].volumes.push_back(bounds);
                    merged = true;
                    break;
                }
            }
        }

        if (merged || site_count_ >= kMaxSites)
        {
            continue;
        }

        char letter = RadarUtil_DetectSiteLetter(keys.target);

        if (!letter)
        {
            letter = RadarUtil_DetectSiteLetter(keys.targetname);
        }

        V_strcpy_safe(site_names[site_count_], site_name);

        sites_[site_count_] = BombSite{};
        sites_[site_count_].pos = (bounds.min + bounds.max) * 0.5f;
        sites_[site_count_].volumes.push_back(bounds);
        sites_[site_count_].label[0] = letter; // 0 when the map does not name it
        sites_[site_count_].label[1] = '\0';
        site_count_++;
    }
}
