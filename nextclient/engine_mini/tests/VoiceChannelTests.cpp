#include <array>

#include <gtest/gtest.h>
#include <nitroapi/chain/HandlersChainInterface.h>

#include "client/cl_sound.h"

TEST(VoiceChannelTests, ViewChangeMovesOnlyNetworkVoiceFromTheOldEntity)
{
    goldsrc::sfx_t voice{"?VoiceData"};
    goldsrc::sfx_t sound{"ambient/machine.wav"};
    int old_viewentity = 1;
    int new_viewentity = 2;

    std::array<goldsrc::channel_t, 4> channels{};
    channels[0].sfx = &voice;
    channels[0].entnum = old_viewentity;
    channels[0].entchannel = goldsrc::CHAN_NETWORKVOICE_BASE;
    channels[0].pos = 100;
    channels[1].sfx = &sound;
    channels[1].entnum = old_viewentity;
    channels[1].entchannel = goldsrc::CHAN_STATIC;
    channels[2].entnum = old_viewentity;
    channels[3].sfx = &voice;
    channels[3].entnum = new_viewentity + 1;
    channels[3].entchannel = goldsrc::CHAN_NETWORKVOICE_BASE + 1;

    S_MoveVoiceChannels(channels, old_viewentity, new_viewentity);

    EXPECT_EQ(channels[0].entnum, new_viewentity);
    EXPECT_EQ(channels[0].entchannel, goldsrc::CHAN_NETWORKVOICE_BASE);
    EXPECT_EQ(channels[0].pos, 100);
    EXPECT_EQ(channels[1].entnum, old_viewentity);
    EXPECT_EQ(channels[2].entnum, old_viewentity);
    EXPECT_EQ(channels[3].entnum, new_viewentity + 1);
}
