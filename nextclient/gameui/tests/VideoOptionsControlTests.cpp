#include <gtest/gtest.h>

#include "GameUi/OptionsDialog.h"
#include "GameUi/OptionsDialog/DisplayModeComboBox.h"

namespace
{
    class DisplayModeComboBoxTest : public testing::Test
    {
    protected:
        video_options::DisplayModeComboBox display_mode{nullptr};
        vgui2::ComboBox& field = display_mode;

        void ToggleMenu()
        {
            vgui2::input()->alt = true;
            field.OnKeyCodeTyped(vgui2::KEY_DOWN);
            vgui2::input()->alt = false;
        }

        void ExpectSelection(int row)
        {
            EXPECT_EQ(field.caption_row, row);
            EXPECT_EQ(field.GetRowByItemId(field.GetActiveItem()), row);
        }
    };
} // namespace

TEST_F(DisplayModeComboBoxTest, ClosedListKeepsCaptionAndActiveModeTogether)
{
    field.OnKeyCodeTyped(vgui2::KEY_DOWN);
    ExpectSelection(1);
    field.OnKeyCodeTyped(vgui2::KEY_END);
    ExpectSelection(2);
    field.OnKeyCodeTyped(vgui2::KEY_PAGEUP);
    ExpectSelection(0);
}

TEST_F(DisplayModeComboBoxTest, ClosedArrowsSkipDisabledBorderlessBothWays)
{
    field.menu.enabled[1] = false;
    field.OnKeyCodeTyped(vgui2::KEY_DOWN);
    ExpectSelection(2);
    field.OnKeyCodeTyped(vgui2::KEY_UP);
    ExpectSelection(0);
}

TEST_F(DisplayModeComboBoxTest, EscapeKeepsTheChoiceMadeBeforeOpening)
{
    field.OnKeyCodeTyped(vgui2::KEY_END);
    for (bool focus_on_menu : {false, true})
    {
        ToggleMenu();
        ASSERT_TRUE(field.IsDropdownVisible());
        EXPECT_EQ(field.menu.mode, vgui2::Menu::HOT_KEY_MODE);

        if (focus_on_menu)
        {
            field.menu.OnKeyCodeTyped(vgui2::KEY_UP);
            ASSERT_EQ(field.menu.highlight, 1);
            field.menu.OnKeyCodeTyped(vgui2::KEY_ESCAPE);
        }
        else
        {
            field.OnKeyCodeTyped(vgui2::KEY_UP);
            ASSERT_EQ(field.menu.highlight, 1);
            field.OnKeyCodeTyped(vgui2::KEY_ESCAPE);
        }

        field.DispatchSelection();
        EXPECT_FALSE(field.IsDropdownVisible());
        ExpectSelection(2);
    }

    field.OnKeyCodeTyped(vgui2::KEY_UP);
    ExpectSelection(1);
}

TEST_F(DisplayModeComboBoxTest, OpenListOnlyConfirmsEnabledItems)
{
    field.menu.enabled[1] = false;
    ToggleMenu();
    field.OnKeyCodeTyped(vgui2::KEY_DOWN);
    ASSERT_EQ(field.menu.highlight, 1);
    field.OnKeyCodeTyped(vgui2::KEY_ENTER);
    field.menu.ActivateItem(1);
    field.DispatchSelection();
    ExpectSelection(0);
    ASSERT_TRUE(field.IsDropdownVisible());

    field.OnKeyCodeTyped(vgui2::KEY_DOWN);
    ExpectSelection(0);
    field.OnKeyCodeTyped(vgui2::KEY_ENTER);
    field.DispatchSelection();
    ExpectSelection(2);
    EXPECT_FALSE(field.IsDropdownVisible());
}

TEST(VideoOptionsDialogTest, FailedSaveBlocksOkAndApplyAndAllowsRetry)
{
    for (const char* command : {"OK", "Apply"})
    {
        SCOPED_TRACE(command);
        COptionsDialog dialog;
        dialog.OnCommand(command);

        EXPECT_EQ(dialog.page.attempts, 1);
        EXPECT_EQ(dialog.errors, 1);
        EXPECT_TRUE(dialog.apply_enabled);
        EXPECT_TRUE(dialog.forwarded_commands.empty());

        dialog.page.writable = true;
        dialog.OnCommand(command);

        EXPECT_EQ(dialog.page.attempts, 2);
        EXPECT_EQ(dialog.errors, 1);
        ASSERT_EQ(dialog.forwarded_commands.size(), 1u);
        EXPECT_EQ(dialog.forwarded_commands.front(), command);
    }
}

TEST(VideoOptionsDialogTest, CancelBypassesTheSave)
{
    COptionsDialog dialog;
    dialog.OnCommand("Cancel");

    EXPECT_EQ(dialog.page.attempts, 0);
    EXPECT_EQ(dialog.errors, 0);
    ASSERT_EQ(dialog.forwarded_commands.size(), 1u);
    EXPECT_EQ(dialog.forwarded_commands.front(), "Cancel");
}
