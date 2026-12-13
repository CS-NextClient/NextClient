#include "hud/shader_source.h"

#include <cmrc/cmrc.hpp>

CMRC_DECLARE(client_mini_rc);

std::string hud::LoadShaderSource(const char* name)
{
    auto file = cmrc::client_mini_rc::get_filesystem().open(std::string("assets/shaders/") + name);
    return std::string(file.begin(), file.end());
}
