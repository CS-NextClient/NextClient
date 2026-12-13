#pragma once

#include <goldsrc/client_api.h>
#include <ncl_math/color.h>

struct HudSpriteRegion
{
    goldsrc::HSPRITE_t sprite;
    goldsrc::wrect_t rect;

    bool Matches(goldsrc::HSPRITE_t handle, const goldsrc::wrect_t& bounds) const;
};

class HudSpriteBlend
{
    void* context_{};
    void* window_{};
    unsigned int program_{};
    int coverage_from_rgb_{};

public:
    HudSpriteBlend() = default;
    ~HudSpriteBlend();

    HudSpriteBlend(const HudSpriteBlend&) = delete;
    HudSpriteBlend& operator=(const HudSpriteBlend&) = delete;
    HudSpriteBlend(HudSpriteBlend&&) = delete;
    HudSpriteBlend& operator=(HudSpriteBlend&&) = delete;

    bool owns_context(void* context) const
    {
        return context_ && context_ == context;
    }

    bool owns_window(void* window) const
    {
        return window_ && window_ == window;
    }

    bool EnsureProgram(void* window = nullptr);
    void Reset();
    void Draw(
        const goldsrc::cl_enginefunc_t& engine,
        goldsrc::HSPRITE_t sprite,
        int frame,
        int x,
        int y,
        const goldsrc::wrect_t* rect,
        ncl_math::Color color
    );
};
