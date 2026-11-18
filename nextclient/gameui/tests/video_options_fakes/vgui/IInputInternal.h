#pragma once

#include <vgui/KeyCode.h>

namespace video_options_test
{
    struct Input
    {
        bool alt{};

        bool IsKeyDown(vgui2::KeyCode code) const
        {
            return alt && (code == vgui2::KEY_LALT || code == vgui2::KEY_RALT);
        }
    };

    inline Input* input()
    {
        static Input instance;
        return &instance;
    }
} // namespace video_options_test

namespace vgui2
{
    using video_options_test::input;
}
