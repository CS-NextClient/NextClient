#include "Control.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>

#include <data_types/MessageReader.h>
#include <tier1/strtools.h>

#include "hud/radar/render/RadarPalette.h"

namespace radar::control
{
    namespace
    {
        constexpr int kSnapshot = 1;
        constexpr int kUpdate = 2;
        constexpr int kHeaderSize = 23;
        constexpr int kMaxPayload = 192;
        constexpr int kMaxParts = 1024;
        constexpr double kTimeout = 3.0;
        constexpr int kBombSite = 1;
        constexpr int kPlayerVisibilityFlag = 0x80;

        struct BodyReader : MessageReader
        {
            StringLookupFunc lookup;
        };

        enum class Operation
        {
            SetPolicy = 1,
            SetGoals,
            SetSprite,
            RemoveSprite,
            SetCover,
            Motion,
            PlayerPositions
        };

        int ReadUnsignedWord(MessageReader& in)
        {
            // GoldSrc sign-extends WORD. ncl_radar_v1 uses unsigned fields except for sprite priority.
            int word = in.ReadWord();
            return in.is_overflowed() ? 0 : static_cast<uint16_t>(word);
        }

        bool ReadFlag(MessageReader& in, bool& value)
        {
            int flag = in.ReadByte();
            value = flag == 1;
            return flag == 0 || flag == 1;
        }

        bool ReadPosition(MessageReader& in, ncl_math::Vector3& position)
        {
            position.x = in.ReadFloat();
            position.y = in.ReadFloat();
            position.z = in.ReadFloat();
            return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
        }

        bool ReadSize(MessageReader& in, float& value)
        {
            value = in.ReadFloat();
            return std::isfinite(value) && value > 0;
        }

        bool ReadText(MessageReader& in, std::string& text, int length, int limit)
        {
            if (length < 0 || length > limit || (size_t)length > in.get_remaining_size())
            {
                return false;
            }

            text.resize(length);
            for (char& ch : text)
            {
                ch = (char)in.ReadByte();
            }

            return !text.contains('\0');
        }

        bool ReadAsset(BodyReader& in, std::string& asset)
        {
            int length = in.ReadByte();
            if (length == 255)
            {
                int id = ReadUnsignedWord(in);
                const char* name = id > 0 && in.lookup ? in.lookup((uint16_t)id) : nullptr;
                if (!name || !*name || std::string_view(name).size() > kRadarMaxAssetLength)
                {
                    return false;
                }
                asset = name;
            }
            else if (!ReadText(in, asset, length, kRadarMaxAssetLength))
            {
                return false;
            }

            return asset.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-./") == std::string::npos && !asset.contains("..") &&
                   !asset.contains("//") && !asset.starts_with('/') && !asset.ends_with('/');
        }

        bool ReadColors(MessageReader& in, std::span<std::optional<ncl_math::Color>> colors, int first)
        {
            int count = in.ReadByte();
            if (count < 1 || count > (int)colors.size() - first)
            {
                return false;
            }
            for (int i = 0; i < count; ++i)
            {
                int slot = in.ReadByte();
                if (slot < first || slot >= (int)colors.size() || colors[slot])
                {
                    return false;
                }
                ncl_math::Color& color = colors[slot].emplace();
                color.r = (uint8_t)in.ReadByte();
                color.g = (uint8_t)in.ReadByte();
                color.b = (uint8_t)in.ReadByte();
                color.a = 255;
            }
            return !in.is_overflowed();
        }

        bool ReadPlayerPositions(MessageReader& in, Policy& policy, bool allow_empty)
        {
            int count = in.ReadByte();
            if (count < (allow_empty ? 0 : 1) || count > kRadarMaxPlayers)
            {
                return false;
            }
            policy.player_positions = {};
            for (int i = 0; i < count; ++i)
            {
                int slot = in.ReadByte();
                if (slot < 1 || slot > kRadarMaxPlayers || policy.player_positions[slot] ||
                    !ReadPosition(in, policy.player_positions[slot].emplace()))
                {
                    return false;
                }
            }
            return !in.is_overflowed();
        }

        bool ReadPlayerVisibility(MessageReader& in, Policy& policy)
        {
            int count = in.ReadByte();
            if (count < 1 || count > kRadarMaxPlayers)
            {
                return false;
            }

            for (int i = 0; i < count; ++i)
            {
                int slot = in.ReadByte();
                int flags = in.ReadByte();
                int marker = flags & 3;
                int name = flags >> 2;
                if (slot < 1 || slot > kRadarMaxPlayers || policy.player_visibility[slot].is_set() || flags <= 0 ||
                    marker > (int)Visibility::Show || name > (int)Visibility::Show)
                {
                    return false;
                }

                policy.player_visibility[slot] = {static_cast<Visibility>(marker), static_cast<Visibility>(name)};
            }
            return !in.is_overflowed();
        }

        bool ReadPolicy(MessageReader& in, Policy& policy)
        {
            int header = in.ReadByte();
            int names = header & ~kPlayerVisibilityFlag;
            int flags = in.ReadByte();
            int signal = (flags >> 2) & 3;
            if (names < 0 || names > (int)Visibility::Show || flags < 0 || signal > (int)Signal::Interference || (!signal && (flags & 16)))
            {
                return false;
            }

            policy = {static_cast<Visibility>(names)};
            policy.signal = static_cast<Signal>(signal);
            policy.show_self = (flags & 16) != 0;
            if (((flags & 1) && !ReadSize(in, policy.min_span)) || ((flags & 2) && !ReadSize(in, policy.max_span)) ||
                (policy.max_span && policy.min_span > policy.max_span))
            {
                return false;
            }

            return (!(flags & 32) || ReadColors(in, policy.colors, 1)) && (!(flags & 64) || ReadColors(in, policy.team_colors, 0)) &&
                   (!(flags & 128) || ReadPlayerPositions(in, policy, false)) &&
                   (!(header & kPlayerVisibilityFlag) || ReadPlayerVisibility(in, policy)) && !in.is_overflowed();
        }

        bool ReadGoals(MessageReader& in, State& state, std::set<int>* types)
        {
            int type = ReadUnsignedWord(in);
            bool remote = false;
            if (!ReadFlag(in, remote) || (types && !types->insert(type).second))
            {
                return false;
            }

            if (!remote)
            {
                if (type == kBombSite)
                {
                    state.sites.reset();
                }
                return true;
            }

            std::vector<Site> sites;
            std::set<uint32_t> ids;
            int count = ReadUnsignedWord(in);
            for (int i = 0; i < count; ++i)
            {
                uint32_t id = in.ReadLong();
                Site site;
                if (!id || !ids.insert(id).second || !ReadPosition(in, site.position) ||
                    !ReadText(in, site.label, in.ReadByte(), kRadarMaxSiteLabelBytes) || !Q_UnicodeValidate(site.label.c_str()))
                {
                    return false;
                }

                if (type == kBombSite)
                {
                    sites.push_back(std::move(site));
                }
            }

            if (type == kBombSite)
            {
                state.sites = std::move(sites);
            }
            return !in.is_overflowed();
        }

        bool ReadAnimation(MessageReader& in, bool& round_only, float& fps, int& frame, Playback& playback, Sprite* sprite = nullptr)
        {
            int flags = in.ReadByte();
            round_only = (flags & 1) != 0;
            if ((!sprite && (flags & 56)) || (flags & 6) == 6 || ((flags & 2) && !ReadSize(in, fps)))
            {
                return false;
            }
            if (flags & 4)
            {
                frame = ReadUnsignedWord(in);
            }
            if (sprite)
            {
                sprite->pin_to_edge = (flags & 8) != 0;
                if (flags & 16)
                {
                    sprite->yaw = in.ReadFloat();
                    if (!std::isfinite(*sprite->yaw))
                    {
                        return false;
                    }
                }
                if ((flags & 32) && (!sprite->pin_to_edge || !ReadSize(in, sprite->pin_scale)))
                {
                    return false;
                }
            }
            playback.mode = static_cast<PlayMode>(flags >> 6);
            if (playback.mode != PlayMode::Loop)
            {
                playback.sequence = in.ReadLong();
                if (playback.mode > PlayMode::OnceHide || !fps || !playback.sequence)
                {
                    return false;
                }
            }
            return !in.is_overflowed();
        }

        bool ReadSprite(BodyReader& in, State& state, bool snapshot)
        {
            Sprite sprite;
            sprite.id = in.ReadLong();
            if (!sprite.id || !ReadAsset(in, sprite.asset) || sprite.asset.empty() || !ReadPosition(in, sprite.position) ||
                !ReadFlag(in, sprite.relative) || !ReadSize(in, sprite.width) || !ReadSize(in, sprite.height) ||
                !ReadFlag(in, sprite.upper))
            {
                return false;
            }

            sprite.priority = in.ReadShort();
            if (!ReadAnimation(in, sprite.round_only, sprite.fps, sprite.frame, sprite.playback, &sprite))
            {
                return false;
            }

            auto it = std::ranges::find(state.sprites, sprite.id, &Sprite::id);
            if (it == state.sprites.end())
            {
                if (state.sprites.size() >= kRadarMaxSprites)
                {
                    return false;
                }
                state.sprites.push_back(std::move(sprite));
            }
            else if (!snapshot)
            {
                *it = std::move(sprite);
            }
            else
            {
                return false;
            }
            return true;
        }

        bool ReadCover(BodyReader& in, State& state)
        {
            int enabled = in.ReadByte();
            if (enabled < 0 || enabled > 4)
            {
                return false;
            }

            if (!enabled)
            {
                state.cover.reset();
                return true;
            }

            Cover& cover = state.cover.emplace();
            cover.keep_border = enabled == 2 || enabled == 4;
            cover.color.r = (uint8_t)in.ReadByte();
            cover.color.g = (uint8_t)in.ReadByte();
            cover.color.b = (uint8_t)in.ReadByte();
            cover.color.a = enabled >= 3 ? (uint8_t)in.ReadByte() : 255;
            return ReadAsset(in, cover.asset) && ReadAnimation(in, cover.round_only, cover.fps, cover.frame, cover.playback) &&
                   ((!cover.fps && !cover.frame) || !cover.asset.empty());
        }

        bool ReadSnapshot(BodyReader& in, State& state)
        {
            if (!ReadPolicy(in, state.policy))
            {
                return false;
            }

            std::set<int> types;
            int groups = ReadUnsignedWord(in);
            for (int i = 0; i < groups; ++i)
            {
                if (!ReadGoals(in, state, &types))
                {
                    return false;
                }
            }

            int sprites = ReadUnsignedWord(in);
            for (int i = 0; i < sprites; ++i)
            {
                if (!ReadSprite(in, state, true))
                {
                    return false;
                }
            }

            return ReadCover(in, state);
        }

        bool ReadOperation(BodyReader& in, State& state)
        {
            switch (static_cast<Operation>(in.ReadByte()))
            {
                case Operation::SetPolicy:
                    return ReadPolicy(in, state.policy);
                case Operation::SetGoals:
                    return ReadGoals(in, state, nullptr);
                case Operation::SetSprite:
                    return ReadSprite(in, state, false);
                case Operation::RemoveSprite:
                    {
                        uint32_t id = in.ReadLong();
                        std::erase_if(state.sprites, [id](const Sprite& sprite) { return sprite.id == id; });
                        return id != 0 && !in.is_overflowed();
                    }
                case Operation::PlayerPositions:
                    return ReadPlayerPositions(in, state.policy, true);
                case Operation::Motion:
                    {
                        uint32_t id = in.ReadLong();
                        int fields = in.ReadByte();
                        auto it = std::ranges::find(state.sprites, id, &Sprite::id);
                        if (it == state.sprites.end() || fields < 1 || fields > 3 || ((fields & 1) && !ReadPosition(in, it->position)))
                        {
                            return false;
                        }
                        if (fields & 2)
                        {
                            if (!it->yaw)
                            {
                                return false;
                            }
                            it->yaw = in.ReadFloat();
                            return std::isfinite(*it->yaw);
                        }
                        return true;
                    }
                case Operation::SetCover:
                    return ReadCover(in, state);
            }
            return false;
        }

        // Repeated updates must never grow the state beyond one legal snapshot.
        bool FitsSnapshot(const State& state)
        {
            size_t bytes = 7 + (state.policy.min_span ? 4 : 0) + (state.policy.max_span ? 4 : 0);
            auto table_size = [](const auto& values, size_t entry_size) -> size_t {
                size_t count = std::ranges::count_if(values, [](const auto& value) { return value.has_value(); });
                return count ? 1 + count * entry_size : 0;
            };
            bytes += table_size(state.policy.colors, 4) + table_size(state.policy.team_colors, 4) +
                     table_size(state.policy.player_positions, 13);

            size_t players = std::ranges::count_if(state.policy.player_visibility, &PlayerVisibility::is_set);
            if (players)
            {
                bytes += 1 + 2 * players;
            }

            if (state.sites)
            {
                bytes += 5;
                for (const Site& site : *state.sites)
                {
                    bytes += 17 + site.label.size();
                }
            }

            for (const Sprite& sprite : state.sprites)
            {
                bytes += 30 + sprite.asset.size() + (sprite.fps ? 4 : 0) + (sprite.frame ? 2 : 0) + (sprite.yaw ? 4 : 0) +
                         (sprite.pin_scale != 1.0f ? 4 : 0) + (sprite.playback.sequence ? 4 : 0);
            }

            if (state.cover)
            {
                bytes += 5 + state.cover->asset.size() + (state.cover->color.a == 255 ? 0 : 1) + (state.cover->fps ? 4 : 0) +
                         (state.cover->frame ? 2 : 0) + (state.cover->playback.sequence ? 4 : 0);
            }

            return bytes <= std::numeric_limits<uint16_t>::max();
        }

        bool ReadUpdate(BodyReader& in, State& state, bool new_round)
        {
            if (new_round)
            {
                std::erase_if(state.sprites, [](const Sprite& sprite) { return sprite.round_only; });
                if (state.cover && state.cover->round_only)
                {
                    state.cover.reset();
                }
            }

            int count = ReadUnsignedWord(in);
            for (int i = 0; i < count; ++i)
            {
                if (!ReadOperation(in, state))
                {
                    return false;
                }
            }

            return (count > 0 || new_round) && FitsSnapshot(state);
        }
    } // namespace

    bool PlayerVisibility::is_set() const
    {
        return marker != Visibility::Inherit || name != Visibility::Inherit;
    }

    bool State::OverridesStock() const
    {
        return !is_map_required() || std::ranges::any_of(policy.player_visibility, &PlayerVisibility::is_set);
    }

    bool State::is_map_required() const
    {
        return !cover && policy.signal == Signal::Normal;
    }

    bool State::is_cover_opaque() const
    {
        return cover && cover->color.a == 255;
    }

    bool State::ObscuresMap() const
    {
        return is_cover_opaque() || policy.signal == Signal::Interference;
    }

    ncl_math::Color Policy::MarkerColor(int player, RadarTeam team, bool self) const
    {
        if (player > 0 && player <= kRadarMaxPlayers && colors[player])
        {
            return *colors[player];
        }
        if (self)
        {
            return team_colors[0].value_or(RadarPalette::kHighlight);
        }
        if (team == RadarTeam::Terrorist)
        {
            return team_colors[(int)team].value_or(RadarPalette::kTerrorist);
        }
        return team_colors[(int)RadarTeam::CounterTerrorist].value_or(RadarPalette::kCounterTerrorist);
    }

    bool Policy::is_player_hidden(int player, int self) const
    {
        return player != self && player_visibility[player].marker == Visibility::Hide;
    }

    bool Policy::ShouldShowName(int player, bool local) const
    {
        const PlayerVisibility& rule = player_visibility[player];
        if (rule.marker == Visibility::Hide)
        {
            return false;
        }

        Visibility mode = rule.name == Visibility::Inherit ? names : rule.name;
        return mode == Visibility::Inherit ? local : mode == Visibility::Show;
    }

    const State& Control::get_state() const
    {
        return state_;
    }

    uint32_t Control::get_context() const
    {
        return context_;
    }

    uint32_t Control::get_revision() const
    {
        return revision_;
    }

    uint32_t Control::get_round() const
    {
        return round_;
    }

    bool Control::is_recovering() const
    {
        return recovering_;
    }

    void Control::ResetMap()
    {
        uint32_t retired = std::max({retired_context_, context_, pending_.context});
        *this = {};
        retired_context_ = retired;
    }

    void Control::Invalidate(Recipient recipient)
    {
        ResetMap();
        recipient_ = recipient;
        Recover();
    }

    void Control::ObserveRecipient(Recipient recipient)
    {
        if (recipient_ && *recipient_ != recipient)
        {
            Invalidate(recipient);
            return;
        }
        recipient_ = recipient;
    }

    std::string Control::Poll(Recipient recipient, double now, bool renderer_available)
    {
        if (!recipient_)
        {
            return {};
        }

        if (!renderer_available)
        {
            if (context_ || next_part_)
            {
                Invalidate(recipient);
            }
            return {};
        }

        ObserveRecipient(recipient);
        if (next_part_ && now >= deadline_)
        {
            Recover();
        }

        if (!next_part_ && recovering_ && now >= retry_at_)
        {
            retry_at_ = now + kTimeout;
            return "radar_req resync " + std::to_string(context_) + " " + std::to_string(revision_);
        }
        return {};
    }

    void Control::DiscardTransfer()
    {
        pending_ = {};
        next_part_ = 0;
        body_.clear();
    }

    void Control::Recover()
    {
        DiscardTransfer();
        if (!recovering_)
        {
            recovering_ = true;
            retry_at_ = 0;
        }
    }

    void Control::Receive(Recipient recipient, const void* data, int size, double now, StringLookupFunc lookup, float game_time)
    {
        ObserveRecipient(recipient);

        if (!data || size <= kHeaderSize || size > kMaxPayload)
        {
            Recover();
            return;
        }

        MessageReader in(data, size);
        Header header;
        header.type = in.ReadByte();
        header.context = in.ReadLong();
        header.round = in.ReadLong();
        header.base = in.ReadLong();
        header.revision = in.ReadLong();
        int index = ReadUnsignedWord(in);
        header.parts = ReadUnsignedWord(in);
        header.size = ReadUnsignedWord(in);

        if (next_part_ && now >= deadline_)
        {
            Recover();
        }

        if (header.context && (header.context <= retired_context_ || header.context < context_))
        {
            return;
        }

        bool update = header.type == kUpdate;
        if (header.context == context_ && header.revision &&
            (header.revision < revision_ || (update && header.revision == revision_) || (header.round && header.round < round_)))
        {
            return;
        }

        if (update && recovering_)
        {
            return;
        }

        bool valid = header.type == kSnapshot && header.base == 0;
        if (update)
        {
            valid = context_ && header.context == context_ && header.base == revision_ && header.revision == header.base + 1 &&
                    header.round - round_ <= 1;
        }

        const uint8_t* bytes = static_cast<const uint8_t*>(data) + kHeaderSize;
        if (!valid || !header.context || !header.round || !header.revision ||
            !AcceptPart(header, index, bytes, size - kHeaderSize, now, lookup, game_time))
        {
            Recover();
        }
    }

    bool Control::AcceptPart(
        const Header& header,
        int index,
        const uint8_t* bytes,
        int length,
        double now,
        StringLookupFunc lookup,
        float game_time
    )
    {
        if (index == 0 && next_part_ && header.type == kSnapshot &&
            (recovering_ || header.context > pending_.context ||
             (header.context == pending_.context && header.revision > pending_.revision)))
        {
            Recover();
        }

        if (index != next_part_ || index >= header.parts || header.parts > kMaxParts || header.parts > header.size ||
            (index && header != pending_))
        {
            return false;
        }

        int remaining = header.size - (int)body_.size() - length;
        int parts_left = header.parts - index - 1;
        if (remaining < parts_left || remaining > parts_left * (kMaxPayload - kHeaderSize))
        {
            return false;
        }

        pending_ = header;
        ++next_part_;
        deadline_ = now + kTimeout;
        body_.insert(body_.end(), bytes, bytes + length);
        if (parts_left)
        {
            return true;
        }

        bool accepted = Publish(lookup, game_time);
        DiscardTransfer();
        return accepted;
    }

    bool Control::Publish(StringLookupFunc lookup, float game_time)
    {
        bool update = pending_.type == kUpdate;
        State candidate = update ? state_ : State{};
        BodyReader in = {{body_.data(), body_.size()}, lookup};
        bool valid = update ? ReadUpdate(in, candidate, pending_.round != round_) : ReadSnapshot(in, candidate);
        if (!valid || in.is_overflowed() || in.get_remaining_size())
        {
            return false;
        }

        // A full snapshot can repeat an active animation after an unrelated edit or resync.
        for (Sprite& sprite : candidate.sprites)
        {
            if (sprite.playback.sequence)
            {
                auto old = std::ranges::find(state_.sprites, sprite.id, &Sprite::id);
                sprite.playback.start =
                    old != state_.sprites.end() && old->playback.sequence == sprite.playback.sequence ? old->playback.start : game_time;
            }
        }
        if (candidate.cover && candidate.cover->playback.sequence)
        {
            Playback& playback = candidate.cover->playback;
            playback.start =
                state_.cover && state_.cover->playback.sequence == playback.sequence ? state_.cover->playback.start : game_time;
        }

        std::ranges::sort(candidate.sprites, {}, [](const Sprite& sprite) { return std::tuple{sprite.upper, sprite.priority, sprite.id}; });
        state_ = std::move(candidate);
        context_ = pending_.context;
        round_ = pending_.round;
        revision_ = pending_.revision;
        recovering_ = false;
        return true;
    }
} // namespace radar::control
