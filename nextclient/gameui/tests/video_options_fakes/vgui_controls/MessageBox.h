#pragma once

#include "GameUi/OptionsDialog.h"

namespace video_options_test
{
    class MessageBox
    {
    private:
        OptionsDialog* dialog_;

    public:
        MessageBox(const char*, const char*, OptionsDialog* parent) :
            dialog_(parent)
        {}

        void DoModal()
        {
            ++dialog_->errors;
            delete this;
        }
    };
} // namespace video_options_test

namespace vgui2
{
    using MessageBox = video_options_test::MessageBox;
}
