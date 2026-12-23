#include <algorithm>
#include <array>
#include <cstring>
#include <string>

#include <gtest/gtest.h>

#include "StudioModelTestSupport.h"
#include "engine.h"
#include "client/spriteapi.h"
#include "common/model.h"

extern SPRITELIST* gSpriteList;
extern int gSpriteCount;

namespace
{
    class SpriteApiTest : public testing::Test
    {
        goldsrc::cl_enginefunc_dst_t callbacks_{};
        goldsrc::cl_enginefunc_dst_t* previous_ = p_g_engdstAddrs;
        goldsrc::qboolean previous_mipmap_ = gSpriteMipMap;

    protected:
        void SetUp() override
        {
            ASSERT_EQ(gSpriteList, nullptr);
            ASSERT_EQ(mod_numknown, 0);
            callbacks_.pfnSPR_Load = [](const char**) {};
            callbacks_.COM_LoadFile = [](const char**, int*, int**) {};
            p_g_engdstAddrs = &callbacks_;
        }

        void TearDown() override
        {
            SPR_ResetState();
            std::fill_n(mod_known, mod_numknown, goldsrc::model_t{});
            mod_numknown = 0;
            gSpriteMipMap = previous_mipmap_;
            p_g_engdstAddrs = previous_;
        }
    };
} // namespace

TEST_F(SpriteApiTest, FullTablePreservesExistingHandles)
{
    goldsrc::msprite_t resource = {};
    resource.numframes = 1;
    mod_numknown = 2;
    for (int i = 0; i < mod_numknown; ++i)
    {
        mod_known[i] = {};
        mod_known[i].type = goldsrc::mod_sprite;
        mod_known[i].cache.data = &resource;
    }
    std::strcpy(mod_known[0].name, "sprites/last.spr");
    std::strcpy(mod_known[1].name, "sprites/extra.spr");

    char other[] = "sprites/other.spr";
    std::array<SPRITELIST, MAX_SPRITES> slots;
    slots.fill({&mod_known[0], other, 1});
    slots.back().pName = mod_known[0].name;
    gSpriteList = slots.data();
    gSpriteCount = MAX_SPRITES;

    EXPECT_EQ(SPR_Load(mod_known[1].name), 0);
    EXPECT_EQ(slots.back().pSprite, &mod_known[0]);
    EXPECT_FALSE(SPR_IsLoaded(mod_known[1].name));
    EXPECT_EQ(SPR_Load(mod_known[0].name), MAX_SPRITES);
}

TEST(SpriteApi, LongestSpritePathFitsModelLoadName)
{
    std::string asset(goldsrc::MAX_MODEL_NAME - sizeof("sprites/.spr"), 'a');
    std::string path = "sprites/" + asset + ".spr";
    ASSERT_GE(sizeof(loadname), asset.size() + 1);
    COM_FileBase(path.c_str(), loadname);
    EXPECT_EQ(asset, loadname);
    loadname[0] = '\0';
}

TEST_F(SpriteApiTest, MissingSpritesLeaveModelSlotsAvailable)
{
    SPRITELIST slot = {};
    gSpriteList = &slot;
    gSpriteCount = 1;

    EXPECT_EQ(SPR_Load("sprites/radar/missing.spr"), 0);
    EXPECT_EQ(SPR_Load("sprites/radar/another.spr"), 0);
    EXPECT_EQ(mod_numknown, 0);
    EXPECT_EQ(slot.pSprite, nullptr);
    EXPECT_EQ(slot.pName, nullptr);
    EXPECT_FALSE(SPR_IsLoaded("sprites/radar/missing.spr"));
}

TEST_F(SpriteApiTest, FullModelTableStillServesKnownSprites)
{
    mod_numknown = goldsrc::MAX_KNOWN_MODELS;
    goldsrc::model_t& model = mod_known[mod_numknown - 1];
    goldsrc::msprite_t resource = {};
    resource.numframes = 2;
    model.type = goldsrc::mod_sprite;
    model.cache.data = &resource;
    std::strcpy(model.name, "sprites/known.spr");

    std::array<SPRITELIST, 2> slots = {{{&model, model.name, 2}, {}}};
    gSpriteList = slots.data();
    gSpriteCount = (int)slots.size();

    const char* extra = "sprites/radar/extra.spr";
    studio_test::g_Files.emplace(extra, "present");
    EXPECT_EQ(SPR_Load(extra), 0);
    studio_test::g_Files.erase(extra);

    EXPECT_EQ(slots.back().pSprite, nullptr);
    EXPECT_EQ(SPR_Load(model.name), 1);
    EXPECT_EQ(slots.front().frameCount, 2);
    EXPECT_EQ(mod_numknown, goldsrc::MAX_KNOWN_MODELS);
}
