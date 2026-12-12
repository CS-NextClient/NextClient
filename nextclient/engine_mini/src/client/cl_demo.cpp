#include "cl_demo.h"

#include <algorithm>
#include <bit>
#include <cstdint>

#include <ncl_perf/profiler.h>

#include "common/filesystem.h"
#include "engine.h"

namespace
{
    constexpr std::uint32_t kMaxSoundSampleLength = 255;

    struct DemoSoundHeader
    {
        std::int32_t channel{};
        std::uint32_t sample_length{};
    };

    struct DemoSoundParameters
    {
        float volume{};
        float attenuation{};
        std::int32_t flags{};
        std::int32_t pitch{};
    };

    static_assert(std::endian::native == std::endian::little);
    static_assert(sizeof(DemoSoundHeader) == 8);
    static_assert(sizeof(DemoSoundParameters) == 16);
} // namespace

void CL_Stop_f()
{
    NCL_PROFILE_SCOPE();

    eng()->CL_Stop_f.InvokeChained();
}

void CL_DemoParseSound()
{
    NCL_PROFILE_SCOPE();

    CL_DemoParseSound(cls->demofile, FS_Read, [](int channel, char* sample, float attenuation, float volume, int flags, int pitch) {
        eng()->CL_DemoPlaySound.InvokeChained(channel, sample, attenuation, volume, flags, pitch);
    });
}

void CL_DemoParseSound(void* demo_file, DemoSoundReadFunc read, DemoPlaySoundFunc play_sound)
{
    DemoSoundHeader header;
    if (read(&header, sizeof(header), demo_file) != sizeof(header))
    {
        return;
    }

    char sample[kMaxSoundSampleLength + 1]{};
    int sample_length = static_cast<int>(std::min(header.sample_length, kMaxSoundSampleLength));
    if (read(sample, sample_length, demo_file) != sample_length)
    {
        return;
    }

    DemoSoundParameters parameters;
    if (read(&parameters, sizeof(parameters), demo_file) != sizeof(parameters))
    {
        return;
    }

    play_sound(header.channel, sample, parameters.attenuation, parameters.volume, parameters.flags, parameters.pitch);
}
