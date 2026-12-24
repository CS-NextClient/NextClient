#include "RenderCaptureSession.h"

#include <algorithm>
#include <cstring>

namespace render
{
    bool RenderCaptureSession::is_stock_frame() const
    {
        return state_ == State::PendingOff;
    }

    void RenderCaptureSession::Begin(const char* name)
    {
        if (is_pending())
        {
            return;
        }

        const size_t length = std::min(std::strlen(name), sizeof(name_) - 1);
        std::memcpy(name_, name, length);
        name_[length] = '\0';
        state_ = State::PendingOff;
        ++revision_;
    }

    void RenderCaptureSession::Cancel()
    {
        if (state_ == State::Idle)
        {
            return;
        }

        state_ = State::Idle;
        ++revision_;
    }

    void RenderCaptureSession::OnSceneEnd()
    {
        if (state_ == State::Idle)
        {
            return;
        }

        const uint64_t revision = revision_;
        bool pending_off = is_stock_frame();
        std::filesystem::path path;
        const bool captured = backend_.Capture(name_, pending_off ? "_off" : "_on", path);
        if (revision != revision_)
        {
            return;
        }

        if (pending_off && captured)
        {
            state_ = State::PendingOn;
            return;
        }

        Cancel();
        if (captured)
        {
            backend_.ReportCompleted(name_, path);
        }
    }
} // namespace render
