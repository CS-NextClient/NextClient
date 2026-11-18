#pragma once

#include <vgui/IInputInternal.h>
#include <vgui_controls/ComboBox.h>

namespace video_options
{
    class DisplayModeComboBox final : public vgui2::ComboBox
    {
    public:
        explicit DisplayModeComboBox(vgui2::Panel* parent) :
            ComboBox(parent, "DisplayMode", 3, false)
        {
            // VGUI's type-ahead activates a match before the user confirms it.
            GetMenu()->SetTypeAheadMode(vgui2::Menu::HOT_KEY_MODE);
        }

    private:
        void OnKeyCodeTyped(vgui2::KeyCode code) override
        {
            vgui2::Menu* menu = GetMenu();
            if (IsDropdownVisible() && code == vgui2::KEY_ESCAPE)
            {
                HideMenu();
                return;
            }

            bool arrow = code == vgui2::KEY_UP || code == vgui2::KEY_DOWN;
            bool navigate =
                arrow || code == vgui2::KEY_HOME || code == vgui2::KEY_END || code == vgui2::KEY_PAGEUP || code == vgui2::KEY_PAGEDOWN;
            if (!navigate || vgui2::input()->IsKeyDown(vgui2::KEY_LALT) || vgui2::input()->IsKeyDown(vgui2::KEY_RALT))
            {
                ComboBox::OnKeyCodeTyped(code);
                return;
            }

            if (IsDropdownVisible())
            {
                menu->OnKeyCodeTyped(code);
                return;
            }

            menu->SetCurrentlyHighlightedItem(GetActiveItem());
            menu->OnKeyCodeTyped(code);
            int item = menu->GetCurrentlyHighlightedItem();
            menu->SilentActivateItem(item);
            if (arrow && GetActiveItem() != item)
            {
                // Only the middle (borderless) mode can be disabled.
                menu->OnKeyCodeTyped(code);
                menu->SilentActivateItem(menu->GetCurrentlyHighlightedItem());
            }

            SelectMenuItem(GetRowByItemId(GetActiveItem()));
        }
    };
} // namespace video_options
