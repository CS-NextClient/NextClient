#include "ServerLayer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include <goldsrc/client_api.h>
#include <goldsrc/engine/model.h>
#include <goldsrc/format/sprite_texture_format.h>
#include <tier1/strtools.h>

#include "hud/radar/render/RadarDraw.h"

extern goldsrc::cl_enginefunc_t gEngfuncs;

void ServerLayer::BeginFrame(const radar::control::State& state)
{
    size_t active = state.sprites.size() + (state.cover && !state.cover->asset.empty());

    if (handles_.size() > active)
    {
        std::erase_if(handles_, [&](const auto& entry) {
            return (!state.cover || state.cover->asset != entry.first) &&
                   std::ranges::find(state.sprites, entry.first, &radar::control::Sprite::asset) == state.sprites.end();
        });
    }
}

void ServerLayer::ResetSprites()
{
    handles_.clear();
}

const goldsrc::model_t* ServerLayer::FindOrLoadModel(const std::string& asset)
{
    if (asset.empty())
    {
        return nullptr;
    }

    auto [it, inserted] = handles_.try_emplace(asset, 0);

    if (inserted)
    {
        char path[goldsrc::MAX_MODEL_NAME];
        V_sprintf_safe(path, "sprites/%s.spr", asset.c_str());
        it->second = gEngfuncs.pfnSPR_Load(path);
    }

    return it->second ? gEngfuncs.GetSpritePointer(it->second) : nullptr;
}

namespace
{
    using radar::control::PlayMode;

    const goldsrc::mspriteframe_t* FindGroupFrame(
        const goldsrc::mspritegroup_t& group,
        bool animated,
        double elapsed,
        PlayMode mode,
        bool ended
    )
    {
        if (group.numframes <= 0)
        {
            return nullptr;
        }

        float duration = animated && group.intervals ? group.intervals[group.numframes - 1] : 0.0f;

        if (duration <= 0 || !std::isfinite(duration))
        {
            return group.frames[0];
        }

        if (mode != PlayMode::Loop && elapsed >= duration)
        {
            if (mode == PlayMode::OnceHide)
            {
                return nullptr;
            }

            ended = true;
        }

        double phase = ended ? duration : std::fmod(elapsed, duration);
        int subframe = 0;

        while (subframe + 1 < group.numframes && phase >= group.intervals[subframe])
        {
            ++subframe;
        }

        return group.frames[subframe];
    }

    const goldsrc::mspriteframe_t* FindFrame(
        const goldsrc::model_t* model,
        float time,
        float fps,
        int selected,
        const radar::control::Playback& playback,
        bool& additive
    )
    {
        if (!model || model->type != goldsrc::mod_sprite || !model->cache.data)
        {
            return nullptr;
        }

        const goldsrc::msprite_t* sprite = static_cast<const goldsrc::msprite_t*>(model->cache.data);

        if (sprite->numframes <= 0)
        {
            return nullptr;
        }

        additive = sprite->texFormat == goldsrc::SPR_ADDITIVE;

        double elapsed = std::isfinite(time) ? std::max(0.0, (double)time - playback.start) : 0.0;
        bool single_group = sprite->numframes == 1 && sprite->frames[0].type == goldsrc::SPR_GROUP;
        int frame_index = selected < sprite->numframes ? selected : 0;
        bool ended = false;

        if (fps && !single_group)
        {
            double progress = elapsed * fps;
            ended = playback.mode != PlayMode::Loop && progress >= sprite->numframes;

            if (ended && playback.mode == PlayMode::OnceHide)
            {
                return nullptr;
            }

            frame_index = ended ? sprite->numframes - 1 : (int)std::fmod(progress, sprite->numframes);
        }

        const goldsrc::mspriteframedesc_t& desc = sprite->frames[frame_index];
        const goldsrc::mspriteframe_t* frame = desc.frameptr;

        if (desc.type != goldsrc::SPR_SINGLE && frame)
        {
            // Only a standalone group sets the playback duration from its own intervals.
            const goldsrc::mspritegroup_t* group = reinterpret_cast<const goldsrc::mspritegroup_t*>(frame);
            bool animated = desc.type == goldsrc::SPR_GROUP && fps;
            PlayMode mode = single_group ? playback.mode : PlayMode::Loop;

            frame = FindGroupFrame(*group, animated, elapsed, mode, ended);
        }

        return frame && frame->width > 0 && frame->height > 0 && frame->gl_texturenum > 0 ? frame : nullptr;
    }

    void DrawImage(
        RadarDrawContext& draw,
        const goldsrc::mspriteframe_t& image,
        ncl_math::Vector2 center,
        ncl_math::Vector2 right,
        ncl_math::Vector2 down,
        bool additive
    )
    {
        std::array<ncl_math::Vector2, 4> corners = {
            center - right - down, center + right - down, center + right + down, center - right + down
        };

        draw.DrawSprite(image.gl_texturenum, corners, additive);
    }
} // namespace

void ServerLayer::DrawSprites(const RadarFrame& frame, std::span<const radar::control::Sprite> sprites, bool upper)
{
    if (sprites.empty())
    {
        return;
    }

    frame.draw.BeginPrims();

    for (const radar::control::Sprite& sprite : sprites)
    {
        if (sprite.upper != upper)
        {
            continue;
        }

        bool additive;
        const goldsrc::model_t* model = FindOrLoadModel(sprite.asset);
        const goldsrc::mspriteframe_t* image = FindFrame(model, frame.time, sprite.fps, sprite.frame, sprite.playback, additive);

        if (!image)
        {
            continue;
        }

        ncl_math::Vector2 center = frame.t.WorldToScreen({sprite.position.x, sprite.position.y});
        ncl_math::Vector2 right;
        ncl_math::Vector2 down;

        if (sprite.relative)
        {
            right = {sprite.width * frame.shape.radius, 0};
            down = {0, sprite.height * frame.shape.radius};
        }
        else
        {
            right = frame.t.projection.basis_x * (sprite.width * frame.t.k * 0.5f);
            down = frame.t.projection.basis_y * (-sprite.height * frame.t.k * 0.5f);
        }

        ncl_math::Vector2 forward;

        if (sprite.yaw && ncl_math::TryNormalize(frame.t.MarkerDirection(*sprite.yaw), &forward))
        {
            right = forward.Perp() * right.Length();
            down = forward * -down.Length();
        }

        if (sprite.pin_to_edge)
        {
            frame.draw.ClearPrimClip();

            if (!frame.shape.Contains(center))
            {
                center = frame.shape.Clamp(0, center);
                right = right * sprite.pin_scale;
                down = down * sprite.pin_scale;
            }
        }
        else
        {
            frame.draw.SetPrimClip(frame.shape.center, frame.shape.radius, !frame.shape.round);
        }

        DrawImage(frame.draw, *image, center, right, down, additive);
    }

    frame.draw.EndPrims();
    frame.draw.ClearPrimClip();
}

void ServerLayer::DrawInterference(const RadarFrame& frame, RadarSignalMarker marker)
{
    frame.draw.SetPrimClip(frame.shape.center, frame.shape.radius, !frame.shape.round);
    frame.draw.BeginPrims();
    frame.draw.DrawInterference(frame.shape.center, frame.shape.radius, frame.time, marker);
    frame.draw.EndPrims();
    frame.draw.ClearPrimClip();
}

void ServerLayer::DrawCover(const RadarFrame& frame, const radar::control::Cover& cover)
{
    RadarDrawContext& draw = frame.draw;
    const RadarShape& shape = frame.shape;

    draw.SetPrimClip(shape.center, shape.radius, !shape.round);
    draw.BeginPrims();

    ncl_math::Vector2 half = {shape.radius, shape.radius};
    draw.DrawRect(shape.center - half, shape.center + half, cover.color);

    bool additive;
    const goldsrc::model_t* model = FindOrLoadModel(cover.asset);
    const goldsrc::mspriteframe_t* image = FindFrame(model, frame.time, cover.fps, cover.frame, cover.playback, additive);

    if (image)
    {
        float scale = shape.radius / std::min(image->width, image->height);
        DrawImage(draw, *image, shape.center, {image->width * scale, 0}, {0, image->height * scale}, additive);
    }

    draw.EndPrims();
    draw.ClearPrimClip();
}
