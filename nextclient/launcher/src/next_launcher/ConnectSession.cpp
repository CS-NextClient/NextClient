#include "ConnectSession.h"

#include <utility>

#include <goldsrc/engine/EngineDllState.h>
#include <ncl_utils/scope_exit.h>

namespace next_launcher
{
    ConnectSession::ConnectSession(std::optional<std::string> startup_address) :
        startup_address_(std::move(startup_address))
    {}

    const std::optional<std::string>& ConnectSession::get_startup_address() const
    {
        return startup_address_;
    }

    bool ConnectSession::HasStartupFailure() const
    {
        return startup_address_.has_value() || startup_rejected_;
    }

    void ConnectSession::SetHostFrameResult(int result)
    {
        auto state = static_cast<goldsrc::EngineDllState>(result);
        frame_ready_ = state == goldsrc::EngineDllState::Active || state == goldsrc::EngineDllState::Paused;
    }

    bool ConnectSession::CanSubmit(bool engine_ready) const
    {
        return engine_ready && frame_ready_ && !submitting_;
    }

    bool ConnectSession::Submit(std::string_view address, const connect_link::QueueClientCommand& queue)
    {
        submitting_ = true;
        auto reset = ncl_utils::MakeScopeExit([this] { submitting_ = false; });
        return connect_link::QueueConnect(address, queue);
    }

    bool ConnectSession::Receive(std::string_view address, const connect_link::QueueClientCommand& queue, bool engine_ready)
    {
        return CanSubmit(engine_ready) && Submit(address, queue);
    }

    std::optional<std::string> ConnectSession::SubmitStartup(const connect_link::QueueClientCommand& queue, bool engine_ready)
    {
        if (!startup_address_ || !CanSubmit(engine_ready))
        {
            return std::nullopt;
        }

        auto address = std::exchange(startup_address_, std::nullopt);
        startup_rejected_ = !Submit(*address, queue);
        if (startup_rejected_)
        {
            return address;
        }

        return std::nullopt;
    }
} // namespace next_launcher
