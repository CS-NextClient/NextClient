#include "console/ClientCommandBuffer.h"

#include <cstring>
#include <string>
#include <string_view>

#include <goldsrc/client_api.h>
#include <goldsrc/engine/net.h>

namespace
{
    bool EndsAtCommandBoundary(std::string_view text)
    {
        if (text.empty() || text.back() == '\n')
        {
            return true;
        }

        if (text.back() != ';')
        {
            return false;
        }

        bool quoted = false;
        for (auto it = text.rbegin(); it != text.rend() && *it != '\n'; ++it)
        {
            if (*it == '"')
            {
                quoted = !quoted;
            }
        }

        return !quoted;
    }
} // namespace

namespace console
{
    void ClientCommandBuffer::Bind(const goldsrc::sizebuf_t* buffer, const goldsrc::cl_enginefunc_t* functions)
    {
        buffer_ = buffer;
        functions_ = functions;
    }

    void ClientCommandBuffer::Reset()
    {
        buffer_ = nullptr;
        functions_ = nullptr;
    }

    bool ClientCommandBuffer::Queue(const char* command)
    {
        if (!buffer_ || !buffer_->data || !functions_ || !functions_->pfnClientCmd || !command || !*command ||
            std::strpbrk(command, "\r\n;"))
        {
            return false;
        }

        const uint8_t* data = buffer_->data;
        int start = buffer_->cursize;
        int available = buffer_->maxsize - start;
        std::string line(command);
        line += '\n';
        if (available <= 0 || line.size() >= static_cast<size_t>(available) ||
            !EndsAtCommandBoundary(std::string_view(reinterpret_cast<const char*>(data), start)))
        {
            return false;
        }

        // GoldSrc reports success even if the command is filtered or the write overflows.
        functions_->pfnClientCmd(command);
        return buffer_ && buffer_->data == data && buffer_->cursize >= start + static_cast<int>(line.size()) &&
               std::memcmp(data + start, line.data(), line.size()) == 0;
    }
} // namespace console
