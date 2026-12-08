#pragma once

#include <optional>
#include <string>
#include <string_view>

#include <connect_link/connect_link.h>

namespace next_launcher
{
    class ConnectSession
    {
    private:
        std::optional<std::string> startup_address_;
        bool startup_rejected_{};
        bool frame_ready_{};
        bool submitting_{};

    public:
        explicit ConnectSession(std::optional<std::string> startup_address = {});

        const std::optional<std::string>& get_startup_address() const;
        bool HasStartupFailure() const;
        void SetHostFrameResult(int result);
        bool Receive(std::string_view address, const connect_link::QueueClientCommand& queue, bool engine_ready);
        std::optional<std::string> SubmitStartup(const connect_link::QueueClientCommand& queue, bool engine_ready);

    private:
        bool CanSubmit(bool engine_ready) const;
        bool Submit(std::string_view address, const connect_link::QueueClientCommand& queue);
    };
} // namespace next_launcher
