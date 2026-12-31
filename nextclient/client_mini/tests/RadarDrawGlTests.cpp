#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

#include <glad/glad.h>
#include <goldsrc/client_api.h>
#include <goldsrc/engine/model.h>
#include <goldsrc/format/sprite_texture_format.h>
#include <gtest/gtest.h>
#include <ncl_gl/loader.h>

#include "RadarGlContext.h"
#include "RadarGlAllocations.h"
#include "RadarRecordingMonitor.h"
#include "hud/radar/integration/Performance.h"
#include "hud/radar/layers/ServerLayer.h"
#include "hud/radar/map/MapRender.h"
#include "hud/radar/markers/RadarLayerMarker.h"
#include "hud/radar/render/RadarDraw.h"
#include "hud/radar/render/RadarPalette.h"
#include "hud/radar/render/RadarView.h"

goldsrc::cl_enginefunc_t gEngfuncs{};

// RadarGlContext already resolves the entry points for its native or EGL context.
bool ncl_gl::EnsureLoaded()
{
    return GLAD_GL_VERSION_2_0 != 0;
}

bool ncl_gl::IsLoaded()
{
    return GLAD_GL_VERSION_2_0 != 0;
}

namespace
{
    constexpr int kImageSize = 128;

    goldsrc::model_t g_TestModel;

    int g_SpriteLoads{};

    int LoadTestSprite(const char* path)
    {
        ++g_SpriteLoads;
        return std::string_view(path) == "sprites/dot.spr" ? 1 : 0;
    }

    const goldsrc::model_t* GetTestSprite(int handle)
    {
        return handle == 1 ? &g_TestModel : nullptr;
    }

    ncl_math::Color ReadPixel(int x, int y)
    {
        ncl_math::Color color;
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &color);
        return color;
    }

    void ShaderFailure(const char* format, ...)
    {
        ADD_FAILURE() << format;
    }

    class RadarDrawGlTest : public testing::Test
    {
    protected:
        RadarGlContext context_;
        bool context_ready_{};
        GLuint texture_{};
        GLuint framebuffer_{};

    protected:
        RadarRecordingMonitor monitor;
        radar::integration::Performance performance_{&monitor};
        RadarDrawContext draw_{performance_};

        void SetUp() override
        {
            std::string error;
            ASSERT_TRUE(context_.Initialize(error)) << error;
            context_ready_ = true;
            RecordProperty("renderer", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
            gEngfuncs.Con_DPrintf = ShaderFailure;
            draw_.ResetGl(true);
            draw_.Prepare(RadarGlContext::Current(), nullptr);
            ASSERT_TRUE(draw_.CheckPrimsAvailable());
            draw_.ClearFade();
            draw_.ClearPrimClip();

            glGenTextures(1, &texture_);
            glBindTexture(GL_TEXTURE_2D, texture_);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kImageSize, kImageSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glGenFramebuffers(1, &framebuffer_);
            glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_, 0);
            ASSERT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE);
            glViewport(0, 0, kImageSize, kImageSize);
            glMatrixMode(GL_PROJECTION);
            glLoadIdentity();
            glOrtho(0, kImageSize, 0, kImageSize, -1, 1);
            glMatrixMode(GL_MODELVIEW);
            glLoadIdentity();
            for (GLenum capability : {GL_ALPHA_TEST, GL_DEPTH_TEST, GL_CULL_FACE, GL_SCISSOR_TEST, GL_LIGHTING, GL_FOG, GL_DITHER})
            {
                glDisable(capability);
            }
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            EXPECT_EQ(glGetError(), GL_NO_ERROR);
        }

        void TearDown() override
        {
            if (!context_ready_)
            {
                return;
            }
            draw_.ResetGl(true);
            glDeleteTextures(1, &texture_);
            glDeleteFramebuffers(1, &framebuffer_);
        }

        std::vector<unsigned char> RenderMarkers(bool bomb)
        {
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            draw_.BeginPrims();
            if (bomb)
            {
                draw_.DrawBomb({64, 64}, 8, {255, 215, 95, 102});
            }
            else
            {
                draw_.DrawDisc({44, 64}, 5, {255, 0, 0, 128});
                draw_.DrawDisc({84, 64}, 5, {255, 0, 0, 128});
            }
            draw_.EndPrims();
            std::vector<unsigned char> pixels(kImageSize * kImageSize * 4);
            glReadPixels(0, 0, kImageSize, kImageSize, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            EXPECT_EQ(glGetError(), GL_NO_ERROR);
            return pixels;
        }

        std::vector<unsigned char> RenderFullPlayerSet(bool batched, int alpha)
        {
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            draw_.BeginPrims();
            for (int player = 0; player < 32; player++)
            {
                ncl_math::Vector2 center{8.0f + (player % 8) * 16.0f, 16.0f + (player / 8) * 28.0f};
                ncl_math::Color color{player % 2 ? 255 : 80, 160, 220, alpha};
                ncl_math::Vector2 trail[128];
                uint8_t trail_alpha[128];
                for (int point = 0; point < 128; point++)
                {
                    trail[point] = {center.x + point * 0.025f, center.y - 6.0f};
                    trail_alpha[point] = (uint8_t)point;
                }
                draw_.DrawPolyline(trail, trail_alpha, color, 1.5f);
                if (!batched)
                {
                    draw_.FlushPrims();
                }
            }
            for (int player = 0; player < 32; player++)
            {
                ncl_math::Vector2 center{8.0f + (player % 8) * 16.0f, 16.0f + (player / 8) * 28.0f};
                ncl_math::Color color{player % 2 ? 255 : 80, 160, 220, alpha};
                for (int copy = 0; copy < 2; copy++)
                {
                    ncl_math::Vector2 pos = center + ncl_math::Vector2{(float)copy * 3.0f, 0.0f};
                    draw_.DrawDisc(pos, 3, color);
                    draw_.DrawTriangle(pos + ncl_math::Vector2{0, 6}, pos + ncl_math::Vector2{-2, 2}, pos + ncl_math::Vector2{2, 2}, color);
                    draw_.DrawRing(pos, 3, 2, color);
                    draw_.DrawRect(pos + ncl_math::Vector2{-3, -9}, pos + ncl_math::Vector2{3, -8}, color);
                    if (!batched)
                    {
                        draw_.FlushPrims();
                    }
                }
            }
            draw_.EndPrims();
            std::vector<unsigned char> pixels(kImageSize * kImageSize * 4);
            glReadPixels(0, 0, kImageSize, kImageSize, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            EXPECT_EQ(glGetError(), GL_NO_ERROR);
            return pixels;
        }

        std::vector<unsigned char> RenderPlayerMarker(
            const RadarDrawPlayerMarker& current,
            const RadarDrawPlayerMarker& previous,
            bool pair
        )
        {
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            draw_.BeginPrims();
            const ncl_math::Color color{80, 160, 220};
            const float radius = 5.0f;
            if (pair)
            {
                draw_.DrawPlayerMarkerFade(current, previous, radius, color);
            }
            else
            {
                ncl_math::Color single = color.WithAlpha((int)(255 * current.opacity));
                ncl_math::Vector2 direction{};
                bool directed = ncl_math::TryNormalize(current.direction, &direction);
                if (current.offscreen && directed)
                {
                    ncl_math::Vector2 base = current.pos - direction * (radius * 0.8f);
                    ncl_math::Vector2 width = direction.Perp() * (radius * 1.2f);
                    draw_.DrawTriangle(current.pos + direction * (radius * 1.7f), base + width, base - width, single);
                }
                else
                {
                    if (directed)
                    {
                        draw_.DrawTriangle(
                            current.pos + direction * (radius * 2.0f),
                            current.pos + direction.Rotated(0.62f) * radius,
                            current.pos + direction.Rotated(-0.62f) * radius,
                            {240, 240, 240, single.a}
                        );
                    }
                    draw_.DrawDisc(current.pos, radius, single);
                }
            }
            draw_.EndPrims();
            std::vector<unsigned char> pixels(kImageSize * kImageSize * 4);
            glReadPixels(0, 0, kImageSize, kImageSize, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            EXPECT_EQ(glGetError(), GL_NO_ERROR);
            return pixels;
        }

        int VisiblePixels(const std::vector<unsigned char>& pixels)
        {
            int count = 0;
            for (size_t index = 3; index < pixels.size(); index += 4)
            {
                count += pixels[index] > 10;
            }
            return count;
        }
    };

    RuntimeMap CreateLayerMap(const std::array<unsigned char, 2>& mask)
    {
        RuntimeMap map;
        glActiveTexture(GL_TEXTURE0);
        glGenTextures(1, &map.texture);
        glBindTexture(GL_TEXTURE_2D, map.texture);
        std::array<unsigned char, 4> color{96, 48, 32, 255};
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, color.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);

        glGenTextures(1, &map.layer_mask);
        glBindTexture(GL_TEXTURE_2D, map.layer_mask);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 2, 1, 0, GL_RED, GL_UNSIGNED_BYTE, mask.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        return map;
    }
} // namespace

TEST_F(RadarDrawGlTest, LayerMaskRotatesWithMapAndRestoresTextureUnits)
{
    RuntimeMap map = CreateLayerMap({0, 255});
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, map.texture);

    for (float scale : {1.0f, 2.0f})
    {
        ncl_math::Vector2 half_width{96 * scale, 0};
        ncl_math::Vector2 half_height{0, 64 * scale};

        ncl_math::Vector2 inside_offset{20.5f, -8.5f};
        ncl_math::Vector2 mirror_offset{20.5f, 8.5f};

        for (int turn = 0; turn < 4; ++turn)
        {
            SCOPED_TRACE(testing::Message() << "scale=" << scale << " quarter_turns=" << turn);
            ncl_math::Vector2 center{68, 61};
            ncl_math::Vector2 corners[] = {
                center - half_width - half_height,
                center + half_width - half_height,
                center + half_width + half_height,
                center - half_width + half_height,
            };

            ncl_math::Vector2 inside_point = center + inside_offset;
            ncl_math::Vector2 mirror_point = center + mirror_offset;
            ncl_math::Vector2 outside_point = center - inside_offset;
            draw_.DrawMapTexture(map, corners, {1, 1, 1, 1}, center, 60, false, false);
            ncl_math::Color inside = ReadPixel((int)inside_point.x, (int)inside_point.y);
            ncl_math::Color mirror = ReadPixel((int)mirror_point.x, (int)mirror_point.y);
            ncl_math::Color outside = ReadPixel((int)outside_point.x, (int)outside_point.y);

            EXPECT_EQ(inside, mirror);
            EXPECT_NEAR(inside.r, 128, 1);
            EXPECT_NEAR(inside.b, 41, 1);
            EXPECT_GT(inside.r, outside.r);
            EXPECT_GT(inside.g, outside.g);
            EXPECT_EQ(inside.a, outside.a);

            half_width = half_width.Perp();
            half_height = half_height.Perp();
            inside_offset = inside_offset.Perp();
            mirror_offset = mirror_offset.Perp();
        }
    }

    GLint unit = 0;
    GLint texture = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    EXPECT_EQ(unit, GL_TEXTURE1);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    EXPECT_EQ((GLuint)texture, map.texture);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    EXPECT_EQ((GLuint)texture, map.layer_mask);
    MapRender_Free(map);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(RadarDrawGlTest, OutlinesAllOuterEdgesOfAFloorThatFillsTheMap)
{
    RuntimeMap map = CreateLayerMap({255, 255});
    ncl_math::Vector2 corners[] = {{16, 16}, {112, 16}, {112, 112}, {16, 112}};
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    draw_.DrawMapTexture(map, corners, {1, 1, 1, 1}, {64, 64}, 60, false, true);

    ncl_math::Color center = ReadPixel(64, 64);
    for (ncl_math::Color edge : {ReadPixel(16, 64), ReadPixel(111, 64), ReadPixel(64, 16), ReadPixel(64, 111)})
    {
        EXPECT_GT(edge.b, center.b);
        EXPECT_EQ(edge.a, center.a);
    }
    EXPECT_EQ(ReadPixel(17, 64), center);
    EXPECT_EQ(ReadPixel(15, 64).a, 0);

    MapRender_Free(map);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(RadarDrawGlTest, LayerOutlineStaysInsideTheActiveFloorAndPreservesOpacity)
{
    RuntimeMap map = CreateLayerMap({255, 0});
    map.textured = true;
    ncl_math::Vector2 corners[] = {{0, 0}, {128, 0}, {128, 128}, {0, 128}};
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    draw_.DrawMapTexture(map, corners, {1, 1, 1, 0.5f}, {64, 64}, 60, false, true);

    ncl_math::Color inside = ReadPixel(62, 63);
    ncl_math::Color edge = ReadPixel(63, 63);
    ncl_math::Color adjacent = ReadPixel(64, 63);
    EXPECT_NEAR(inside.r, 65, 1);
    EXPECT_NEAR(inside.g, 33, 1);
    EXPECT_NEAR(inside.b, 22, 1);
    EXPECT_NEAR(edge.b, 61, 1);

    // The adjacent floor is dimmed after desaturation, before the shared opacity.
    EXPECT_NEAR(adjacent.r, 26, 1);
    EXPECT_NEAR(adjacent.g, 17, 1);
    EXPECT_NEAR(adjacent.b, 15, 1);
    EXPECT_NEAR(adjacent.r, ReadPixel(65, 63).r, 1);
    EXPECT_NEAR(edge.a, 128, 1);
    EXPECT_EQ(edge.a, inside.a);
    EXPECT_EQ(inside.a, adjacent.a);
    EXPECT_EQ(ReadPixel(0, 0).a, 0);

    RuntimeMap overview = map;
    overview.layer_mask = 0;
    glClear(GL_COLOR_BUFFER_BIT);
    draw_.DrawMapTexture(overview, corners, {1, 1, 1, 0.5f}, {64, 64}, 60, false, true);
    EXPECT_EQ(ReadPixel(63, 63).r, ReadPixel(64, 63).r);
    EXPECT_NEAR(ReadPixel(62, 63).r, 48, 1);
    MapRender_Free(map);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(RadarDrawGlTest, ServerCoverFillsOnlyRadarEvenWhenResourceIsMissing)
{
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    g_SpriteLoads = 0;
    gEngfuncs.pfnSPR_Load = LoadTestSprite;
    gEngfuncs.GetSpritePointer = GetTestSprite;
    ServerLayer layer;
    RadarFrame frame = {draw_, {}, {}, 0, 0, {}, 0, {{64, 64}, 40, true}};
    layer.DrawCover(frame, {{13, 30, 75}, "missing"});
    EXPECT_EQ(ReadPixel(64, 64), ncl_math::Color(13, 30, 75));
    EXPECT_EQ(ReadPixel(30, 30).a, 0);
    frame.shape.round = false;
    layer.DrawCover(frame, {{100, 0, 0}});
    EXPECT_EQ(ReadPixel(30, 30), ncl_math::Color(100, 0, 0));
    EXPECT_EQ(ReadPixel(21, 64).a, 0);

    radar::control::State state;
    state.cover.emplace().asset = "missing";
    layer.BeginFrame(state);
    layer.DrawCover(frame, *state.cover);
    EXPECT_EQ(g_SpriteLoads, 1);

    state.cover.reset();
    layer.BeginFrame(state);
    state.cover.emplace().asset = "missing";
    layer.BeginFrame(state);
    layer.DrawCover(frame, *state.cover);
    EXPECT_EQ(g_SpriteLoads, 2);
    gEngfuncs.pfnSPR_Load = nullptr;
    gEngfuncs.GetSpritePointer = nullptr;
}

TEST_F(RadarDrawGlTest, TranslucentCoverTintsTheRadarAndLeavesTransparentPixelsAlone)
{
    glClearColor(0, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    ServerLayer layer;
    RadarFrame frame = {draw_, {}, {}, 0, 0, {}, 0, {{64, 64}, 40, true}};
    layer.DrawCover(frame, {{255, 0, 0, 128}});
    ncl_math::Color mixed = ReadPixel(64, 64);
    EXPECT_NEAR(mixed.r, 128, 1);
    EXPECT_NEAR(mixed.b, 127, 1);
    EXPECT_EQ(ReadPixel(30, 30), ncl_math::Color(0, 0, 255));
    layer.DrawCover(frame, {{0, 255, 0, 0}});
    EXPECT_EQ(ReadPixel(64, 64), mixed);
}

TEST_F(RadarDrawGlTest, InterferenceShowsOnlyTheRequestedCenterMarker)
{
    ServerLayer layer;
    RadarFrame frame = {draw_, {}, {}, 1, 0, {}, 0, {{64, 64}, 52, true}};
    layer.DrawInterference(frame);
    ncl_math::Color outside = ReadPixel(43, 62);
    layer.DrawInterference(frame, {7, {255, 0, 80}});
    ncl_math::Color center = ReadPixel(64, 64);
    EXPECT_GT(center.r, center.g + 100);
    EXPECT_GT(center.g, 0);
    EXPECT_EQ(ReadPixel(43, 62), outside);
    frame.time += 0.3f;
    layer.DrawInterference(frame, {7, {255, 0, 80}});
    EXPECT_NE(ReadPixel(64, 64), center);
}

TEST_F(RadarDrawGlTest, InterferenceHasDarkScanlinesAndBrightBursts)
{
    ServerLayer layer;
    RadarFrame frame = {draw_, {}, {}, 1, 0, {}, 0, {{64, 64}, 64, false}};
    std::vector<ncl_math::Color> pixels(kImageSize * kImageSize);
    int darkest_row = 255;
    int brightest_row = 0;
    int split_pixels = 0;
    for (float time : {0.25f, 0.5f, 0.75f, 1.0f})
    {
        frame.time = time;
        layer.DrawInterference(frame);
        glReadPixels(0, 0, kImageSize, kImageSize, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        for (int y = 1; y < kImageSize - 1; ++y)
        {
            int sum = 0;
            for (int x = 1; x < kImageSize - 1; ++x)
            {
                const ncl_math::Color& pixel = pixels[y * kImageSize + x];
                sum += pixel.g;
                split_pixels += pixel.r > pixel.b + 24;
            }
            int mean = sum / (kImageSize - 2);
            darkest_row = std::min(darkest_row, mean);
            brightest_row = std::max(brightest_row, mean);
        }
    }
    EXPECT_LT(darkest_row, 30);
    EXPECT_GT(brightest_row, 115);
    EXPECT_GT(split_pixels, 20);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(RadarDrawGlTest, InterferenceAnimatesInsideTheRadarAndMasksEveryMarker)
{
    ServerLayer layer;
    RadarFrame frame = {draw_, {}, {}, 1, 0, {}, 0, {{64, 64}, 40, true}};
    auto render = [&](float time, bool round, float red) {
        frame.time = time;
        frame.shape.round = round;
        glClearColor(red, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        layer.DrawInterference(frame);
        std::vector<unsigned char> pixels(kImageSize * kImageSize * 4);
        glReadPixels(0, 0, kImageSize, kImageSize, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        return pixels;
    };

    std::vector<unsigned char> first = render(1, true, 0);
    EXPECT_EQ(ReadPixel(30, 30).a, 0);
    EXPECT_EQ(ReadPixel(64, 64).a, 255);
    std::vector<unsigned char> next = render(1.25f, true, 0);
    std::vector<unsigned char> over_red = render(1.25f, true, 1);
    int changed = 0;
    for (int y = 44; y < 84; ++y)
    {
        for (int x = 44; x < 84; ++x)
        {
            int offset = (y * kImageSize + x) * 4;
            EXPECT_EQ(next[offset], over_red[offset]);
            changed += first[offset] != next[offset];
        }
    }
    EXPECT_GT(changed, 1400);
    render(2, false, 0);
    EXPECT_EQ(ReadPixel(30, 30).a, 255);
    EXPECT_EQ(ReadPixel(21, 64).a, 0);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(RadarDrawGlTest, ServerLayersClipPartialSpritesAndPreserveAlphaAndTextureBinding)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    uint8_t pixels[] = {200, 30, 40, 255, 0, 0, 255, 0};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, texture_);
    goldsrc::mspriteframe_t image = {2, 1};
    image.gl_texturenum = (int)texture;
    goldsrc::msprite_t resource = {};
    resource.numframes = 1;
    resource.frames[0].frameptr = &image;
    g_TestModel.type = goldsrc::mod_sprite;
    g_TestModel.cache.data = &resource;
    g_SpriteLoads = 0;
    gEngfuncs.pfnSPR_Load = LoadTestSprite;
    gEngfuncs.GetSpritePointer = GetTestSprite;

    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    ServerLayer layer;
    RadarShape shape = {{64, 64}, 40, true};
    RadarFrame frame = {draw_, {}, {}, 0, 0, {}, 0, shape};
    frame.t.k = 1;
    frame.t.projection.origin = shape.center;
    frame.t.projection.basis_x = {0, 1};
    frame.t.projection.basis_y = {1, 0};
    std::array<radar::control::Sprite, 2> sprites = {};
    sprites[0] = {1, "dot", {}, false, 40, 12};
    sprites[1] = {2, "dot", {0, 44, 0}, true, 0.4f, 0.2f, true};

    layer.DrawSprites(frame, sprites, false);
    EXPECT_EQ(ReadPixel(64, 52), ncl_math::Color(200, 30, 40));
    EXPECT_EQ(ReadPixel(64, 76).a, 0);
    EXPECT_EQ(ReadPixel(54, 64).a, 0);
    draw_.DrawRect({90, 60}, {102, 69}, {0, 220, 0});
    layer.DrawSprites(frame, sprites, true);
    EXPECT_EQ(ReadPixel(96, 64), ncl_math::Color(200, 30, 40));
    EXPECT_EQ(ReadPixel(90, 64), ncl_math::Color(0, 220, 0));
    EXPECT_EQ(ReadPixel(105, 64).a, 0);

    layer.DrawCover(frame, {{4, 8, 12}, "dot"});
    EXPECT_EQ(ReadPixel(38, 64), ncl_math::Color(200, 30, 40));
    EXPECT_EQ(ReadPixel(89, 64), ncl_math::Color(4, 8, 12));
    resource.texFormat = goldsrc::SPR_ADDITIVE;
    glDisable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
    layer.DrawCover(frame, {{4, 8, 12}, "dot"});
    draw_.EndFrame();
    EXPECT_FALSE(glIsEnabled(GL_BLEND));
    GLint dst_rgb = 0;
    GLint dst_alpha = 0;
    glGetIntegerv(GL_BLEND_DST_RGB, &dst_rgb);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &dst_alpha);
    EXPECT_EQ(dst_rgb, GL_ONE_MINUS_SRC_ALPHA);
    EXPECT_EQ(dst_alpha, GL_ZERO);
    EXPECT_EQ(ReadPixel(38, 64), ncl_math::Color(204, 38, 52));
    EXPECT_EQ(ReadPixel(89, 64), ncl_math::Color(4, 8, 12));
    layer.DrawCover(frame, {{8, 16, 24}});
    EXPECT_EQ(ReadPixel(38, 64), ncl_math::Color(8, 16, 24));
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    EXPECT_EQ(bound, (int)texture_);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
    glDeleteTextures(1, &texture);
    g_TestModel.cache.data = nullptr;
    gEngfuncs.pfnSPR_Load = nullptr;
    gEngfuncs.GetSpritePointer = nullptr;
}

TEST_F(RadarDrawGlTest, SpriteClockSelectsAndLoopsFramesOnBothLayers)
{
    GLuint textures[2] = {};
    glGenTextures(2, textures);
    goldsrc::mspriteframe_t images[2] = {{1, 1}, {1, 1}};
    struct
    {
        goldsrc::msprite_t sprite;
        goldsrc::mspriteframedesc_t second;
    } resource = {};
    resource.sprite.numframes = 2;
    resource.sprite.frames[0].frameptr = &images[0];
    resource.second.frameptr = &images[1];
    g_TestModel.type = goldsrc::mod_sprite;
    g_TestModel.cache.data = &resource.sprite;
    g_SpriteLoads = 0;
    gEngfuncs.pfnSPR_Load = LoadTestSprite;
    gEngfuncs.GetSpritePointer = GetTestSprite;
    ncl_math::Color colors[] = {{200, 30, 40}, {0, 210, 170}};
    for (int i = 0; i < 2; ++i)
    {
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &colors[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        images[i].gl_texturenum = (int)textures[i];
    }
    glBindTexture(GL_TEXTURE_2D, texture_);
    RadarFrame frame = {draw_, {}, {}, 0, 0, {}, 0, {{64, 64}, 40, true}};
    frame.t.projection.origin = frame.shape.center;
    radar::control::Sprite sprite = {1, "dot", {}, true, 0.5f, 0.5f, false, 0, false, 2.0f};
    radar::control::Cover cover = {{0, 0, 0, 0}, "dot", false, false, 2.0f};
    ServerLayer layer;
    for (int i = 0; i < 3; ++i)
    {
        frame.time = i * 0.5f;
        layer.DrawSprites(frame, {&sprite, 1}, false);
        EXPECT_EQ(ReadPixel(64, 64), colors[i % 2]);
        glClear(GL_COLOR_BUFFER_BIT);
        layer.DrawCover(frame, cover);
        EXPECT_EQ(ReadPixel(64, 64), colors[i % 2]);
    }
    using radar::control::PlayMode;
    for (PlayMode mode : {PlayMode::Once, PlayMode::OnceHide})
    {
        sprite.playback = cover.playback = {mode, 1, 20.0f};
        for (int step = 0; step < 4; ++step)
        {
            frame.time = 20.0f + step * 0.5f;
            ncl_math::Color expected = step >= 2 && mode == PlayMode::OnceHide ? ncl_math::Color(0, 0, 0, 0) : colors[std::min(step, 1)];
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            layer.DrawSprites(frame, {&sprite, 1}, false);
            EXPECT_EQ(ReadPixel(64, 64), expected);
            glClear(GL_COLOR_BUFFER_BIT);
            layer.DrawCover(frame, cover);
            EXPECT_EQ(ReadPixel(64, 64), expected);
        }
    }
    sprite.playback = cover.playback = {};
    sprite.fps = cover.fps = 0;
    sprite.frame = cover.frame = 1;
    EXPECT_EQ(g_SpriteLoads, 1);
    layer.ResetSprites();
    glClear(GL_COLOR_BUFFER_BIT);
    layer.DrawSprites(frame, {&sprite, 1}, false);
    EXPECT_EQ(ReadPixel(64, 64), colors[1]);
    glClear(GL_COLOR_BUFFER_BIT);
    frame.time = 9;
    layer.DrawCover(frame, cover);
    EXPECT_EQ(ReadPixel(64, 64), colors[1]);
    sprite.frame = 32768;
    cover.frame = 65535;
    glClear(GL_COLOR_BUFFER_BIT);
    layer.DrawSprites(frame, {&sprite, 1}, false);
    EXPECT_EQ(ReadPixel(64, 64), colors[0]);
    int first_texture = images[0].gl_texturenum;
    images[0].gl_texturenum = -1;
    glClear(GL_COLOR_BUFFER_BIT);
    layer.DrawSprites(frame, {&sprite, 1}, false);
    EXPECT_EQ(ReadPixel(64, 64).a, 0);
    images[0].gl_texturenum = first_texture;
    frame.time = 9;
    layer.DrawCover(frame, cover);
    EXPECT_EQ(ReadPixel(64, 64), colors[0]);
    sprite.frame = 1;
    cover.frame = 0;
    cover.fps = 2;
    frame.t.k = 1;
    frame.t.projection.basis_x = {1, 0};
    frame.t.projection.basis_y = {0, -1};
    sprite.width = 0.1f;
    sprite.height = 0.3f;
    sprite.position.x = 200;
    sprite.yaw = 0.0f;
    glClearColor(0, 0, 0, 0);
    for (bool round : {false, true})
    {
        frame.shape.round = round;
        glClear(GL_COLOR_BUFFER_BIT);
        sprite.pin_scale = 1.0f;
        sprite.pin_to_edge = false;
        layer.DrawSprites(frame, {&sprite, 1}, false);
        EXPECT_EQ(ReadPixel(96, 64).a, 0);
        sprite.pin_to_edge = true;
        layer.DrawSprites(frame, {&sprite, 1}, false);
        EXPECT_EQ(ReadPixel(92, 64), colors[1]);
        EXPECT_EQ(ReadPixel(115, 64), colors[1]);
        EXPECT_EQ(ReadPixel(91, 64).a, 0);
        EXPECT_EQ(ReadPixel(116, 64).a, 0);

        glClear(GL_COLOR_BUFFER_BIT);
        sprite.pin_scale = 0.5f;
        layer.DrawSprites(frame, {&sprite, 1}, false);
        EXPECT_EQ(ReadPixel(97, 64).a, 0);
        EXPECT_EQ(ReadPixel(98, 64), colors[1]);
        EXPECT_EQ(ReadPixel(109, 64), colors[1]);
        EXPECT_EQ(ReadPixel(110, 64).a, 0);
        EXPECT_EQ(ReadPixel(100, 67).a, 0);

        glClear(GL_COLOR_BUFFER_BIT);
        sprite.pin_scale = 1.5f;
        layer.DrawSprites(frame, {&sprite, 1}, false);
        EXPECT_EQ(ReadPixel(86, 64), colors[1]);
        EXPECT_EQ(ReadPixel(121, 69), colors[1]);
        EXPECT_EQ(ReadPixel(122, 64).a, 0);

        glClear(GL_COLOR_BUFFER_BIT);
        sprite.pin_scale = 1.0f;
        sprite.position.y = -200;
        layer.DrawSprites(frame, {&sprite, 1}, false);
        int corner = round ? 92 : 104;
        EXPECT_EQ(ReadPixel(corner + 9, corner), colors[1]);
        EXPECT_EQ(ReadPixel(corner - 9, corner), colors[1]);
        sprite.position.y = 0;
    }
    sprite.position.x = 0;
    sprite.pin_scale = 0.5f;
    sprite.yaw = 90.0f;
    glClear(GL_COLOR_BUFFER_BIT);
    layer.DrawSprites(frame, {&sprite, 1}, false);
    EXPECT_EQ(ReadPixel(64, 73), colors[1]);
    EXPECT_EQ(ReadPixel(73, 64).a, 0);
    EXPECT_EQ(g_SpriteLoads, 2);
    struct
    {
        goldsrc::mspritegroup_t group;
        goldsrc::mspriteframe_t* second;
    } sequence = {};
    float intervals[] = {0.25f, 1.0f};
    sequence.group.intervals = intervals;
    sequence.group.numframes = 2;
    sequence.group.frames[0] = &images[0];
    sequence.second = &images[1];
    resource.sprite.numframes = 1;
    resource.sprite.frames[0].type = goldsrc::SPR_GROUP;
    resource.sprite.frames[0].frameptr = reinterpret_cast<goldsrc::mspriteframe_t*>(&sequence.group);
    frame.time = 1.25f;
    layer.DrawCover(frame, cover);
    EXPECT_EQ(ReadPixel(64, 64), colors[1]);
    cover.playback = {PlayMode::Once, 2, 1.0f};
    frame.time = 2.0f;
    layer.DrawCover(frame, cover);
    EXPECT_EQ(ReadPixel(64, 64), colors[1]);
    cover.playback.mode = PlayMode::OnceHide;
    cover.color = {10, 20, 30, 255};
    frame.time = 2.0f;
    layer.DrawCover(frame, cover);
    EXPECT_EQ(ReadPixel(64, 64), cover.color);
    cover.playback = {};
    cover.fps = 0;
    frame.time = 1.25f;
    layer.DrawCover(frame, cover);
    EXPECT_EQ(ReadPixel(64, 64), colors[0]);
    glDeleteTextures(2, textures);
    g_TestModel.cache.data = nullptr;
    gEngfuncs.pfnSPR_Load = nullptr;
    gEngfuncs.GetSpritePointer = nullptr;
}

TEST_F(RadarDrawGlTest, QueuedMarkersStartGpuOnlyAtActualFlush)
{
    monitor.gpu_begins.clear();
    monitor.gpu_ends = 0;
    monitor.counters.fill(0);
    draw_.ResetStats();
    draw_.BeginPrims();
    draw_.DrawRect({2, 2}, {8, 8}, {255, 255, 255, 255});
    draw_.DrawRect({12, 12}, {18, 18}, {255, 255, 255, 255});
    EXPECT_TRUE(monitor.gpu_begins.empty());
    draw_.FlushPrims();
    EXPECT_EQ(monitor.gpu_begins, (std::vector<ncl_perf::PerfScopeId_t>{performance::PerfStage::RadarBatch}));
    EXPECT_EQ(monitor.gpu_ends, 1u);
    EXPECT_EQ(monitor.counters[uint32_t(performance::PerfCounterId::RadarBatches)], 1u);
    EXPECT_EQ(monitor.counters[uint32_t(performance::PerfCounterId::RadarQuads)], 2u);
    draw_.EndPrims();
    EXPECT_EQ(monitor.gpu_begins.size(), 1u);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(RadarDrawGlTest, TranslucentBombKeepsItsPixelsWithInheritedAlphaTest)
{
    std::vector<unsigned char> expected = RenderMarkers(true);
    ASSERT_GT(VisiblePixels(expected), 80);
    for (float cutoff : {0.25f, 0.5f, 0.9f})
    {
        SCOPED_TRACE(cutoff);
        glAlphaFunc(GL_GREATER, cutoff);
        glEnable(GL_ALPHA_TEST);
        std::vector<unsigned char> actual = RenderMarkers(true);
        EXPECT_EQ(actual, expected);
        EXPECT_EQ(glIsEnabled(GL_ALPHA_TEST), GL_TRUE);
        GLint function = 0;
        GLfloat reference = 0;
        glGetIntegerv(GL_ALPHA_TEST_FUNC, &function);
        glGetFloatv(GL_ALPHA_TEST_REF, &reference);
        EXPECT_EQ(function, GL_GREATER);
        EXPECT_FLOAT_EQ(reference, cutoff);
    }
}

TEST_F(RadarDrawGlTest, HeightIndicatorStaysCloseToRenderedPlayerAndEdgeArrows)
{
    auto boundary = [](const std::vector<unsigned char>& pixels, bool maximum) {
        int result = maximum ? -1 : kImageSize;
        for (int y = 0; y < kImageSize; ++y)
        {
            for (int x = 0; x < kImageSize; ++x)
            {
                if (pixels[((size_t)y * kImageSize + x) * 4 + 3] > 10)
                {
                    result = maximum ? std::max(result, y) : std::min(result, y);
                }
            }
        }
        return result;
    };
    RadarShape shape{{64, 64}, 60, true};
    for (bool offscreen : {false, true})
    {
        for (int vertical : {-1, 1})
        {
            for (int step = 0; step < 24; ++step)
            {
                SCOPED_TRACE(testing::Message() << "offscreen=" << offscreen << " vertical=" << vertical << " step=" << step);
                ncl_math::Vector2 direction = ncl_math::Vector2{1, 0}.Rotated(step * ncl_math::kPi / 12.0f) * (step % 2 ? 8.0f : 0.125f);
                float height = RadarLayerMarker_PlayerHalfHeight(direction, 5, vertical, offscreen);
                RadarLayerPlacement placement = RadarLayerMarker_Place(shape, shape.center, 12, {1, vertical}, 5, height);
                RadarDrawPlayerMarker marker{.pos = placement.marker, .direction = direction, .offscreen = offscreen};
                std::vector<unsigned char> marker_pixels = RenderPlayerMarker(marker, {}, false);
                glClear(GL_COLOR_BUFFER_BIT);
                draw_.BeginPrims();
                draw_.DrawLayerIndicator(placement.indicator, vertical, 5, {255, 255, 255});
                draw_.EndPrims();
                std::vector<unsigned char> arrow_pixels(kImageSize * kImageSize * 4);
                glReadPixels(0, 0, kImageSize, kImageSize, GL_RGBA, GL_UNSIGNED_BYTE, arrow_pixels.data());
                EXPECT_EQ(glGetError(), GL_NO_ERROR);
                int marker_edge = boundary(marker_pixels, vertical < 0);
                int arrow_edge = boundary(arrow_pixels, vertical > 0);
                int gap = vertical * (marker_edge - arrow_edge) - 1;
                EXPECT_GE(gap, 0);
                EXPECT_LE(gap, 3);
            }
        }
    }
}

TEST_F(RadarDrawGlTest, PlayerCrossfadeKeepsItsPixelsWithInheritedAlphaTest)
{
    std::vector<unsigned char> expected = RenderMarkers(false);
    ASSERT_GT(VisiblePixels(expected), 80);
    for (float cutoff : {0.25f, 0.5f, 0.9f})
    {
        SCOPED_TRACE(cutoff);
        glAlphaFunc(GL_GREATER, cutoff);
        glEnable(GL_ALPHA_TEST);
        EXPECT_EQ(RenderMarkers(false), expected);
        EXPECT_EQ(glIsEnabled(GL_ALPHA_TEST), GL_TRUE);
        glDisable(GL_ALPHA_TEST);
        EXPECT_EQ(RenderMarkers(false), expected);
        EXPECT_EQ(glIsEnabled(GL_ALPHA_TEST), GL_FALSE);
    }
}

TEST_F(RadarDrawGlTest, FullPlayerSetAndTrailsMatchSeparateDrawsAcrossRepeatedFrames)
{
    for (int alpha : {255, 128, 64})
    {
        SCOPED_TRACE(alpha);
        std::vector<unsigned char> expected = RenderFullPlayerSet(false, alpha);
        ASSERT_GT(VisiblePixels(expected), 800);
        for (int frame = 0; frame < 16; frame++)
        {
            SCOPED_TRACE(frame);
            draw_.ResetStats();
            EXPECT_EQ(RenderFullPlayerSet(true, alpha), expected);
            EXPECT_EQ(draw_.GetStats().batches, 1);
            EXPECT_EQ(draw_.GetStats().quads, 4320);
        }
    }
}

TEST_F(RadarDrawGlTest, PlayerConeKeepsScreenSizeAndTintAcrossMapScales)
{
    auto render = [&](float scale) {
        RadarTransform transform{};
        transform.projection.basis_x = {0, -1};
        transform.k = scale;
        ncl_math::Vector2 direction = transform.MarkerDirection(0.0f);

        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        draw_.BeginPrims();
        draw_.DrawPlayerCone({64.5f, 64.5f}, direction, 9, ncl_math::kPi / 4.0f, RadarPalette::kHighlight);
        draw_.EndPrims();

        std::vector<unsigned char> pixels(kImageSize * kImageSize * 4);
        glReadPixels(0, 0, kImageSize, kImageSize, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        EXPECT_EQ(glGetError(), GL_NO_ERROR);
        return pixels;
    };

    std::vector<unsigned char> reference = render(1.0f);
    ncl_math::Color ahead = ReadPixel(64, 44);
    EXPECT_NEAR(ahead.r, 37, 1);
    EXPECT_NEAR(ahead.g, 48, 1);
    EXPECT_NEAR(ahead.b, 38, 1);
    EXPECT_EQ(ReadPixel(64, 66).g, 0);

    for (float scale : {0.12f, 0.5f, 2.0f})
    {
        SCOPED_TRACE(scale);
        EXPECT_EQ(render(scale), reference);
    }

    EXPECT_EQ(VisiblePixels(render(0.0f)), 0);
}

TEST_F(RadarDrawGlTest, CoincidentPlayerCrossfadeKeepsOpaqueMarkerBrightness)
{
    auto render = [this](float weight) {
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        draw_.BeginPrims();
        draw_.DrawPlayerMarkerFade({{64, 64}, {}, 1.0f, weight, false}, {{64, 64}, {}, 1.0f, 1.0f - weight, false}, 5, {255, 0, 0});
        draw_.EndPrims();
        std::array<unsigned char, 4> pixel{};
        glReadPixels(64, 64, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel;
    };
    for (float weight : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
    {
        SCOPED_TRACE(weight);
        std::array<unsigned char, 4> pixel = render(weight);
        EXPECT_EQ(pixel[0], 255);
        EXPECT_EQ(pixel[3], 255);
    }
}

TEST_F(RadarDrawGlTest, PlayerMarkerFadePreservesCoincidentGlyphsAndLayerOpacity)
{
    for (bool offscreen : {false, true})
    {
        for (float opacity : {1.0f, 102.0f / 255.0f})
        {
            RadarDrawPlayerMarker marker{{64.25f, 63.75f}, {0.6f, -0.8f}, opacity, 1.0f, offscreen};
            std::vector<unsigned char> expected = RenderPlayerMarker(marker, {}, false);
            for (float weight : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
            {
                SCOPED_TRACE(offscreen);
                SCOPED_TRACE(opacity);
                SCOPED_TRACE(weight);
                RadarDrawPlayerMarker current = marker;
                RadarDrawPlayerMarker previous = marker;
                current.weight = weight;
                previous.weight = 1.0f - weight;
                std::vector<unsigned char> actual = RenderPlayerMarker(current, previous, true);
                int max_error = 0;
                for (size_t index = 0; index < actual.size(); index++)
                {
                    if (index % 4 != 3)
                    {
                        max_error = std::max(max_error, std::abs((int)actual[index] - (int)expected[index]));
                    }
                }
                EXPECT_LE(max_error, 2);
                size_t center = (64 * kImageSize + 64) * 4;
                EXPECT_NEAR(actual[center], 80 * opacity, 1);
                EXPECT_NEAR(actual[center + 1], 160 * opacity, 1);
                EXPECT_NEAR(actual[center + 2], 220 * opacity, 1);
            }
        }
    }
}

TEST_F(RadarDrawGlTest, PlayerMarkerFadeInterpolatesOverlappingCoverage)
{
    RadarDrawPlayerMarker current{{65.25f, 64}, {}, 1.0f, 1.0f, false};
    RadarDrawPlayerMarker previous{{62.75f, 64}, {}, 1.0f, 1.0f, false};
    std::vector<unsigned char> new_pixels = RenderPlayerMarker(current, {}, false);
    std::vector<unsigned char> old_pixels = RenderPlayerMarker(previous, {}, false);
    for (float weight : {0.25f, 0.5f, 0.75f})
    {
        SCOPED_TRACE(weight);
        current.weight = weight;
        previous.weight = 1.0f - weight;
        std::vector<unsigned char> actual = RenderPlayerMarker(current, previous, true);
        int max_error = 0;
        for (size_t index = 0; index < actual.size(); index++)
        {
            if (index % 4 == 3)
            {
                continue;
            }
            int expected = (int)(new_pixels[index] * weight + old_pixels[index] * (1.0f - weight));
            max_error = std::max(max_error, std::abs((int)actual[index] - expected));
        }
        EXPECT_LE(max_error, 1);
    }
}

TEST_F(RadarDrawGlTest, PlayerMarkerFadeKeepsDisjointConfirmedPositions)
{
    RadarDrawPlayerMarker current{{84, 64}, {}, 1.0f, 0.5f, false};
    RadarDrawPlayerMarker previous{{44, 64}, {}, 1.0f, 0.5f, false};
    glAlphaFunc(GL_GREATER, 0.9f);
    glEnable(GL_ALPHA_TEST);
    std::vector<unsigned char> pixels = RenderPlayerMarker(current, previous, true);
    EXPECT_EQ(glIsEnabled(GL_ALPHA_TEST), GL_TRUE);
    for (int x : {44, 84})
    {
        size_t offset = (64 * kImageSize + x) * 4;
        EXPECT_NEAR(pixels[offset], 40, 1);
        EXPECT_NEAR(pixels[offset + 1], 80, 1);
        EXPECT_NEAR(pixels[offset + 2], 110, 1);
    }
    size_t middle = (64 * kImageSize + 64) * 4;
    EXPECT_EQ(pixels[middle], 0);
    EXPECT_EQ(pixels[middle + 3], 0);
}

TEST_F(RadarDrawGlTest, FullPlayerMarkerFadesKeepBrightnessAcrossRepeatedFrames)
{
    auto render = [this](bool pair, float weight) {
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        draw_.ResetStats();
        draw_.BeginPrims();
        for (int player = 0; player < 32; player++)
        {
            ncl_math::Vector2 center{8.0f + (player % 8) * 16.0f, 16.0f + (player / 8) * 28.0f};
            ncl_math::Color color{player % 2 ? 255 : 80, 160, 220};
            if (pair)
            {
                draw_.DrawPlayerMarkerFade({center, {}, 1.0f, weight, false}, {center, {}, 1.0f, 1.0f - weight, false}, 3, color);
            }
            else
            {
                draw_.DrawDisc(center, 3, color);
            }
        }
        draw_.EndPrims();
        std::vector<unsigned char> pixels(kImageSize * kImageSize * 4);
        glReadPixels(0, 0, kImageSize, kImageSize, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        return pixels;
    };
    std::vector<unsigned char> expected = render(false, 1.0f);
    ASSERT_GT(VisiblePixels(expected), 400);
    for (int frame = 0; frame < 32; frame++)
    {
        SCOPED_TRACE(frame);
        std::vector<unsigned char> actual = render(true, (float)frame / 31.0f);
        int max_error = 0;
        for (size_t index = 0; index < actual.size(); index++)
        {
            max_error = std::max(max_error, std::abs((int)actual[index] - (int)expected[index]));
        }
        EXPECT_LE(max_error, 1);
        EXPECT_EQ(draw_.GetStats().batches, 1);
        EXPECT_EQ(draw_.GetStats().quads, 32);
    }
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(RadarDrawGlTest, PlayerMarkerFadeKeepsSeparateGlyphKindsAndLayerOpacities)
{
    for (bool offscreen : {false, true})
    {
        RadarDrawPlayerMarker current{{65.25f, 63.75f}, {0.6f, -0.8f}, 102.0f / 255.0f, 1.0f, offscreen};
        RadarDrawPlayerMarker previous{{62.75f, 64.25f}, {-1, 0}, 1.0f, 1.0f, !offscreen};
        std::vector<unsigned char> new_pixels = RenderPlayerMarker(current, {}, false);
        std::vector<unsigned char> old_pixels = RenderPlayerMarker(previous, {}, false);
        for (float weight : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
        {
            SCOPED_TRACE(offscreen);
            SCOPED_TRACE(weight);
            current.weight = weight;
            previous.weight = 1.0f - weight;
            std::vector<unsigned char> actual = RenderPlayerMarker(current, previous, true);
            int max_error = 0;
            for (size_t index = 0; index < actual.size(); index++)
            {
                if (index % 4 == 3)
                {
                    continue;
                }
                int expected = (int)(new_pixels[index] * weight + old_pixels[index] * (1.0f - weight));
                max_error = std::max(max_error, std::abs((int)actual[index] - expected));
            }
            EXPECT_LE(max_error, 2);
        }
    }
}

TEST_F(RadarDrawGlTest, BlurCaptureIgnoresIncomingScissor)
{
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    ASSERT_TRUE(draw_.DrawBlurBackground(64, 64, 32, true, 0.5f, 1.0f, 128, 128));

    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glScissor(64, 64, 32, 32);
    glEnable(GL_SCISSOR_TEST);
    ASSERT_TRUE(draw_.DrawBlurBackground(64, 64, 32, true, 0.5f, 1.0f, 128, 128));

    std::array<unsigned char, 4> clipped{};
    glReadPixels(80, 80, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, clipped.data());

    EXPECT_EQ(glIsEnabled(GL_SCISSOR_TEST), GL_TRUE);
    std::array<GLint, 4> scissor{};
    glGetIntegerv(GL_SCISSOR_BOX, scissor.data());
    EXPECT_EQ(scissor, (std::array<GLint, 4>{64, 64, 32, 32}));

    glDisable(GL_SCISSOR_TEST);
    glClear(GL_COLOR_BUFFER_BIT);
    ASSERT_TRUE(draw_.DrawBlurBackground(64, 64, 32, true, 0.5f, 1.0f, 128, 128));

    std::array<unsigned char, 4> reference{};
    glReadPixels(80, 80, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, reference.data());
    EXPECT_NEAR(reference[0], 127, 1);
    EXPECT_EQ(clipped, reference);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(RadarDrawGlTest, BlurCaptureRestoresStateAcrossAllocationAndResize)
{
    GLint draw_fb = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fb);

    GLuint read_texture = 0;
    GLuint read_fb = 0;
    glGenTextures(1, &read_texture);
    glBindTexture(GL_TEXTURE_2D, read_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kImageSize, kImageSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    glGenFramebuffers(1, &read_fb);
    glBindFramebuffer(GL_FRAMEBUFFER, read_fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, read_texture, 0);
    ASSERT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE);

    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, draw_fb);

    for (bool split_fbos : {false, true})
    {
        std::array<std::array<unsigned char, 4>, 3> reference{};

        for (bool clipped : {false, true})
        {
            draw_.ResetGl(true);
            draw_.Prepare(RadarGlContext::Current(), nullptr);
            int step = 0;

            for (int size : {32, 32, 48})
            {
                SCOPED_TRACE(testing::Message() << "split=" << split_fbos << "clipped=" << clipped << "step=" << step);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw_fb);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, split_fbos ? read_fb : draw_fb);
                glDisable(GL_SCISSOR_TEST);
                glClearColor(1, 0, 0, 1);
                glClear(GL_COLOR_BUFFER_BIT);

                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, read_texture);
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, read_texture);

                glScissor(64, 64, 16, 16);
                if (clipped)
                {
                    glEnable(GL_SCISSOR_TEST);
                }

                ASSERT_TRUE(draw_.DrawBlurBackground(64, 64, (float)size, true, 0.5f, 1.0f, 128, 128));

                GLint state = 0;
                glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &state);
                EXPECT_EQ(state, split_fbos ? (GLint)read_fb : draw_fb);
                glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &state);
                EXPECT_EQ(state, draw_fb);
                glGetIntegerv(GL_READ_BUFFER, &state);
                EXPECT_EQ(state, split_fbos ? GL_NONE : GL_COLOR_ATTACHMENT0);
                glGetIntegerv(GL_DRAW_BUFFER, &state);
                EXPECT_EQ(state, GL_COLOR_ATTACHMENT0);

                glGetIntegerv(GL_ACTIVE_TEXTURE, &state);
                EXPECT_EQ(state, GL_TEXTURE1);
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &state);
                EXPECT_EQ(state, (GLint)read_texture);
                glActiveTexture(GL_TEXTURE0);
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &state);
                EXPECT_EQ(state, (GLint)read_texture);

                EXPECT_EQ(glIsEnabled(GL_SCISSOR_TEST), clipped ? GL_TRUE : GL_FALSE);
                std::array<GLint, 4> box{};
                glGetIntegerv(GL_SCISSOR_BOX, box.data());
                EXPECT_EQ(box, (std::array<GLint, 4>{64, 64, 16, 16}));

                glBindFramebuffer(GL_READ_FRAMEBUFFER, draw_fb);
                std::array<unsigned char, 4> pixel{};
                glReadPixels(72, 72, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
                EXPECT_NEAR(pixel[0], 127, 1);

                if (clipped)
                {
                    EXPECT_EQ(pixel, reference[step]);
                }
                else
                {
                    reference[step] = pixel;
                }

                glReadPixels(88, 72, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
                EXPECT_NEAR(pixel[0], clipped ? 255 : 127, 1);
                EXPECT_EQ(glGetError(), GL_NO_ERROR);
                step++;
            }
        }
    }

    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, draw_fb);
    glDeleteFramebuffers(1, &read_fb);
    glDeleteTextures(1, &read_texture);
}

TEST_F(RadarDrawGlTest, IndependentOwnersFlushOnlyTheirOwnMonitorAndKeepShaderCache)
{
    RadarRecordingMonitor second_monitor;
    radar::integration::Performance second_performance{&second_monitor};
    RadarDrawContext second{second_performance};
    second.Prepare(RadarGlContext::Current(), nullptr);
    ASSERT_TRUE(second.CheckPrimsAvailable());
    monitor.gpu_begins.clear();
    monitor.counters.fill(0);
    RadarGlAllocations observe;

    draw_.BeginPrims();
    draw_.DrawDisc({32, 32}, 4, {255, 0, 0});
    second.BeginPrims();
    second.DrawDisc({64, 64}, 4, {0, 255, 0});
    EXPECT_TRUE(monitor.gpu_begins.empty());
    EXPECT_TRUE(second_monitor.gpu_begins.empty());
    second.EndFrame();
    EXPECT_TRUE(monitor.gpu_begins.empty());
    EXPECT_EQ(second_monitor.counters[uint32_t(performance::PerfCounterId::RadarBatches)], 1u);
    draw_.EndFrame();
    EXPECT_EQ(monitor.counters[uint32_t(performance::PerfCounterId::RadarBatches)], 1u);
    EXPECT_EQ(draw_.GetStats().quads, 1);
    EXPECT_EQ(second.GetStats().quads, 1);
    EXPECT_TRUE(observe.objects.programs.empty());
    EXPECT_EQ(observe.shader_creates, 0u);
    second.ResetGl(true);
}

TEST_F(RadarDrawGlTest, EndFrameClearsClipFadeRegionAndQueuedVertices)
{
    draw_.BeginPrims();
    draw_.SetPrimClip({0, 0}, 1, false);
    draw_.SetFade({0, 255, 0, 255});
    draw_.DrawDisc({64, 64}, 5, {255, 0, 0});
    draw_.EndFrame();
    int batches = draw_.GetStats().batches;
    draw_.EndFrame();
    EXPECT_EQ(draw_.GetStats().batches, batches);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    draw_.BeginPrims();
    draw_.DrawDisc({64, 64}, 5, {255, 0, 0});
    draw_.EndPrims();
    std::array<unsigned char, 4> pixel{};
    glReadPixels(64, 64, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    EXPECT_EQ(pixel, (std::array<unsigned char, 4>{255, 0, 0, 255}));
}

TEST_F(RadarDrawGlTest, SameNativeLifetimeReleasesActualProgramsAndEffects)
{
    RadarDrawContext owner{performance_};
    owner.Prepare(RadarGlContext::Current(), nullptr);
    RadarGlObjects names;
    {
        RadarGlAllocations observe;
        ASSERT_TRUE(owner.CheckPrimsAvailable());
        ASSERT_TRUE(owner.DrawBlurBackground(0, 0, 32, true, 0, 1, 128, 128));
        names = observe.objects;
    }
    ASSERT_EQ(names.programs.size(), 3u);
    ASSERT_EQ(names.textures.size(), 3u);
    ASSERT_EQ(names.framebuffers.size(), 3u);
    for (GLuint program : names.programs)
    {
        EXPECT_EQ(glIsProgram(program), GL_TRUE);
    }
    for (GLuint texture : names.textures)
    {
        EXPECT_EQ(glIsTexture(texture), GL_TRUE);
    }
    owner.ResetGl(owner.is_context(RadarGlContext::Current(), nullptr));
    glUseProgram(0);
    for (GLuint program : names.programs)
    {
        EXPECT_EQ(glIsProgram(program), GL_FALSE);
    }
    for (GLuint texture : names.textures)
    {
        EXPECT_EQ(glIsTexture(texture), GL_FALSE);
    }
    for (GLuint framebuffer : names.framebuffers)
    {
        EXPECT_EQ(glIsFramebuffer(framebuffer), GL_FALSE);
    }
    EXPECT_EQ(glIsTexture(texture_), GL_TRUE);
    EXPECT_EQ(glIsFramebuffer(framebuffer_), GL_TRUE);
    EXPECT_FALSE(owner.CheckPrimsAvailable());
    owner.ResetGl(false);
    owner.Prepare(RadarGlContext::Current(), nullptr);
    ASSERT_TRUE(owner.CheckPrimsAvailable());
    owner.ResetGl(true);
}

TEST_F(RadarDrawGlTest, ForeignCurrentPreservesOverlappingLinkedProgramsAndImages)
{
    RadarDrawContext owner{performance_};
    owner.Prepare(RadarGlContext::Current(), nullptr);
    RadarGlObjects names;
    {
        RadarGlAllocations observe;
        ASSERT_TRUE(owner.CheckPrimsAvailable());
        ASSERT_TRUE(owner.DrawBlurBackground(0, 0, 32, true, 0, 1, 128, 128));
        names = observe.objects;
    }
    RadarGlContext foreign;
    std::string error;
    ASSERT_TRUE(foreign.Initialize(error)) << error;
    EXPECT_NE(RadarGlContext::Current(), context_.native_context());
    std::vector<GLuint> sentinels;
    GLuint maximum = *std::max_element(names.programs.begin(), names.programs.end());
    ASSERT_LT(maximum, 128u);
    while (sentinels.empty() || sentinels.back() < maximum)
    {
        sentinels.push_back(glCreateProgram());
        ASSERT_LT(sentinels.size(), 128u);
    }
    GLuint vertex = ncl_gl::CompileShader(GL_VERTEX_SHADER, "#version 120\nvoid main(){gl_Position=gl_Vertex;}");
    GLuint fragment = ncl_gl::CompileShader(GL_FRAGMENT_SHADER, "#version 120\nvoid main(){gl_FragColor=vec4(1);}");
    for (GLuint program : names.programs)
    {
        ASSERT_NE(std::find(sentinels.begin(), sentinels.end(), program), sentinels.end());
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glLinkProgram(program);
        GLint linked = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        ASSERT_EQ(linked, GL_TRUE);
    }
    std::vector<GLuint> framebuffer_sentinels;
    GLuint last_framebuffer = *std::max_element(names.framebuffers.begin(), names.framebuffers.end());
    ASSERT_LT(last_framebuffer, 128u);
    while (framebuffer_sentinels.empty() || framebuffer_sentinels.back() < last_framebuffer)
    {
        GLuint name = 0;
        glGenFramebuffers(1, &name);
        framebuffer_sentinels.push_back(name);
        ASSERT_LT(framebuffer_sentinels.size(), 128u);
    }
    const std::array<unsigned char, 4> color{19, 71, 143, 255};
    for (size_t i = 0; i < names.textures.size(); ++i)
    {
        glBindTexture(GL_TEXTURE_2D, names.textures[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, color.data());
        ASSERT_NE(
            std::find(framebuffer_sentinels.begin(), framebuffer_sentinels.end(), names.framebuffers[i]), framebuffer_sentinels.end()
        );
        glBindFramebuffer(GL_FRAMEBUFFER, names.framebuffers[i]);
        ASSERT_EQ(glIsFramebuffer(names.framebuffers[i]), GL_TRUE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, names.textures[i], 0);
        ASSERT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE);
    }
    ASSERT_EQ(glGetError(), GL_NO_ERROR);
    {
        RadarGlAllocations observe;
        owner.BeginPrims();
        owner.DrawDisc({10, 10}, 4, {255, 0, 0});
        owner.ResetGl(owner.is_context(RadarGlContext::Current(), nullptr));
        EXPECT_EQ(observe.delete_calls, 0u);
        EXPECT_EQ(observe.draws, 0u);
    }
    for (GLuint program : names.programs)
    {
        GLint linked = 0;
        EXPECT_EQ(glIsProgram(program), GL_TRUE);
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        EXPECT_EQ(linked, GL_TRUE);
    }
    for (size_t i = 0; i < names.textures.size(); ++i)
    {
        EXPECT_EQ(glIsTexture(names.textures[i]), GL_TRUE);
        EXPECT_EQ(glIsFramebuffer(names.framebuffers[i]), GL_TRUE);
        glBindFramebuffer(GL_FRAMEBUFFER, names.framebuffers[i]);
        EXPECT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE);
        std::array<unsigned char, 4> pixel{};
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        EXPECT_EQ(pixel, color);
    }
    for (GLuint program : sentinels)
    {
        glDeleteProgram(program);
    }
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    glDeleteTextures(static_cast<GLsizei>(names.textures.size()), names.textures.data());
    glDeleteFramebuffers(static_cast<GLsizei>(framebuffer_sentinels.size()), framebuffer_sentinels.data());
    ASSERT_TRUE(context_.MakeCurrent());
    names.Release();
}

TEST_F(RadarDrawGlTest, NoCurrentAndPassiveDestructionNeverDeleteOrFlush)
{
    RadarGlObjects names;
    auto owner = std::make_unique<RadarDrawContext>(performance_);
    owner->Prepare(RadarGlContext::Current(), nullptr);
    {
        RadarGlAllocations observe;
        ASSERT_TRUE(owner->CheckPrimsAvailable());
        names = observe.objects;
    }
    owner->BeginPrims();
    owner->DrawDisc({16, 16}, 4, {255, 0, 0});
    ASSERT_TRUE(context_.ClearCurrent());
    {
        RadarGlAllocations observe;
        owner->ResetGl(owner->is_context(RadarGlContext::Current(), nullptr));
        owner.reset();
        RadarDrawContext unprepared{performance_};
        EXPECT_EQ(observe.delete_calls, 0u);
        EXPECT_EQ(observe.draws, 0u);
    }
    ASSERT_TRUE(context_.MakeCurrent());
    for (GLuint program : names.programs)
    {
        EXPECT_EQ(glIsProgram(program), GL_TRUE);
    }
    names.Release();

    owner = std::make_unique<RadarDrawContext>(performance_);
    owner->Prepare(RadarGlContext::Current(), nullptr);
    {
        RadarGlAllocations observe;
        ASSERT_TRUE(owner->CheckPrimsAvailable());
        names = observe.objects;
        unsigned int deletes = observe.delete_calls;
        owner.reset();
        EXPECT_EQ(observe.delete_calls, deletes);
    }
    for (GLuint program : names.programs)
    {
        EXPECT_EQ(glIsProgram(program), GL_TRUE);
    }
    names.Release();
}
