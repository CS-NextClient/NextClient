#include "hud/HudSpriteBlend.h"

#include <goldsrc/engine/model.h>
#include <goldsrc/format/sprite_texture_format.h>
#include <ncl_gl/context.h>
#include <ncl_gl/loader.h>
#include <ncl_gl/program.h>

#include "hud/shader_source.h"

bool HudSpriteRegion::Matches(goldsrc::HSPRITE_t handle, const goldsrc::wrect_t& bounds) const
{
    return sprite == handle && rect.left == bounds.left && rect.right == bounds.right && rect.top == bounds.top &&
           rect.bottom == bounds.bottom;
}

HudSpriteBlend::~HudSpriteBlend()
{
    Reset();
}

void HudSpriteBlend::Reset()
{
    if (program_ && ncl_gl::CurrentContext() == context_)
    {
        glDeleteProgram(program_);
    }
    program_ = 0;
    context_ = nullptr;
    window_ = nullptr;
}

bool HudSpriteBlend::EnsureProgram(void* window)
{
    void* context = ncl_gl::CurrentContext();
    if (context == context_ && window == window_)
    {
        return program_ != 0;
    }

    Reset();
    context_ = context;
    window_ = window;
    if (!context || !ncl_gl::EnsureLoaded() || !GLAD_GL_VERSION_2_0)
    {
        return false;
    }

    std::string vertex = hud::LoadShaderSource("hud_sprite.vert");
    std::string fragment = hud::LoadShaderSource("hud_sprite.frag");
    program_ = ncl_gl::LinkProgram(vertex.c_str(), fragment.c_str(), nullptr, 0);
    if (program_)
    {
        coverage_from_rgb_ = glGetUniformLocation(program_, "coverage_from_rgb");
    }
    return program_ != 0;
}

void HudSpriteBlend::Draw(
    const goldsrc::cl_enginefunc_t& engine,
    goldsrc::HSPRITE_t sprite,
    int frame,
    int x,
    int y,
    const goldsrc::wrect_t* rect,
    ncl_math::Color color
)
{
    if (color.a == 0)
    {
        return;
    }

    const goldsrc::model_t* model = engine.GetSpritePointer(sprite);
    if (!model || !model->cache.data)
    {
        return;
    }

    const goldsrc::msprite_t* sprite_model = static_cast<const goldsrc::msprite_t*>(model->cache.data);
    int width = engine.pfnSPR_Width(sprite, frame);
    int height = engine.pfnSPR_Height(sprite, frame);

    // Additive HUD atlases store glyph coverage in RGB and have an opaque alpha channel.
    GLint previous_program = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &previous_program);
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_ENABLE_BIT);
    glUseProgram(program_);
    glUniform1i(coverage_from_rgb_, sprite_model->texFormat <= goldsrc::SPR_ADDITIVE);
    glDisable(GL_ALPHA_TEST);
    glBlendEquation(GL_FUNC_ADD);
    glColor4ub(color.r, color.g, color.b, color.a);
    engine.pfnSPR_DrawGeneric(frame, x, y, rect, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, width, height);
    glUseProgram(static_cast<GLuint>(previous_program));
    glPopAttrib();
}
