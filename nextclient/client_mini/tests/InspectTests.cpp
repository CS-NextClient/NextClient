#include <array>
#include <cstddef>
#include <cstring>

#include <goldsrc/client_api.h>
#include <goldsrc/cstrike/weapons.h>
#include <goldsrc/engine/model.h>
#include <goldsrc/entity.h>
#include <goldsrc/event_api.h>
#include <goldsrc/format/studio.h>
#include <goldsrc/studio_api.h>
#include <gtest/gtest.h>

#include "inspect.h"

goldsrc::cl_enginefunc_t gEngfuncs{};
goldsrc::engine_studio_api_t IEngineStudio{};
goldsrc::local_state_t g_LastPlayerState{};
int g_CurrentWeaponId{};
int g_iUser1{};

namespace
{
    struct StudioModel
    {
        goldsrc::studiohdr_t header{};
        std::array<goldsrc::mstudioseqdesc_t, 18> sequences{};
    };

    class InspectTest : public testing::Test
    {
    protected:
        StudioModel studio_{};
        goldsrc::model_t model_{};
        goldsrc::cl_entity_t view_model_{};
        goldsrc::event_api_s events_{};
        float time_ = 100.0f;
        int played_sequence_ = -1;
        int played_body_ = -1;
        int forwarded_{};
        void (*lookat_)(){};

    private:
        static InspectTest* active_;

    protected:
        void SetUp() override
        {
            active_ = this;
            g_LastPlayerState = {};
            SetPredictedWeapon(goldsrc::cstrike::WEAPON_AK47);
            g_iUser1 = 0;

            studio_.header.length = sizeof(studio_);
            studio_.header.seqindex = offsetof(StudioModel, sequences);
            studio_.header.numseq = static_cast<int>(studio_.sequences.size());
            for (goldsrc::mstudioseqdesc_t& sequence : studio_.sequences)
            {
                sequence.fps = 30.0f;
                sequence.numframes = 45;
            }

            model_.type = goldsrc::mod_studio;
            model_.cache.data = &studio_.header;
            std::strcpy(model_.name, "models/custom/v_rifle.mdl");
            view_model_.model = &model_;
            view_model_.curstate.body = 2;

            gEngfuncs.GetClientTime = get_client_time;
            gEngfuncs.GetViewModel = get_view_model;
            gEngfuncs.pfnAddCommand = [](const char* command, void (*callback)()) {
                EXPECT_STREQ(command, "lookat");
                active_->lookat_ = callback;
                return 1;
            };
            gEngfuncs.pfnServerCmd = [](const char* command) {
                EXPECT_STREQ(command, "lookat");
                ++active_->forwarded_;
                return 1;
            };
            events_.EV_WeaponAnimation = [](int sequence, int body) {
                active_->played_sequence_ = sequence;
                active_->played_body_ = body;
            };
            gEngfuncs.pEventAPI = &events_;
            IEngineStudio.Mod_Extradata = LoadModelData;

            InspectInit();
            ASSERT_NE(lookat_, nullptr);
        }

        void TearDown() override
        {
            // Advance past the last animation because the command handler has process-wide state.
            time_ += 10.0f;
            InspectThink();
            gEngfuncs = {};
            IEngineStudio = {};
            active_ = nullptr;
        }

        void SetPredictedWeapon(int weapon_id)
        {
            g_CurrentWeaponId = weapon_id;
            g_LastPlayerState.client.m_iId = weapon_id;
            g_LastPlayerState.weapondata[weapon_id].m_iId = weapon_id;
        }

    private:
        static float get_client_time()
        {
            return active_->time_;
        }

        static goldsrc::cl_entity_t* get_view_model()
        {
            return &active_->view_model_;
        }

        static void* LoadModelData(goldsrc::model_t* model)
        {
            EXPECT_EQ(model, &active_->model_);
            model->cache.data = &active_->studio_.header;
            return model->cache.data;
        }
    };

    struct Grenade
    {
        int weapon_id;
        const char* model_path;
    };

    class GrenadeInspectTest : public InspectTest, public testing::WithParamInterface<Grenade>
    {
    protected:
        void SetUp() override
        {
            InspectTest::SetUp();
            const Grenade& grenade = GetParam();
            SetPredictedWeapon(grenade.weapon_id);
            std::strcpy(model_.name, grenade.model_path);
            std::strcpy(studio_.sequences[4].label, "inspect");
        }
    };

    InspectTest* InspectTest::active_{};
} // namespace

TEST_F(InspectTest, PlaysNamedSequenceFromServerModelLocally)
{
    std::strcpy(studio_.sequences[8].label, "LookAt01");

    lookat_();

    EXPECT_EQ(played_sequence_, 8);
    EXPECT_EQ(played_body_, 2);
    EXPECT_EQ(forwarded_, 0);
}

TEST_F(InspectTest, LoadsStudioDataBeforeResolvingInspect)
{
    std::strcpy(studio_.sequences[8].label, "inspect");
    model_.cache.data = nullptr;

    lookat_();

    EXPECT_EQ(played_sequence_, 8);
    EXPECT_EQ(forwarded_, 0);
}

TEST_F(InspectTest, ForwardsServerModelWithoutNamedInspect)
{
    std::strcpy(studio_.sequences[6].label, "shoot_emptynoinspect");

    lookat_();

    EXPECT_EQ(played_sequence_, -1);
    EXPECT_EQ(forwarded_, 1);
}

TEST_F(InspectTest, PlaysLegacySequenceFromDefaultModel)
{
    std::strcpy(model_.name, "models/v_m4a1.mdl");
    SetPredictedWeapon(goldsrc::cstrike::WEAPON_M4A1);
    view_model_.curstate.sequence = goldsrc::cstrike::M4A1_UNSIL_IDLE;

    lookat_();

    EXPECT_EQ(played_sequence_, 15);
    EXPECT_EQ(forwarded_, 0);
}

TEST_F(InspectTest, PrefersNamedSequenceOverLegacyIndexAtDefaultPath)
{
    std::strcpy(model_.name, "models/v_knife.mdl");
    SetPredictedWeapon(goldsrc::cstrike::WEAPON_KNIFE);
    std::strcpy(studio_.sequences[8].label, "idle1");
    std::strcpy(studio_.sequences[10].label, "lookat01");

    lookat_();

    EXPECT_EQ(played_sequence_, 10);
    EXPECT_EQ(forwarded_, 0);
}

TEST_F(InspectTest, UsesServerSilencerStateWhenWeaponPredictionIsUnavailable)
{
    g_CurrentWeaponId = goldsrc::cstrike::WEAPON_M4A1;
    g_LastPlayerState.client.m_iId = goldsrc::cstrike::WEAPON_NONE;
    g_LastPlayerState.client.weaponanim = goldsrc::cstrike::M4A1_IDLE;
    std::strcpy(studio_.sequences[14].label, "inspect");
    std::strcpy(studio_.sequences[15].label, "inspect_unsil");

    lookat_();
    ASSERT_EQ(played_sequence_, 14);

    view_model_.curstate.sequence = played_sequence_;
    time_ += 0.6f;
    played_sequence_ = -1;
    lookat_();
    EXPECT_EQ(played_sequence_, 14);

    g_LastPlayerState.client.weaponanim = goldsrc::cstrike::M4A1_UNSIL_IDLE;
    view_model_.curstate.sequence = goldsrc::cstrike::M4A1_UNSIL_IDLE;
    time_ += 0.6f;
    lookat_();
    ASSERT_EQ(played_sequence_, 15);

    view_model_.curstate.sequence = played_sequence_;
    time_ += 2.0f;
    InspectThink();

    EXPECT_EQ(played_sequence_, goldsrc::cstrike::M4A1_UNSIL_IDLE);
    EXPECT_EQ(forwarded_, 0);
}

TEST_F(InspectTest, UsesPredictedSilencerState)
{
    SetPredictedWeapon(goldsrc::cstrike::WEAPON_M4A1);
    g_LastPlayerState.client.weaponanim = goldsrc::cstrike::M4A1_UNSIL_IDLE;
    g_LastPlayerState.weapondata[goldsrc::cstrike::WEAPON_M4A1].m_iWeaponState = goldsrc::cstrike::WPNSTATE_M4A1_SILENCED;
    std::strcpy(studio_.sequences[14].label, "inspect");
    std::strcpy(studio_.sequences[15].label, "inspect_unsil");

    lookat_();

    EXPECT_EQ(played_sequence_, 14);
    EXPECT_EQ(forwarded_, 0);
}

TEST_F(InspectTest, WaitsForPredictedReloadAndAttack)
{
    goldsrc::weapon_data_t& weapon_data = g_LastPlayerState.weapondata[goldsrc::cstrike::WEAPON_AK47];
    std::strcpy(studio_.sequences[8].label, "inspect");

    weapon_data.m_fInReload = 1;
    lookat_();
    EXPECT_EQ(played_sequence_, -1);

    weapon_data.m_fInReload = 0;
    weapon_data.m_flNextPrimaryAttack = 0.25f;
    lookat_();
    EXPECT_EQ(played_sequence_, -1);

    weapon_data.m_flNextPrimaryAttack = 0.0f;
    lookat_();
    EXPECT_EQ(played_sequence_, 8);
    EXPECT_EQ(forwarded_, 0);
}

TEST_F(InspectTest, PreservesReloadWhenWeaponPredictionIsUnavailable)
{
    g_CurrentWeaponId = goldsrc::cstrike::WEAPON_M4A1;
    g_LastPlayerState.client.m_iId = goldsrc::cstrike::WEAPON_NONE;
    g_LastPlayerState.client.weaponanim = goldsrc::cstrike::M4A1_RELOAD;
    view_model_.curstate.sequence = goldsrc::cstrike::M4A1_RELOAD;
    std::strcpy(studio_.sequences[14].label, "inspect");

    lookat_();

    EXPECT_EQ(played_sequence_, -1);
    EXPECT_EQ(forwarded_, 0);

    g_LastPlayerState.client.weaponanim = goldsrc::cstrike::M4A1_IDLE;
    view_model_.curstate.sequence = goldsrc::cstrike::M4A1_IDLE;
    lookat_();

    EXPECT_EQ(played_sequence_, 14);
}

TEST_F(InspectTest, RestoresInspectDuringIdleAndStopsOnModelChange)
{
    std::strcpy(studio_.sequences[8].label, "inspect_1");
    lookat_();
    ASSERT_EQ(played_sequence_, 8);

    view_model_.curstate.sequence = played_sequence_;
    view_model_.curstate.animtime = time_;
    InspectThink();

    view_model_.curstate.sequence = 0;
    view_model_.curstate.animtime = time_ + 0.1f;
    InspectThink();
    EXPECT_EQ(view_model_.curstate.sequence, 8);
    EXPECT_EQ(view_model_.curstate.animtime, time_);

    goldsrc::model_t replacement = {};
    view_model_.model = &replacement;
    view_model_.curstate.sequence = 0;
    view_model_.curstate.animtime = time_ + 0.2f;
    InspectThink();
    EXPECT_EQ(view_model_.curstate.sequence, 0);
    EXPECT_EQ(view_model_.curstate.animtime, time_ + 0.2f);
}

TEST_P(GrenadeInspectTest, PlaysInspectWhileIdle)
{
    lookat_();

    EXPECT_EQ(played_sequence_, 4);
    EXPECT_EQ(forwarded_, 0);
}

TEST_P(GrenadeInspectTest, ReturnsToIdleWhenEngineStillPlaysInspect)
{
    lookat_();
    ASSERT_EQ(played_sequence_, 4);
    view_model_.curstate.sequence = played_sequence_;
    InspectThink();

    time_ += 2.0f;
    InspectThink();

    EXPECT_EQ(played_sequence_, 0);
    EXPECT_EQ(played_body_, 2);
    EXPECT_EQ(forwarded_, 0);
}

TEST_P(GrenadeInspectTest, RestoresShieldIdleAfterInspect)
{
    std::strcpy(studio_.sequences[4].label, "shield_idle");
    std::strcpy(studio_.sequences[7].label, "inspect");
    view_model_.curstate.sequence = 4;

    lookat_();
    ASSERT_EQ(played_sequence_, 7);
    view_model_.curstate.sequence = played_sequence_;
    InspectThink();

    time_ += 2.0f;
    InspectThink();

    EXPECT_EQ(played_sequence_, 4);
    EXPECT_EQ(forwarded_, 0);
}

TEST_P(GrenadeInspectTest, PreservesPullPinAndThrowSequences)
{
    view_model_.curstate.sequence = 1;
    lookat_();
    EXPECT_EQ(played_sequence_, -1);

    view_model_.curstate.sequence = 0;
    lookat_();
    ASSERT_EQ(played_sequence_, 4);
    view_model_.curstate.sequence = played_sequence_;
    InspectThink();

    view_model_.curstate.sequence = 2;
    time_ += 2.0f;
    InspectThink();
    EXPECT_EQ(view_model_.curstate.sequence, 2);
    EXPECT_EQ(played_sequence_, 4);

    played_sequence_ = -1;
    lookat_();
    EXPECT_EQ(played_sequence_, -1);
    EXPECT_EQ(forwarded_, 0);
}

INSTANTIATE_TEST_SUITE_P(
    GrenadeTypes,
    GrenadeInspectTest,
    testing::Values(
        Grenade{goldsrc::cstrike::WEAPON_HEGRENADE, "models/v_hegrenade.mdl"},
        Grenade{goldsrc::cstrike::WEAPON_FLASHBANG, "models/v_flashbang.mdl"},
        Grenade{goldsrc::cstrike::WEAPON_SMOKEGRENADE, "models/custom/v_smoke.mdl"}
    )
);
