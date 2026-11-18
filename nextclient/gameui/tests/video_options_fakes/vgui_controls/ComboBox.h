#pragma once

#include <array>
#include <utility>

#include <vgui/IInputInternal.h>

namespace video_options_test
{
    struct Menu
    {
        enum TypeAheadMode
        {
            COMPAT_MODE,
            HOT_KEY_MODE
        };

        TypeAheadMode mode = COMPAT_MODE;
        std::array<bool, 3> enabled{true, true, true};
        int active{};
        int highlight = -1;
        int pending_caption = -1;
        bool visible{};

        void SetTypeAheadMode(TypeAheadMode value)
        {
            mode = value;
        }

        int GetCurrentlyHighlightedItem() const
        {
            return highlight;
        }

        void SetCurrentlyHighlightedItem(int id)
        {
            highlight = id;
            SilentActivateItem(id);
        }

        void SilentActivateItem(int id)
        {
            if (id >= 0 && enabled.at(id))
            {
                active = id;
            }
        }

        void ActivateItem(int id)
        {
            if (id >= 0 && enabled.at(id))
            {
                active = id;
                pending_caption = id;
            }
        }

        void OnKeyCodeTyped(vgui2::KeyCode code)
        {
            switch (code)
            {
                case vgui2::KEY_UP:
                    highlight = (highlight + 2) % 3;
                    break;
                case vgui2::KEY_DOWN:
                    highlight = (highlight + 1) % 3;
                    break;
                case vgui2::KEY_HOME:
                case vgui2::KEY_PAGEUP:
                    highlight = 0;
                    break;
                case vgui2::KEY_END:
                case vgui2::KEY_PAGEDOWN:
                    highlight = 2;
                    break;
                case vgui2::KEY_ENTER:
                    ActivateItem(highlight);
                    break;
                case vgui2::KEY_ESCAPE:
                    visible = false;
                    highlight = -1;
                    break;
                default:
                    break;
            }
        }
    };

    struct ComboBox
    {
        Menu menu;
        int caption_row{};

        ComboBox(void*, const char*, int, bool) {}

        virtual void OnKeyCodeTyped(vgui2::KeyCode code)
        {
            if (input()->alt && (code == vgui2::KEY_UP || code == vgui2::KEY_DOWN))
            {
                menu.SetCurrentlyHighlightedItem(menu.active);
                menu.visible = !menu.visible;
                return;
            }

            int previous = menu.highlight;
            menu.OnKeyCodeTyped(code);
            if (menu.highlight >= 0 && menu.highlight != previous)
            {
                SelectMenuItem(menu.highlight);
            }
        }

        Menu* GetMenu()
        {
            return &menu;
        }

        int GetActiveItem() const
        {
            return menu.active;
        }

        int GetRowByItemId(int id) const
        {
            return id;
        }

        bool IsDropdownVisible() const
        {
            return menu.visible;
        }

        void HideMenu()
        {
            if (menu.visible)
            {
                menu.highlight = -1;
                menu.visible = false;
            }
        }

        void SelectMenuItem(int row)
        {
            caption_row = row;
            HideMenu();
        }

        void DispatchSelection()
        {
            if (menu.pending_caption >= 0)
            {
                SelectMenuItem(std::exchange(menu.pending_caption, -1));
            }
        }
    };
} // namespace video_options_test

namespace vgui2
{
    struct Panel;
    using Menu = video_options_test::Menu;
    using ComboBox = video_options_test::ComboBox;
} // namespace vgui2
