#pragma once

#include <cstdint>
#include <filesystem>

namespace render
{
    class RenderCaptureBackend
    {
    public:
        virtual ~RenderCaptureBackend() = default;
        virtual bool Capture(const char* name, const char* suffix, std::filesystem::path& path) = 0;
        virtual void ReportCompleted(const char* name, const std::filesystem::path& path) = 0;
    };

    class RenderCaptureSession
    {
    private:
        enum class State
        {
            Idle,
            PendingOff,
            PendingOn
        };
        RenderCaptureBackend& backend_;
        State state_ = State::Idle;
        uint64_t revision_{};
        char name_[64]{};

    public:
        explicit RenderCaptureSession(RenderCaptureBackend& backend) :
            backend_(backend)
        {}
        RenderCaptureSession(const RenderCaptureSession&) = delete;
        RenderCaptureSession& operator=(const RenderCaptureSession&) = delete;
        bool is_pending() const
        {
            return state_ != State::Idle;
        }
        bool is_stock_frame() const;
        void Begin(const char* name);
        void Cancel();
        void OnSceneEnd();
    };

    RenderCaptureBackend& GetRenderCaptureBackend();
} // namespace render
