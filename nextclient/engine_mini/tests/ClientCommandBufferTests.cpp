#include <array>
#include <cstring>
#include <string_view>

#include <gtest/gtest.h>
#include <goldsrc/client_api.h>
#include <goldsrc/engine/net.h>

#include "console/ClientCommandBuffer.h"

namespace
{
    class ClientCommandBufferTest : public testing::Test
    {
    protected:
        std::array<uint8_t, 64> bytes{};
        goldsrc::sizebuf_t buffer{};
        goldsrc::cl_enginefunc_t functions{};
        console::ClientCommandBuffer commands;
        static inline console::ClientCommandBuffer* stop_on_command{};
        static inline goldsrc::sizebuf_t* current_buffer{};
        static inline bool blocked{};

        void SetUp() override
        {
            buffer.data = bytes.data();
            buffer.maxsize = static_cast<int>(bytes.size());
            functions.pfnClientCmd = ClientCommand;
            current_buffer = &buffer;
            blocked = false;
            stop_on_command = nullptr;
            commands.Bind(&buffer, &functions);
        }

    private:
        static void Append(std::string_view text)
        {
            if (static_cast<int>(text.size()) + current_buffer->cursize < current_buffer->maxsize)
            {
                std::memcpy(current_buffer->data + current_buffer->cursize, text.data(), text.size());
                current_buffer->cursize += static_cast<int>(text.size());
            }
        }

        static int ClientCommand(const char* text)
        {
            if (!blocked)
            {
                Append(text);
            }
            Append("\n");
            if (stop_on_command)
            {
                stop_on_command->Reset();
            }
            return 1;
        }
    };
} // namespace

TEST_F(ClientCommandBufferTest, RejectsFilteredCommandDespiteSuccessfulClientCallback)
{
    blocked = true;
    EXPECT_FALSE(commands.Queue("connect test.example:27015"));
    blocked = false;
    EXPECT_TRUE(commands.Queue("connect next.example:27015"));
}

TEST_F(ClientCommandBufferTest, RejectsFullBufferWithoutLeavingPartialCommand)
{
    buffer.maxsize = 7;
    EXPECT_FALSE(commands.Queue("status"));
    EXPECT_EQ(buffer.cursize, 0);
    buffer.maxsize = 8;
    EXPECT_TRUE(commands.Queue("status"));
    EXPECT_EQ(std::string_view(reinterpret_cast<char*>(bytes.data()), buffer.cursize), "status\n");
}

TEST_F(ClientCommandBufferTest, AppendsCompleteCommandBehindWait)
{
    std::memcpy(buffer.data, "wait\n", 5);
    buffer.cursize = 5;
    ASSERT_TRUE(commands.Queue("connect test.example:27015"));
    EXPECT_EQ(std::string_view(reinterpret_cast<char*>(bytes.data()), buffer.cursize), "wait\nconnect test.example:27015\n");
}

TEST_F(ClientCommandBufferTest, RejectsPartialCommandAndQuotedSemicolon)
{
    for (std::string_view previous : {"con", "say \"unfinished;"})
    {
        std::memcpy(buffer.data, previous.data(), previous.size());
        buffer.cursize = static_cast<int>(previous.size());
        EXPECT_FALSE(commands.Queue("status"));
        EXPECT_EQ(buffer.cursize, static_cast<int>(previous.size()));
    }
}

TEST_F(ClientCommandBufferTest, AcceptsUnquotedSemicolonAfterWait)
{
    std::memcpy(buffer.data, "wait;", 5);
    buffer.cursize = 5;
    EXPECT_TRUE(commands.Queue("status"));
    EXPECT_EQ(std::string_view(reinterpret_cast<char*>(bytes.data()), buffer.cursize), "wait;status\n");
}

TEST_F(ClientCommandBufferTest, RejectsCommandsOutsideTheGameSession)
{
    console::ClientCommandBuffer session;
    EXPECT_FALSE(session.Queue("status"));
    session.Bind(&buffer, &functions);
    ASSERT_TRUE(session.Queue("status"));
    session.Reset();
    EXPECT_FALSE(session.Queue("status"));
    EXPECT_EQ(buffer.cursize, 7);
}

TEST_F(ClientCommandBufferTest, RejectsCommandWhenTheCallbackStopsTheSession)
{
    stop_on_command = &commands;
    EXPECT_FALSE(commands.Queue("status"));
    EXPECT_EQ(buffer.cursize, 7);
    EXPECT_FALSE(commands.Queue("status"));
    EXPECT_EQ(buffer.cursize, 7);
}
