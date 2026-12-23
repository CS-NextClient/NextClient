#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <ncl_math/color.h>
#include <ncl_math/vec3.h>

#include "hud/radar/RadarLimits.h"
#include "hud/radar/RadarTeam.h"

namespace radar::control
{
    using StringLookupFunc = const char* (*)(uint16_t);

    enum class Visibility
    {
        Inherit,
        Hide,
        Show
    };

    enum class Signal
    {
        Normal,
        HidePlayers,
        Interference
    };

    struct PlayerVisibility
    {
        Visibility marker{};
        Visibility name{};

        bool is_set() const;
    };

    struct Policy
    {
        Visibility names{};
        float min_span{};
        float max_span{};
        Signal signal{};
        bool show_self{};
        std::array<std::optional<ncl_math::Color>, kRadarMaxPlayers + 1> colors{};
        std::array<std::optional<ncl_math::Color>, 3> team_colors{};
        std::array<std::optional<ncl_math::Vector3>, kRadarMaxPlayers + 1> player_positions{};
        std::array<PlayerVisibility, kRadarMaxPlayers + 1> player_visibility{};

        ncl_math::Color MarkerColor(int player, RadarTeam team, bool self) const;
        bool is_player_hidden(int player, int self) const;
        bool ShouldShowName(int player, bool local) const;
    };

    struct Site
    {
        ncl_math::Vector3 position{};
        std::string label;
    };

    enum class PlayMode
    {
        Loop,
        Once,
        OnceHide
    };

    struct Playback
    {
        PlayMode mode{};
        uint32_t sequence{};
        float start{};
    };

    struct Sprite
    {
        uint32_t id{};
        std::string asset;
        ncl_math::Vector3 position{};
        bool relative{};
        float width{};
        float height{};
        bool upper{};
        int priority{};
        bool round_only{};
        float fps{};
        int frame{};
        bool pin_to_edge{};
        float pin_scale = 1.0f;
        std::optional<float> yaw;
        Playback playback;
    };

    struct Cover
    {
        ncl_math::Color color{};
        std::string asset;
        bool round_only{};
        bool keep_border{};
        float fps{};
        int frame{};
        Playback playback;
    };

    struct State
    {
        Policy policy;
        std::optional<std::vector<Site>> sites;
        std::vector<Sprite> sprites;
        std::optional<Cover> cover;

        bool OverridesStock() const;
        bool is_map_required() const;
        bool is_cover_opaque() const;
        bool ObscuresMap() const;
    };

    struct Recipient
    {
        int team{};
        int observer_mode{};
        bool spectator_only{};

        bool operator==(const Recipient&) const = default;
    };

    class Control
    {
    private:
        struct Header
        {
            int type{};
            uint32_t context{};
            uint32_t round{};
            uint32_t base{};
            uint32_t revision{};
            int parts{};
            int size{};

            bool operator==(const Header&) const = default;
        };

        State state_;
        std::optional<Recipient> recipient_;
        uint32_t retired_context_{};
        uint32_t context_{};
        uint32_t round_{};
        uint32_t revision_{};
        Header pending_;
        int next_part_{};
        std::vector<uint8_t> body_;
        double deadline_{};
        double retry_at_{};
        bool recovering_{};

    public:
        const State& get_state() const;
        uint32_t get_context() const;
        uint32_t get_revision() const;
        uint32_t get_round() const;
        bool is_recovering() const;

        void ResetMap();
        void Invalidate(Recipient recipient);
        std::string Poll(Recipient recipient, double now, bool renderer_available = true);
        void Receive(Recipient recipient, const void* data, int size, double now, StringLookupFunc lookup = nullptr, float game_time = 0);

    private:
        void ObserveRecipient(Recipient recipient);
        void DiscardTransfer();
        void Recover();
        bool AcceptPart(
            const Header& header,
            int index,
            const uint8_t* bytes,
            int length,
            double now,
            StringLookupFunc lookup,
            float game_time
        );
        bool Publish(StringLookupFunc lookup, float game_time);
    };
} // namespace radar::control
