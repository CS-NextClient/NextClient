#pragma once

#include <optional>

namespace hud
{
    class ScoreboardVisibility
    {
    public:
        using FindVisibleFunc = bool (*)();

    private:
        FindVisibleFunc find_visible_;
        std::optional<bool> visible_;

    public:
        explicit ScoreboardVisibility(FindVisibleFunc find_visible);

        void BeginFrame();
        bool CheckVisible(bool enabled);
    };
} // namespace hud
