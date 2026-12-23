#include "DeathMarks.h"

#include <ncl_math/scalar.h>

void DeathMarks::Reset()
{
    for (Mark& mark : marks_)
    {
        mark.player = 0;
    }
}

void DeathMarks::Add(int player, ncl_math::Vector3 world, ncl_math::Color color, float time)
{
    Mark& mark = marks_[head_];
    mark.pos = world;
    mark.color = color;
    mark.time = time;
    mark.player = player;
    head_ = (head_ + 1) % kMax;
}

void DeathMarks::Forget(int player)
{
    for (Mark& mark : marks_)
    {
        if (mark.player == player)
        {
            mark.player = 0;
        }
    }
}

int DeathMarks::CollectVisible(std::span<Visible> out, float time)
{
    int result = 0;

    for (Mark& mark : marks_)
    {
        if (!mark.player || result >= (int)out.size())
        {
            continue;
        }

        float age = time - mark.time;

        if (age < 0.0f || age >= kLifetime)
        {
            mark.player = 0;
            continue;
        }

        float vis = ncl_math::HoldLinear(age, kHold, kLifetime);
        out[result++] = {mark.pos, mark.color, (int)(vis * 255.0f)};
    }

    return result;
}
