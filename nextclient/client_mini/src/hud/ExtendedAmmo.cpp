#include "ExtendedAmmo.h"

#include <data_types/MessageReader.h>
#include <goldsrc/cstrike/game.h>
#include <goldsrc/cstrike/weapons.h>
#include <goldsrc/engine/client_state.h>
#include <goldsrc/limits.h>
#include <goldsrc/pmove.h>

namespace
{
    constexpr int kMaxCount = 999999;
    constexpr int kAmmoSlots = 32;
    constexpr int kMessageSize = 20;
    constexpr uint32_t kWeaponMask = 0x7ffffffeu;

    bool IsValidReserve(int type, int count)
    {
        return type < kAmmoSlots && count >= 0 && count <= kMaxCount && (type != 0 || count == 0);
    }
} // namespace

namespace ammo
{
    uint32_t State::InventoryMask(int player) const
    {
        return snapshot_.player == player ? snapshot_.large_clips : 0;
    }

    void State::Reset()
    {
        snapshot_ = {};
        player_bound_ = false;
        weapon_bound_ = false;
    }

    bool IsHudVisible(int observer_mode, int hide_flags, unsigned weapon_bits, const goldsrc::client_state_t& client)
    {
        if (client.intermission || (hide_flags & goldsrc::cstrike::HIDEHUD_ALL))
        {
            return false;
        }

        // GameDLL hides the dead observer's own weapons while sending the in-eye target's CurWeapon.
        if (observer_mode == goldsrc::OBS_IN_EYE)
        {
            return true;
        }
        return observer_mode == goldsrc::OBS_NONE && !(hide_flags & goldsrc::cstrike::HIDEHUD_WEAPONS) &&
               (weapon_bits & (1u << goldsrc::cstrike::WEAPON_SUIT));
    }

    bool State::Receive(const void* data, int size, int local_player)
    {
        if (!data || size != kMessageSize)
        {
            return false;
        }

        MessageReader reader(data, size);
        Snapshot next{
            reader.ReadByte(),
            reader.ReadByte(),
            reader.ReadByte(),
            reader.ReadByte(),
            reader.ReadLong(),
            reader.ReadLong(),
            reader.ReadLong(),
            static_cast<uint32_t>(reader.ReadLong())
        };
        bool empty_weapon =
            next.primary_type == 0 && next.secondary_type == 0 && next.clip == 0 && next.primary == 0 && next.secondary == 0;
        if (next.player == 0 && next.weapon == 0 && empty_weapon && next.large_clips == 0)
        {
            Reset();
            return true;
        }
        if (next.player < 1 || next.player > goldsrc::MAX_CLIENTS || next.weapon > goldsrc::cstrike::WEAPON_P90 ||
            (next.weapon == 0 && (!empty_weapon || next.player != local_player)) || (next.large_clips & ~kWeaponMask) ||
            (next.large_clips != 0 && next.player != local_player) || next.clip < -1 || next.clip > kMaxCount ||
            !IsValidReserve(next.primary_type, next.primary) || !IsValidReserve(next.secondary_type, next.secondary))
        {
            return false;
        }

        snapshot_ = next;
        player_bound_ = false;
        weapon_bound_ = false;
        return true;
    }

    void State::UpdateContext(int player, int weapon, bool observing)
    {
        if (!has_snapshot())
        {
            return;
        }
        if (snapshot_.player != player)
        {
            if (player_bound_)
            {
                Reset();
            }
            return;
        }

        player_bound_ = true;
        if (observing)
        {
            snapshot_.large_clips = 0;
        }
        if (snapshot_.weapon == weapon)
        {
            weapon_bound_ = true;
        }
        else if (weapon_bound_)
        {
            snapshot_.weapon = 0;
            weapon_bound_ = false;
        }
    }

    const Snapshot* State::Find(int player, int weapon) const
    {
        if (!has_snapshot() || weapon <= 0 || snapshot_.player != player || snapshot_.weapon != weapon)
        {
            return nullptr;
        }
        return &snapshot_;
    }
} // namespace ammo
