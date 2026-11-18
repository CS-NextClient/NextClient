#pragma once

namespace video_options_test
{
    struct VideoPage
    {
        bool writable{};
        int attempts{};

        bool SavePendingSettings()
        {
            ++attempts;
            return writable;
        }
    };
} // namespace video_options_test
