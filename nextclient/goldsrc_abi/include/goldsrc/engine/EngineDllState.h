#pragma once

namespace goldsrc
{
    enum class EngineDllState
    {
        Inactive = 0,
        Active = 1,
        Paused = 2,
        Close = 3,
        Transition = 4,
        Restart = 5,
    };
} // namespace goldsrc
