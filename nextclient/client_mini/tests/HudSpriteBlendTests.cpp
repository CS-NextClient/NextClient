#include <array>
#include <type_traits>

#include <glad/glad.h>
#include <gtest/gtest.h>

#include <goldsrc/engine/model.h>
#include <goldsrc/format/sprite.h>
#include <goldsrc/format/sprite_texture_format.h>
#include <ncl_gl/context.h>

#include "RadarGlContext.h"
#include "hud/HudAppearance.h"
#include "hud/HudSpriteBlend.h"

namespace
{
    static_assert(!std::is_copy_constructible_v<HudAppearance> && !std::is_copy_assignable_v<HudAppearance>);
    static_assert(!std::is_copy_constructible_v<HudSpriteBlend> && !std::is_copy_assignable_v<HudSpriteBlend>);

    goldsrc::model_t g_Model;

    const goldsrc::model_t* GetSprite(goldsrc::HSPRITE_t)
    {
        return &g_Model;
    }

    int GetSpriteSize(goldsrc::HSPRITE_t, int)
    {
        return 2;
    }

    void DrawSprite(int frame, int x, int y, const goldsrc::wrect_t*, int src, int dst, int width, int height)
    {
        EXPECT_EQ(frame, 0);
        EXPECT_EQ(x, 0);
        EXPECT_EQ(y, 0);
        EXPECT_EQ(width, 2);
        EXPECT_EQ(height, 2);

        glEnable(GL_BLEND);
        glBlendFunc(src, dst);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 0);
        glVertex2f(-1, -1);
        glTexCoord2f(1, 0);
        glVertex2f(1, -1);
        glTexCoord2f(1, 1);
        glVertex2f(1, 1);
        glTexCoord2f(0, 1);
        glVertex2f(-1, 1);
        glEnd();
        glDisable(GL_BLEND);
    }

    int ReadRed(int x)
    {
        std::array<unsigned char, 4> pixel{};
        glReadPixels(x, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel[0];
    }
} // namespace

TEST(HudSpriteRegion, MatchesTheAtlasAndTheExactIconBounds)
{
    HudSpriteRegion stock_icon{1, {0, 32, 148, 180}};

    EXPECT_TRUE(stock_icon.Matches(1, {0, 32, 148, 180}));
    EXPECT_FALSE(stock_icon.Matches(1, {32, 64, 148, 180}));
    EXPECT_FALSE(stock_icon.Matches(2, {0, 32, 148, 180}));
}

TEST(HudSpriteBlend, BlackUsesSpriteCoverageAndConfiguredOpacity)
{
    RadarGlContext context;
    std::string error;
    ASSERT_TRUE(context.Initialize(error, false, 0, 2, 1)) << error;

    HudSpriteBlend blend;
    ASSERT_TRUE(blend.EnsureProgram());

    goldsrc::msprite_t sprite{};
    g_Model.cache.data = &sprite;
    goldsrc::cl_enginefunc_t engine{};
    engine.GetSpritePointer = GetSprite;
    engine.pfnSPR_Width = GetSpriteSize;
    engine.pfnSPR_Height = GetSpriteSize;
    engine.pfnSPR_DrawGeneric = DrawSprite;

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glViewport(0, 0, 2, 1);
    glDisable(GL_DITHER);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.75f);
    glClearColor(200.0f / 255.0f, 0, 0, 1);

    std::array<unsigned char, 8> rgb_mask{0, 0, 0, 255, 255, 255, 255, 255};
    sprite.texFormat = goldsrc::SPR_ADDITIVE;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgb_mask.data());

    for (int opacity : {0, 128, 255})
    {
        glClear(GL_COLOR_BUFFER_BIT);
        blend.Draw(engine, 1, 0, 0, 0, nullptr, ncl_math::Color{0, 0, 0, opacity});
        EXPECT_EQ(ReadRed(0), 200);
        EXPECT_NEAR(ReadRed(1), 200 * (255 - opacity) / 255.0, 1);
    }

    std::array<unsigned char, 8> alpha_mask{255, 255, 255, 0, 255, 255, 255, 255};
    sprite.texFormat = goldsrc::SPR_INDEXALPHA;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, alpha_mask.data());
    glClear(GL_COLOR_BUFFER_BIT);
    blend.Draw(engine, 1, 0, 0, 0, nullptr, ncl_math::Color{0, 0, 0, 255});
    EXPECT_EQ(ReadRed(0), 200);
    EXPECT_EQ(ReadRed(1), 0);

    EXPECT_TRUE(glIsEnabled(GL_ALPHA_TEST));
    EXPECT_FALSE(glIsEnabled(GL_BLEND));
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
    glDeleteTextures(1, &texture);
}

TEST(HudSpriteBlend, ReleasesAndRecreatesTheProgramInTheSameContext)
{
    RadarGlContext context;
    std::string error;
    ASSERT_TRUE(context.Initialize(error, false, 0, 2, 1)) << error;

    HudSpriteBlend blend;
    int window_token = 0;
    ASSERT_TRUE(blend.EnsureProgram(&window_token));
    EXPECT_TRUE(blend.owns_context(ncl_gl::CurrentContext()));
    EXPECT_TRUE(blend.owns_window(&window_token));

    blend.Reset();
    EXPECT_FALSE(blend.owns_context(ncl_gl::CurrentContext()));
    EXPECT_FALSE(blend.owns_window(&window_token));

    EXPECT_TRUE(blend.EnsureProgram(&window_token));
    EXPECT_TRUE(blend.owns_context(ncl_gl::CurrentContext()));
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}
