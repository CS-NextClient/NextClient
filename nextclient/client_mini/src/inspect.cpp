#include "inspect.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string_view>

#include <goldsrc/cstrike/weapons.h>
#include <goldsrc/engine/model.h>
#include <nitro_utils/string_utils.h>

#include "main.h"
#include "utils.h"

namespace
{
    using namespace goldsrc::cstrike;

    struct InspectAnimation
    {
        const goldsrc::model_t* model{};
        int weapon_id{};
        int sequence{};
        int idle_sequence{};
        float request_time{};
        float end_time{};
        float anim_time{};
        bool started{};
    };

    constexpr int kNoSequence = -1;
    constexpr int kHeaderSize = sizeof(goldsrc::studiohdr_t);
    constexpr int kSequenceSize = sizeof(goldsrc::mstudioseqdesc_t);
    constexpr nitro_utils::CompareOptions kIgnoreCase = nitro_utils::CompareOptions::RegisterIndependent;
    constexpr std::string_view kAnimationPrefix = "anim_";

    constexpr int kDefaultInspectSequences[] = {
        kNoSequence, // none
        7, // p228
        13, // glock
        5, // scout
        kNoSequence, // hegrenade
        7, // xm1014
        kNoSequence, // c4
        6, // mac10
        6, // aug
        kNoSequence, // smokegrenade
        16, // elite
        6, // fiveseven
        6, // ump45
        5, // sg550
        6, // galil
        6, // famas
        16, // usp
        13, // glock18
        6, // awp
        6, // mp5n
        5, // m249
        7, // m3
        14, // m4a1
        6, // tmp
        5, // g3sg1
        kNoSequence, // flashbang
        6, // deagle
        6, // sg552
        6, // ak47
        8, // knife
        6, // p90
    };

    InspectAnimation g_InspectAnimation;

    int LookupUnsilencedIdle(int weapon_id)
    {
        switch (weapon_id)
        {
            case WEAPON_USP:
                return USP_UNSIL_IDLE;
            case WEAPON_M4A1:
                return M4A1_UNSIL_IDLE;
        }

        return kNoSequence;
    }

    int LookupDefaultInspect(int weapon_id, int current_sequence)
    {
        if (weapon_id < 0 || weapon_id >= std::ssize(kDefaultInspectSequences))
        {
            return kNoSequence;
        }

        int sequence = kDefaultInspectSequences[weapon_id];
        int unsilenced_idle = LookupUnsilencedIdle(weapon_id);
        if (unsilenced_idle != kNoSequence && current_sequence >= unsilenced_idle && current_sequence != sequence)
        {
            return sequence + 1;
        }

        return sequence;
    }

    std::span<const goldsrc::mstudioseqdesc_t> LoadStudioSequences(goldsrc::model_t& model)
    {
        if (model.type != goldsrc::mod_studio)
        {
            return {};
        }

        const goldsrc::studiohdr_t* header = static_cast<const goldsrc::studiohdr_t*>(IEngineStudio.Mod_Extradata(&model));
        if (!header || header->seqindex < kHeaderSize || header->seqindex > header->length || header->numseq <= 0 ||
            header->numseq > (header->length - header->seqindex) / kSequenceSize)
        {
            return {};
        }

        const uint8_t* data = reinterpret_cast<const uint8_t*>(header) + header->seqindex;
        return {reinterpret_cast<const goldsrc::mstudioseqdesc_t*>(data), static_cast<std::size_t>(header->numseq)};
    }

    std::string_view GetSequenceLabel(const goldsrc::mstudioseqdesc_t& sequence)
    {
        return {std::begin(sequence.label), std::find(std::begin(sequence.label), std::end(sequence.label), '\0')};
    }

    int LookupNamedInspect(std::span<const goldsrc::mstudioseqdesc_t> sequences, bool unsilenced)
    {
        int sequence = kNoSequence;
        for (int i = 0; i < std::ssize(sequences); ++i)
        {
            std::string_view name = GetSequenceLabel(sequences[i]);
            if (nitro_utils::start_with(name, kAnimationPrefix, kIgnoreCase))
            {
                name.remove_prefix(kAnimationPrefix.size());
            }

            if (!nitro_utils::start_with(name, "inspect", kIgnoreCase) && !nitro_utils::start_with(name, "lookat", kIgnoreCase))
            {
                continue;
            }

            bool unsilenced_sequence = nitro_utils::contains(name, "_unsil", kIgnoreCase);
            if (unsilenced_sequence == unsilenced)
            {
                return i;
            }

            if (!unsilenced_sequence && sequence == kNoSequence)
            {
                sequence = i;
            }
        }

        return sequence;
    }

    bool IsIdleSequence(int weapon_id, int sequence)
    {
        if (sequence == 0)
        {
            return true;
        }

        if (sequence >= 0 && sequence == LookupUnsilencedIdle(weapon_id))
        {
            return true;
        }

        switch (weapon_id)
        {
            case WEAPON_ELITE:
                return sequence == ELITE_IDLE_LEFTEMPTY;
            case WEAPON_GLOCK18:
                return sequence == GLOCK18_IDLE2 || sequence == GLOCK18_IDLE3;
        }

        return false;
    }

    void InspectWeapon()
    {
        const goldsrc::cl_entity_t* view_model = gEngfuncs.GetViewModel();
        if (!view_model || !view_model->model)
        {
            return;
        }

        int predicted_weapon_id = g_LastPlayerState.client.m_iId;
        if (predicted_weapon_id < 0 || predicted_weapon_id >= std::ssize(g_LastPlayerState.weapondata))
        {
            return;
        }

        const goldsrc::weapon_data_t& weapon_data = g_LastPlayerState.weapondata[predicted_weapon_id];
        int weapon_id = g_CurrentWeaponId;
        bool has_weapon_state = weapon_data.m_iId == weapon_id && predicted_weapon_id == weapon_id;
        int current_sequence = view_model->curstate.sequence;
        bool default_model = IsDefaultModelPath(view_model->model->name);
        std::span<const goldsrc::mstudioseqdesc_t> sequences = LoadStudioSequences(*view_model->model);

        int unsilenced_idle = LookupUnsilencedIdle(weapon_id);
        bool unsilenced = false;
        if (unsilenced_idle != kNoSequence)
        {
            int silencer_flag = weapon_id == WEAPON_USP ? WPNSTATE_USP_SILENCED : WPNSTATE_M4A1_SILENCED;
            // The server still sends weaponanim when weapon prediction is disabled.
            unsilenced = has_weapon_state ? (weapon_data.m_iWeaponState & silencer_flag) == 0
                                          : g_LastPlayerState.client.weaponanim >= unsilenced_idle;
        }

        int sequence = LookupNamedInspect(sequences, unsilenced);
        if (sequence == kNoSequence && default_model)
        {
            sequence = LookupDefaultInspect(weapon_id, current_sequence);
        }

        if (sequence == kNoSequence || sequence >= std::ssize(sequences))
        {
            if (!default_model)
            {
                gEngfuncs.pfnServerCmd("lookat");
            }

            return;
        }

        bool weapon_busy = has_weapon_state && (weapon_data.m_fInReload || weapon_data.m_fInSpecialReload ||
                                                weapon_data.m_flNextPrimaryAttack > 0.0f || weapon_data.m_flNextSecondaryAttack > 0.0f);
        if (g_iUser1 || weapon_busy)
        {
            return;
        }

        bool grenade = weapon_id == WEAPON_HEGRENADE || weapon_id == WEAPON_FLASHBANG || weapon_id == WEAPON_SMOKEGRENADE;
        bool shield_idle = grenade && current_sequence >= 0 && current_sequence < std::ssize(sequences) &&
                           nitro_utils::equals(GetSequenceLabel(sequences[current_sequence]), "shield_idle", kIgnoreCase);
        bool idle = IsIdleSequence(weapon_id, current_sequence) || shield_idle;
        if ((grenade || !has_weapon_state) && current_sequence != sequence && !idle)
        {
            return;
        }

        if (weapon_id == WEAPON_NONE || weapon_id == WEAPON_C4 || weapon_id == WEAPON_SHIELDGUN ||
            (weapon_id == WEAPON_USP && (current_sequence == USP_ATTACH_SILENCER || current_sequence == USP_DETACH_SILENCER)) ||
            (weapon_id == WEAPON_M4A1 && (current_sequence == M4A1_ATTACH_SILENCER || current_sequence == M4A1_DETACH_SILENCER)))
        {
            return;
        }

        float time = gEngfuncs.GetClientTime();
        bool same_inspect = g_InspectAnimation.model == view_model->model && g_InspectAnimation.weapon_id == weapon_id &&
                            time >= g_InspectAnimation.request_time;
        if (same_inspect && time < std::min(g_InspectAnimation.request_time + 0.5f, g_InspectAnimation.end_time))
        {
            return;
        }

        const goldsrc::mstudioseqdesc_t& animation = sequences[sequence];
        if (animation.numframes <= 0 || animation.fps <= 0.0f || !std::isfinite(animation.fps))
        {
            return;
        }

        float duration = static_cast<float>(animation.numframes) / animation.fps;
        if (!std::isfinite(duration))
        {
            return;
        }

        int idle_sequence = unsilenced && unsilenced_idle < std::ssize(sequences) ? unsilenced_idle : 0;
        if (idle)
        {
            idle_sequence = current_sequence;
        }
        else if (same_inspect && current_sequence == g_InspectAnimation.sequence)
        {
            idle_sequence = g_InspectAnimation.idle_sequence;
        }

        g_InspectAnimation = {
            .model = view_model->model,
            .weapon_id = weapon_id,
            .sequence = sequence,
            .idle_sequence = idle_sequence,
            .request_time = time,
            .end_time = time + duration,
        };
        gEngfuncs.pEventAPI->EV_WeaponAnimation(sequence, view_model->curstate.body);
    }
} // namespace

void InspectThink()
{
    if (!g_InspectAnimation.model)
    {
        return;
    }

    float time = gEngfuncs.GetClientTime();
    goldsrc::cl_entity_t* view_model = gEngfuncs.GetViewModel();
    if (!view_model || view_model->model != g_InspectAnimation.model || g_CurrentWeaponId != g_InspectAnimation.weapon_id || g_iUser1 ||
        time < g_InspectAnimation.request_time)
    {
        g_InspectAnimation = {};
        return;
    }

    int sequence = view_model->curstate.sequence;
    if (time >= g_InspectAnimation.end_time)
    {
        if (sequence == g_InspectAnimation.sequence)
        {
            gEngfuncs.pEventAPI->EV_WeaponAnimation(g_InspectAnimation.idle_sequence, view_model->curstate.body);
        }

        g_InspectAnimation = {};
        return;
    }

    if (sequence == g_InspectAnimation.sequence)
    {
        g_InspectAnimation.anim_time = view_model->curstate.animtime;
        g_InspectAnimation.started = true;
    }
    else if (
        g_InspectAnimation.started &&
        (IsIdleSequence(g_InspectAnimation.weapon_id, sequence) || sequence == g_InspectAnimation.idle_sequence)
    )
    {
        view_model->curstate.sequence = g_InspectAnimation.sequence;
        view_model->curstate.animtime = g_InspectAnimation.anim_time;
    }
    else
    {
        g_InspectAnimation = {};
    }
}

void InspectInit()
{
    gEngfuncs.pfnAddCommand("lookat", InspectWeapon);
}
