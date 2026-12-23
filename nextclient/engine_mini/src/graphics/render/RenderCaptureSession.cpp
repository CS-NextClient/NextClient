#include "RenderCaptureSession.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace render
{
    bool RenderCaptureSession::is_stock_frame() const
    {
        return state_ == State::PendingOff;
    }

    void RenderCaptureSession::Begin(const char* name, goldsrc::cvar_t* materials)
    {
        if (is_pending())
        {
            return;
        }

        const size_t length = std::min(std::strlen(name), sizeof(name_) - 1);
        std::memcpy(name_, name, length);
        name_[length] = '\0';
        studio_materials_ = materials;
        saved_studio_materials_ = materials != nullptr ? materials->string : "";
        state_ = State::PendingOff;
        ++revision_;

        if (materials != nullptr)
        {
            backend_.SetCvar(materials, "0");
        }
    }

    void RenderCaptureSession::Cancel()
    {
        if (state_ == State::Idle)
        {
            return;
        }

        state_ = State::Idle;
        ++revision_;
        restoring_ = true;
        goldsrc::cvar_t* materials = std::exchange(studio_materials_, nullptr);
        const std::string saved_materials = std::move(saved_studio_materials_);
        if (materials != nullptr)
        {
            backend_.SetCvar(materials, saved_materials.c_str());
        }
        restoring_ = false;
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
