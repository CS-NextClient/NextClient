#include <optional>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <goldsrc/engine/EngineDllState.h>

#include "CommandLine.h"
#include "ConnectSession.h"

namespace
{
    class ConnectSessionTest : public testing::Test
    {
    protected:
        next_launcher::ConnectSession session{"startup.example:27015"};
        std::vector<std::string> commands;
        connect_link::QueueClientCommand queue = [this](const char* command) {
            commands.emplace_back(command);
            return true;
        };

        void CompleteFrame(goldsrc::EngineDllState state)
        {
            session.SetHostFrameResult(static_cast<int>(state));
        }
    };
} // namespace

TEST_F(ConnectSessionTest, SubmitsColdStartOnceAfterTheFirstReadyFrame)
{
    EXPECT_TRUE(session.HasStartupFailure());
    EXPECT_FALSE(session.SubmitStartup(queue, true));
    CompleteFrame(goldsrc::EngineDllState::Active);
    EXPECT_FALSE(session.SubmitStartup(queue, false));
    EXPECT_TRUE(commands.empty());

    EXPECT_FALSE(session.SubmitStartup(queue, true));
    EXPECT_FALSE(session.SubmitStartup(queue, true));
    EXPECT_EQ(commands, (std::vector<std::string>{"connect startup.example:27015"}));
    EXPECT_FALSE(session.HasStartupFailure());
    EXPECT_FALSE(session.get_startup_address());
}

TEST_F(ConnectSessionTest, ReportsColdStartRejectionOnceAndAcceptsFurtherLinks)
{
    CompleteFrame(goldsrc::EngineDllState::Active);
    EXPECT_EQ(session.SubmitStartup([](const char*) { return false; }, true), "startup.example:27015");
    EXPECT_FALSE(session.SubmitStartup(queue, true));
    EXPECT_TRUE(session.HasStartupFailure());
    EXPECT_FALSE(session.get_startup_address());

    EXPECT_FALSE(session.Receive("a.example", [](const char*) { return false; }, true));
    EXPECT_TRUE(session.Receive("b.example", queue, true));
    EXPECT_TRUE(session.Receive("c.example", queue, true));
    EXPECT_EQ(commands, (std::vector<std::string>{"connect b.example:27015", "connect c.example:27015"}));
}

TEST_F(ConnectSessionTest, RejectsIncomingLinksBeforeReadinessDuringRecoveryAndOnTheFinalFrame)
{
    EXPECT_FALSE(session.Receive("a.example", queue, true));
    CompleteFrame(goldsrc::EngineDllState::Active);
    EXPECT_FALSE(session.Receive("a.example", queue, false));

    EXPECT_TRUE(session.Receive("a.example", queue, true));
    CompleteFrame(goldsrc::EngineDllState::Restart);
    EXPECT_FALSE(session.Receive("a.example", queue, true));
    EXPECT_FALSE(session.SubmitStartup(queue, true));
    EXPECT_EQ(session.get_startup_address(), "startup.example:27015");
    EXPECT_TRUE(session.HasStartupFailure());

    CompleteFrame(goldsrc::EngineDllState::Close);
    EXPECT_FALSE(session.Receive("a.example", queue, true));
    EXPECT_EQ(commands, (std::vector<std::string>{"connect a.example:27015"}));
}

TEST_F(ConnectSessionTest, RejectsReentrantRequestsWhileTheEngineQueuesACommand)
{
    CompleteFrame(goldsrc::EngineDllState::Active);
    auto reenter = [this](const char* command) {
        commands.emplace_back(command);
        CompleteFrame(goldsrc::EngineDllState::Active);
        EXPECT_FALSE(session.Receive("nested.example", queue, true));
        EXPECT_FALSE(session.SubmitStartup(queue, true));
        return true;
    };

    EXPECT_TRUE(session.Receive("first.example", reenter, true));
    EXPECT_FALSE(session.SubmitStartup(reenter, true));
    EXPECT_EQ(commands, (std::vector<std::string>{"connect first.example:27015", "connect startup.example:27015"}));
    EXPECT_FALSE(session.HasStartupFailure());
}

TEST(ConnectSessionStartupTest, OrdinaryEarlyExitSucceedsAndInterruptedLinkRequestsARetry)
{
    next_launcher::ConnectSession ordinary;
    EXPECT_FALSE(ordinary.HasStartupFailure());
    EXPECT_FALSE(ordinary.get_startup_address());

    next_launcher::ConnectSession link("startup.example:27015");
    EXPECT_TRUE(link.HasStartupFailure());
    EXPECT_EQ(link.get_startup_address(), "startup.example:27015");
}

TEST(LauncherCommandLineTest, MatchesHijackAndGameOnlyAsSeparateArguments)
{
    CCommandLine command;
    command.CreateCmdLine(R"("D:\cs-hijack\my-game\cstrike.exe" +name "Player -hijack" -gamepad)");
    EXPECT_FALSE(command.FindParameterValue("-hijack"));
    EXPECT_FALSE(command.FindParameterValue("-game"));

    command.CreateCmdLine("cstrike.exe -game cstrike -hijack");
    EXPECT_TRUE(command.FindParameterValue("-hijack"));
    EXPECT_EQ(command.FindParameterValue("-game"), "cstrike");
}

TEST(LauncherCommandLineTest, KeepsSelectedGameWhenRestartAddressContainsGameSwitchText)
{
    CCommandLine command;
    command.CreateCmdLine(R"("D:\cs-noupdate\cstrike.exe" -game cstrike -windowed +load old)");
    command.ApplyRestartArguments("+connect play-game.example:27017");

    EXPECT_EQ(command.FindParameterValue("-game"), "cstrike");
    EXPECT_EQ(command.FindParameterValue("+load"), "old");
    EXPECT_FALSE(command.FindParameterValue("-noupdate"));
    EXPECT_EQ(command.FindParameterValue("+connect"), "play-game.example:27017");
}

TEST(LauncherCommandLineTest, ReplacesGameAndSavedGameFromEngineRestartArguments)
{
    CCommandLine command;
    command.CreateCmdLine("cstrike.exe -game cstrike +load old -windowed");
    command.ApplyRestartArguments("-game valve +load quick");
    EXPECT_STREQ(command.GetCmdLine(), "cstrike.exe -novid -game valve +load quick");
}
