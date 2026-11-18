#pragma once

#include <cstdint>
#include <optional>

#include <goldsrc/client_api.h>
#include <goldsrc/fwd.h>

namespace ammo
{
    struct Snapshot
    {
        int player{};
        int weapon{};
        int primary_type{};
        int secondary_type{};
        int clip{};
        int primary{};
        int secondary{};
        uint32_t large_clips{};
    };

    class State
    {
        Snapshot snapshot_;
        bool player_bound_{};
        bool weapon_bound_{};

    public:
        void Reset();
        bool Receive(const void* data, int size, int local_player);
        void UpdateContext(int player, int weapon, bool observing);
        uint32_t InventoryMask(int player) const;
        const Snapshot* Find(int player, int weapon) const;
        bool has_snapshot() const
        {
            return snapshot_.player != 0;
        }
    };

    struct HudContext
    {
        State* state{};
        int local_player{};
        int player{};
        int weapon{};
        bool observing{};
    };

    template <HudContext (*GetContext)()>
    void HookUserMessage(goldsrc::pfnEngSrc_pfnHookUserMsg_t hook)
    {
        hook("ncl_ammo_v1", [](const char*, int size, void* data) {
            HudContext context = GetContext();
            if (context.state && context.state->Receive(data, size, context.local_player))
            {
                context.state->UpdateContext(context.player, context.weapon, context.observing);
            }
            return 1;
        });
    }

    bool IsHudVisible(int observer_mode, int hide_flags, unsigned weapon_bits, const goldsrc::client_state_t& client);
} // namespace ammo
