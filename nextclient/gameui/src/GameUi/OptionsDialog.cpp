#include "OptionsDialog.h"

#include <algorithm>
#include <utility>

#include <vgui/IInputInternal.h>
#include <GameUi.h>
#include <nitro_utils/config/FileConfigProvider.h>

#include "vgui_controls/Button.h"
#include "vgui_controls/CheckButton.h"
#include "vgui_controls/PropertySheet.h"
#include "vgui_controls/Label.h"
#include "vgui_controls/QueryBox.h"

#include "vgui/ILocalize.h"
#include "vgui/ISurfaceNext.h"
#include "vgui/ISystem.h"
#include "vgui/IVGui.h"

#include "OptionsSubMultiplayer.h"
#include "OptionsSubGame.h"
#include "OptionsSubKeyboard.h"
#include "OptionsSubMouse.h"
#include "OptionsSubAudio.h"
#include "OptionsSubVoice.h"
#include "OptionsSubVideo.h"
#include "OptionsSubMiscellaneous.h"

#include "ModInfo.h"

#include "KeyValues.h"

#undef PostMessage

namespace
{
    constexpr int kOptionsDimAlpha = 96;
} // namespace

COptionsDialog::COptionsDialog(vgui2::Panel* parent) :
    PropertyDialog(parent, "OptionsDialog")
{
    SetBounds(0, 0, 599, 466);
    SetSizeable(false);
    SetPostChildPaintEnabled(true);
    SetTitle("#GameUI_Options", true);

    m_pOptionsSubMultiplayer = NULL;
    m_pOptionsSubGame = NULL;
    m_pOptionsSubKeyboard = NULL;
    m_pOptionsSubMouse = NULL;
    m_pOptionsSubAudio = NULL;
    m_pOptionsSubVideo = NULL;
    m_pOptionsSubVoice = NULL;
    m_pOptionsSubMiscellaneous = NULL;

    if ((ModInfo().IsMultiplayerOnly() && !ModInfo().IsSinglePlayerOnly()) || (!ModInfo().IsMultiplayerOnly() && !ModInfo().IsSinglePlayerOnly()))
        m_pOptionsSubMultiplayer = new COptionsSubMultiplayer(this);

    m_pOptionsSubGame = new COptionsSubGame(this);
    m_pOptionsSubKeyboard = new COptionsSubKeyboard(this);
    m_pOptionsSubMouse = new COptionsSubMouse(this);
    m_pOptionsSubAudio = new COptionsSubAudio(this);
    std::shared_ptr<nitro_utils::FileConfigProvider> video_config =
        std::make_shared<nitro_utils::FileConfigProvider>("user_game_config.ini");
    m_pOptionsSubVideo = new COptionsSubVideo(this, std::move(video_config));

    if (!ModInfo().IsSinglePlayerOnly())
    {
        m_pOptionsSubVoice = new COptionsSubVoice(this);
    }

    m_pOptionsSubMiscellaneous = new OptionsSubMiscellaneous(this);

    AddPage(m_pOptionsSubMultiplayer, "#GameUI_Multiplayer");
    AddPage(m_pOptionsSubGame, "#GameUI_Game");
    AddPage(m_pOptionsSubKeyboard, "#GameUI_Keyboard");
    AddPage(m_pOptionsSubMouse, "#GameUI_Mouse");
    AddPage(m_pOptionsSubAudio, "#GameUI_Audio");
    AddPage(m_pOptionsSubVideo, "#GameUI_Video");
    AddPage(m_pOptionsSubVoice, "#GameUI_Voice");
    AddPage(m_pOptionsSubMiscellaneous, "#GameUI_Miscellaneous");

    m_tabNames.Insert("multiplayer", m_pOptionsSubMultiplayer);
    m_tabNames.Insert("game", m_pOptionsSubGame);
    m_tabNames.Insert("keyboard", m_pOptionsSubKeyboard);
    m_tabNames.Insert("mouse", m_pOptionsSubMouse);
    m_tabNames.Insert("audio", m_pOptionsSubAudio);
    m_tabNames.Insert("video", m_pOptionsSubVideo);
    m_tabNames.Insert("voice", m_pOptionsSubVoice);
    m_tabNames.Insert("miscellaneous", m_pOptionsSubMiscellaneous);

    SetApplyButtonVisible(true);
    GetPropertySheet()->SetTabWidth(84);
}

COptionsDialog::~COptionsDialog(void)
{
}

void COptionsDialog::OnKeyCodeTyped(vgui2::KeyCode code)
{
    if (!GameUI().IsInLevel() && code == vgui2::KEY_ESCAPE)
    {
        Close();
    }
    else
    {
        BaseClass::OnKeyCodeTyped(code);
    }
}

void COptionsDialog::Activate(void)
{
    bool was_open = IsVisible() && IsEnabled();

    BaseClass::Activate();

    if (!was_open)
    {
        if (m_pOptionsSubMultiplayer)
        {
            if (GetActivePage() != m_pOptionsSubMultiplayer)
                GetPropertySheet()->SetActivePage(m_pOptionsSubMultiplayer);
        }
        else
        {
            if (GetActivePage() != m_pOptionsSubKeyboard)
                GetPropertySheet()->SetActivePage(m_pOptionsSubKeyboard);
        }
        ResetAllData();
        EnableApplyButton(false);
    }
}

void COptionsDialog::OpenTab(const char* tabName) {
    int index = m_tabNames.Find(tabName);
    
    if(index != m_tabNames.InvalidIndex())
    {
        auto page = m_tabNames[index];
        if (GetActivePage() != page)
            GetPropertySheet()->SetActivePage(page);
    }
}

void COptionsDialog::OpenCrosshairSettings()
{
    OpenTab("game");

    if (m_pOptionsSubGame)
        m_pOptionsSubGame->ShowCrosshairTab();
}

void COptionsDialog::OpenRadarSettings()
{
    GameUI().OpenHudRadarDialog(*m_pOptionsSubGame);
}

void COptionsDialog::PositionSubDialog(vgui2::Panel& dialog)
{
    int x, y, wide, tall;
    GetBounds(x, y, wide, tall);

    int left, top, workspace_wide, workspace_tall;
    vgui2::surface()->GetWorkspaceBounds(left, top, workspace_wide, workspace_tall);

    int dialog_wide, dialog_tall;
    dialog.GetSize(dialog_wide, dialog_tall);
    int target_x = x + (wide - dialog_wide) / 2;
    int target_y = y + (tall - dialog_tall) / 2;

    dialog.SetPos(
        std::clamp(target_x, left, left + std::max(0, workspace_wide - dialog_wide)),
        std::clamp(target_y, top, top + std::max(0, workspace_tall - dialog_tall))
    );
    active_subdialog_ = &dialog;
}

void COptionsDialog::PostChildPaint()
{
    BaseClass::PostChildPaint();

    // A closing popup can stay visible during its fade after releasing modal input.
    vgui2::Panel* dialog = active_subdialog_.Get();
    if (!dialog || !dialog->IsVisible() || vgui2::input()->GetAppModalSurface() != dialog->GetVPanel() || GameUI().IsInLevel())
    {
        return;
    }

    vgui2::surface()->DrawSetColor(0, 0, 0, kOptionsDimAlpha);
    vgui2::surface()->DrawFilledRect(0, 0, GetWide(), GetTall());
}

void COptionsDialog::OnClose(void)
{
    SetEnabled(false);
    m_pOptionsSubGame->CloseColorPicker();
    BaseClass::OnClose();
}

void COptionsDialog::OnGameUIHidden(void)
{
    m_pOptionsSubGame->CloseColorPicker();
    for (int i = 0; i < GetChildCount(); i++)
    {
        Panel *pChild = GetChild(i);

        if (pChild)
            PostMessage(pChild, new KeyValues("GameUIHidden"));
    }
}
