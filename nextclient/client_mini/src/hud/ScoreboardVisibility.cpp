#include "ScoreboardVisibility.h"

hud::ScoreboardVisibility::ScoreboardVisibility(FindVisibleFunc find_visible) :
    find_visible_(find_visible)
{}

void hud::ScoreboardVisibility::BeginFrame()
{
    visible_.reset();
}

bool hud::ScoreboardVisibility::CheckVisible(bool enabled)
{
    if (!enabled)
    {
        return false;
    }

    if (!visible_.has_value())
    {
        visible_ = find_visible_();
    }

    return *visible_;
}
