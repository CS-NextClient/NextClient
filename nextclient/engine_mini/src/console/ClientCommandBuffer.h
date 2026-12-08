#pragma once

#include <goldsrc/fwd.h>

namespace console
{
    class ClientCommandBuffer
    {
    private:
        const goldsrc::sizebuf_t* buffer_{};
        const goldsrc::cl_enginefunc_t* functions_{};

    public:
        void Bind(const goldsrc::sizebuf_t* buffer, const goldsrc::cl_enginefunc_t* functions);
        void Reset();
        bool Queue(const char* command);
    };
} // namespace console
