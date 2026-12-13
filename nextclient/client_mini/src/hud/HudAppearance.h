#pragma once

#include <optional>
#include <vector>

#include <goldsrc/client_api.h>
#include <ncl_math/color.h>
#include <hud/hud_color.h>
#include <nitroapi/NitroApiHelper.h>

#include "hud/HudSpriteBlend.h"

class HudAppearance : public nitroapi::NitroApiHelper
{
    struct StockCallbacks
    {
        goldsrc::pfnEngSrc_pfnSPR_Set_t set_sprite;
        goldsrc::pfnEngSrc_pfnSPR_DrawAdditive_t draw_sprite;
        goldsrc::pfnEngSrc_pfnFillRGBA_t fill;
        goldsrc::pfnEngSrc_pfnDrawString_t draw_string;
    };

    enum class StockDraw
    {
        Native,
        Custom,
        StatusIcons,
    };

    class StockDrawScope;

    goldsrc::cvar_t* color_cvar_{};
    goldsrc::cvar_t* blend_mode_cvar_{};
    std::optional<ncl_math::Color> color_;
    hud::BlendMode blend_mode_{};
    std::optional<StockCallbacks> stock_callbacks_;
    std::vector<HudSpriteRegion> status_icons_;
    StockDraw stock_draw_{};
    goldsrc::HSPRITE_t stock_sprite_{};
    ncl_math::Color stock_sprite_color_{};
    HudSpriteBlend sprites_;
    nitroapi::SDL2Data* sdl_with_current_window_{};

    static HudAppearance* active_stock_draw_;

public:
    explicit HudAppearance(nitroapi::NitroApiInterface* api);
    ~HudAppearance() override;

    HudAppearance(const HudAppearance&) = delete;
    HudAppearance& operator=(const HudAppearance&) = delete;
    HudAppearance(HudAppearance&&) = delete;
    HudAppearance& operator=(HudAppearance&&) = delete;

    void Init();
    void VidInit();
    void BeginFrame();
    void ResetGraphics();
    void DrawSprite(goldsrc::HSPRITE_t sprite, int x, int y, const goldsrc::wrect_t& rect, ncl_math::Color stock_color);
    void Fill(int x, int y, int width, int height, ncl_math::Color stock_color);

private:
    void PatchStockCallbacks();
    void RestoreStockCallbacks();
    bool IsStockStatusIcon(goldsrc::HSPRITE_t sprite, const goldsrc::wrect_t& rect) const;
    int DrawTimerText(int x, int y, const char* text, int r, int g, int b);

    static void SetStockSprite(goldsrc::HSPRITE_t sprite, int r, int g, int b);
    static void DrawStockSprite(int frame, int x, int y, const goldsrc::wrect_t* rect);
    static void FillStock(int x, int y, int width, int height, int r, int g, int b, int a);
    static int DrawStockString(int x, int y, const char* text, int r, int g, int b);
};
