#include "hud/HudAppearance.h"

#include <algorithm>
#include <cstring>

#include <vgui/IScheme.h>
#include <vgui/ISurface.h>

#include <cvars/cvar_defaults.h>
#include <goldsrc/cvar.h>

#include "hud/graphics_retirement_hooks.h"
#include "hud/vgui_surface.h"

namespace
{
    constexpr const char* kStockStatusIcons[] = {"buyzone", "c4", "defuser", "escape", "rescue", "vipsafety"};
}

class HudAppearance::StockDrawScope
{
    HudAppearance& hud_;
    StockDraw previous_;

public:
    StockDrawScope(HudAppearance& hud, StockDraw style) :
        hud_(hud),
        previous_(hud.stock_draw_)
    {
        SetStyle(style);
    }

    ~StockDrawScope()
    {
        SetStyle(previous_);
    }

private:
    void SetStyle(StockDraw style)
    {
        if (style != StockDraw::Native && !hud_.stock_callbacks_)
        {
            hud_.PatchStockCallbacks();
        }
        else if (style == StockDraw::Native && hud_.stock_callbacks_)
        {
            hud_.RestoreStockCallbacks();
        }
        hud_.stock_draw_ = style;
    }
};

HudAppearance* HudAppearance::active_stock_draw_{};

HudAppearance::HudAppearance(nitroapi::NitroApiInterface* api) :
    NitroApiHelper(api)
{
    auto draw = [this](auto* element, float time, const auto& next) {
        StockDrawScope scope(*this, color_ ? StockDraw::Custom : StockDraw::Native);
        return next->Invoke(element, time);
    };

    DeferUnsub(cl()->CHudAmmo__Draw |= draw);
    DeferUnsub(cl()->CHudBattery__Draw |= draw);
    DeferUnsub(cl()->CHudAccountBalance__Draw |= draw);
    DeferUnsub(cl()->CHudAmmoSecondary__Draw |= draw);
    DeferUnsub(cl()->CHudRoundTimer__Draw |= draw);
    DeferUnsub(cl()->CHudProgressBar__Draw |= draw);
    DeferUnsub(cl()->CHudFlashlight__Draw |= draw);
    DeferUnsub(cl()->CHudTrain__Draw |= draw);
    DeferUnsub(cl()->CHudAmmo__DrawWList |= [this](goldsrc::cstrike::CHudAmmo* element, float time, const auto& next) {
        StockDrawScope scope(*this, StockDraw::Native);
        return next->Invoke(element, time);
    });
    DeferUnsub(cl()->CHudStatusIcons__Draw |= [this](goldsrc::cstrike::CHudStatusIcons* element, float time, const auto& next) {
        StockDrawScope scope(*this, color_ ? StockDraw::StatusIcons : StockDraw::Native);
        return next->Invoke(element, time);
    });

    nitroapi::SDL2Data* sdl = api->GetSDL2Data();
    if (sdl && hud::HasNativeFunction(sdl->SDL_GL_GetCurrentWindow))
    {
        sdl_with_current_window_ = sdl;
    }

    std::vector<std::shared_ptr<nitroapi::Unsubscriber>> graphics_subscriptions;
    hud::SubscribeGraphicsRetirement(*this, sprites_, *eng(), sdl, graphics_subscriptions);
    for (auto& subscription : graphics_subscriptions)
    {
        DeferUnsub(std::move(subscription));
    }
}

HudAppearance::~HudAppearance()
{
    RestoreStockCallbacks();
    UnsubscribeAll();
}

void HudAppearance::Init()
{
    color_cvar_ = cl_enginefunc()->pfnRegisterVariable(cvars::kHudColor.name, cvars::kHudColor.value, goldsrc::FCVAR_ARCHIVE);
    blend_mode_cvar_ =
        cl_enginefunc()->pfnRegisterVariable(cvars::kHudColorBlend.name, cvars::kHudColorBlend.value, goldsrc::FCVAR_ARCHIVE);
}

void HudAppearance::VidInit()
{
    ResetGraphics();
    status_icons_.clear();
    for (const char* name : kStockStatusIcons)
    {
        int index = gHUD()->GetSpriteIndex(name);
        if (index >= 0)
        {
            status_icons_.push_back({gHUD()->GetSprite(index), gHUD()->GetSpriteRect(index)});
        }
    }
}

void HudAppearance::BeginFrame()
{
    blend_mode_ = hud::BlendModeFromValue(blend_mode_cvar_->value);
    ncl_math::Color color = hud::ColorFromValue(color_cvar_->string);
    if (blend_mode_ == hud::BlendMode::Additive && color == hud::DefaultColor())
    {
        color_.reset();
        return;
    }
    if (blend_mode_ == hud::BlendMode::Alpha && color.a != 0)
    {
        void* window = sdl_with_current_window_ ? sdl_with_current_window_->SDL_GL_GetCurrentWindow() : nullptr;
        if (!sprites_.EnsureProgram(window))
        {
            color_.reset();
            return;
        }
    }
    color_ = color;
}

void HudAppearance::ResetGraphics()
{
    sprites_.Reset();
}

void HudAppearance::DrawSprite(goldsrc::HSPRITE_t sprite, int x, int y, const goldsrc::wrect_t& rect, ncl_math::Color stock_color)
{
    ncl_math::Color tint = color_ && blend_mode_ == hud::BlendMode::Additive ? hud::TintAdditiveSprite(*color_, stock_color) : stock_color;
    cl_enginefunc()->pfnSPR_Set(sprite, tint.r, tint.g, tint.b);
    if (color_ && blend_mode_ == hud::BlendMode::Alpha)
    {
        sprites_.Draw(*cl_enginefunc(), sprite, 0, x, y, &rect, *color_);
    }
    else
    {
        cl_enginefunc()->pfnSPR_DrawAdditive(0, x, y, &rect);
    }
}

void HudAppearance::Fill(int x, int y, int width, int height, ncl_math::Color stock_color)
{
    if (color_ && blend_mode_ == hud::BlendMode::Alpha)
    {
        cl_enginefunc()->pfnFillRGBABlend(x, y, width, height, color_->r, color_->g, color_->b, color_->a);
    }
    else
    {
        ncl_math::Color tint = color_ ? color_->WithAlpha(hud::ScaleIntensity(color_->a, stock_color.a)) : stock_color;
        cl_enginefunc()->pfnFillRGBA(x, y, width, height, tint.r, tint.g, tint.b, tint.a);
    }
}

void HudAppearance::PatchStockCallbacks()
{
    goldsrc::cl_enginefunc_t& table = *cl()->gEngfuncs;
    stock_callbacks_ = StockCallbacks{table.pfnSPR_Set, table.pfnSPR_DrawAdditive, table.pfnFillRGBA, table.pfnDrawString};
    stock_sprite_ = 0;
    active_stock_draw_ = this;
    table.pfnSPR_Set = SetStockSprite;
    table.pfnSPR_DrawAdditive = DrawStockSprite;
    table.pfnFillRGBA = FillStock;
    table.pfnDrawString = DrawStockString;
}

void HudAppearance::RestoreStockCallbacks()
{
    if (!stock_callbacks_)
    {
        return;
    }

    goldsrc::cl_enginefunc_t& table = *cl()->gEngfuncs;
    table.pfnSPR_Set = stock_callbacks_->set_sprite;
    table.pfnSPR_DrawAdditive = stock_callbacks_->draw_sprite;
    table.pfnFillRGBA = stock_callbacks_->fill;
    table.pfnDrawString = stock_callbacks_->draw_string;
    active_stock_draw_ = nullptr;
    stock_callbacks_.reset();
}

bool HudAppearance::IsStockStatusIcon(goldsrc::HSPRITE_t sprite, const goldsrc::wrect_t& rect) const
{
    return std::ranges::any_of(status_icons_, [&](const HudSpriteRegion& icon) { return icon.Matches(sprite, rect); });
}

void HudAppearance::SetStockSprite(goldsrc::HSPRITE_t sprite, int r, int g, int b)
{
    HudAppearance& hud = *active_stock_draw_;
    hud.stock_sprite_ = sprite;
    hud.stock_sprite_color_ = {r, g, b};
    hud.stock_callbacks_->set_sprite(sprite, r, g, b);
}

void HudAppearance::DrawStockSprite(int frame, int x, int y, const goldsrc::wrect_t* rect)
{
    HudAppearance& hud = *active_stock_draw_;
    if (hud.stock_draw_ == StockDraw::StatusIcons && (!rect || !hud.IsStockStatusIcon(hud.stock_sprite_, *rect)))
    {
        hud.stock_callbacks_->draw_sprite(frame, x, y, rect);
        return;
    }
    if (hud.blend_mode_ == hud::BlendMode::Alpha)
    {
        hud.sprites_.Draw(*hud.cl_enginefunc(), hud.stock_sprite_, frame, x, y, rect, *hud.color_);
    }
    else
    {
        ncl_math::Color stock = hud.stock_sprite_color_;
        ncl_math::Color tint = hud::TintAdditiveSprite(*hud.color_, stock);
        hud.stock_callbacks_->set_sprite(hud.stock_sprite_, tint.r, tint.g, tint.b);
        hud.stock_callbacks_->draw_sprite(frame, x, y, rect);
        hud.stock_callbacks_->set_sprite(hud.stock_sprite_, stock.r, stock.g, stock.b);
    }
}

void HudAppearance::FillStock(int x, int y, int width, int height, int r, int g, int b, int a)
{
    active_stock_draw_->Fill(x, y, width, height, ncl_math::Color{r, g, b, a});
}

int HudAppearance::DrawStockString(int x, int y, const char* text, int r, int g, int b)
{
    return active_stock_draw_->DrawTimerText(x, y, text, r, g, b);
}

int HudAppearance::DrawTimerText(int x, int y, const char* text, int r, int g, int b)
{
    if (std::strcmp(text, ":") != 0)
    {
        return stock_callbacks_->draw_string(x, y, text, r, g, b);
    }

    if (blend_mode_ == hud::BlendMode::Additive)
    {
        ncl_math::Color tint = hud::TintAdditiveSprite(*color_, {r, g, b});
        int advance = stock_callbacks_->draw_string(x, y, text, tint.r, tint.g, tint.b);
        eng()->VGUI2_Draw_SetTextColor(r, g, b);
        return advance;
    }

    hud::VguiSurface vgui = hud::FindVguiSurface(*eng());
    vgui2::ISurface* surface = vgui.surface;
    if (!vgui.factory || !surface)
    {
        return stock_callbacks_->draw_string(x, y, text, r, g, b);
    }

    vgui2::ISchemeManager* schemes = static_cast<vgui2::ISchemeManager*>(vgui.factory(VGUI_SCHEME_INTERFACE_VERSION_GS, nullptr));
    vgui2::IScheme* scheme = schemes ? schemes->GetIScheme(schemes->GetDefaultScheme()) : nullptr;
    vgui2::HFont font = scheme ? scheme->GetFont("Legacy_CreditsFont", true) : 0;
    if (!font)
    {
        return stock_callbacks_->draw_string(x, y, text, r, g, b);
    }

    // The timer uses the returned glyph advance to place the seconds immediately after the colon.
    int before, width, after;
    surface->GetCharABCwide(font, L':', before, width, after);
    int advance = before + width + after;
    surface->DrawSetTextFont(font);
    if (color_->a != 0)
    {
        surface->DrawSetTextPos(x, y);
        surface->DrawSetTextColor(color_->r, color_->g, color_->b, color_->a);
        surface->DrawUnicodeChar(L':');
        surface->DrawFlushText();
    }
    surface->DrawSetTextPos(x + advance, y);
    surface->DrawSetTextColor(r, g, b, 255);
    eng()->VGUI2_Draw_SetTextColor(r, g, b);
    return advance;
}
