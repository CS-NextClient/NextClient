#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include "client/cl_demo.h"

namespace
{
    struct DemoSoundBuffer
    {
        std::span<const std::uint8_t> unread;
    };

    struct PlayedSound
    {
        int channel{};
        std::string sample;
        float attenuation{};
        float volume{};
        int flags{};
        int pitch{};
    };

    // Sound payload from dq-pickmeland_v2.dem, frame 449.
    constexpr std::uint8_t kRecordedLanding[] = {
        0x04, 0x00, 0x00, 0x00, // Channel
        0x13, 0x00, 0x00, 0x00, // Sample length
        'p',  'l',  'a',  'y',  'e', 'r', '/', 'p', 'l', '_', 's', 't', 'e', 'p', '1', '.', 'w', 'a', 'v', // Sample
        0x33, 0x33, 0x33, 0x3e, // Volume
        0xcd, 0xcc, 0x4c, 0x3f, // Attenuation
        0x00, 0x00, 0x00, 0x00, // Flags
        0x64, 0x00, 0x00, 0x00, // Pitch
    };

    std::vector<PlayedSound> g_PlayedSounds;

    int ReadDemoSound(void* output, int size, void* file)
    {
        auto& buffer = *static_cast<DemoSoundBuffer*>(file);
        std::size_t length = std::min(static_cast<std::size_t>(size), buffer.unread.size());
        std::memcpy(output, buffer.unread.data(), length);
        buffer.unread = buffer.unread.subspan(length);
        return static_cast<int>(length);
    }

    void PlayDemoSound(int channel, char* sample, float attenuation, float volume, int flags, int pitch)
    {
        g_PlayedSounds.push_back({channel, sample, attenuation, volume, flags, pitch});
    }
} // namespace

TEST(DemoSoundTest, PreservesTheRecordedLandingVolume)
{
    g_PlayedSounds.clear();
    DemoSoundBuffer buffer{kRecordedLanding};

    CL_DemoParseSound(&buffer, ReadDemoSound, PlayDemoSound);

    ASSERT_EQ(g_PlayedSounds.size(), 1);
    const PlayedSound& sound = g_PlayedSounds.front();
    EXPECT_EQ(sound.channel, 4);
    EXPECT_EQ(sound.sample, "player/pl_step1.wav");
    EXPECT_FLOAT_EQ(sound.attenuation, 0.8f);
    EXPECT_FLOAT_EQ(sound.volume, 0.175f);
    EXPECT_EQ(sound.flags, 0);
    EXPECT_EQ(sound.pitch, 100);
    EXPECT_TRUE(buffer.unread.empty());
}

TEST(DemoSoundTest, SkipsTruncatedSoundFrames)
{
    g_PlayedSounds.clear();
    std::span<const std::uint8_t> payload(kRecordedLanding);
    DemoSoundBuffer buffer{payload.first(payload.size() - 1)};

    CL_DemoParseSound(&buffer, ReadDemoSound, PlayDemoSound);

    EXPECT_TRUE(g_PlayedSounds.empty());
}
