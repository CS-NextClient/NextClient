//========= Copyright ?1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose:
//
// $NoKeywords: $
//=============================================================================

#ifndef CREATEMULTIPLAYERGAMEDIALOG_H
#define CREATEMULTIPLAYERGAMEDIALOG_H
#ifdef _WIN32
#pragma once
#endif

#include <vgui_controls/PropertyDialog.h>

class CCreateMultiplayerGameServerPage;
class CCreateMultiplayerGameGameplayPage;
class CCreateMultiplayerGameBotPage;

//-----------------------------------------------------------------------------
// Purpose: dialog for launching a listenserver
//-----------------------------------------------------------------------------
class CCreateMultiplayerGameDialog : public vgui2::PropertyDialog
{
    DECLARE_CLASS_SIMPLE(CCreateMultiplayerGameDialog, vgui2::PropertyDialog);

public:
    CCreateMultiplayerGameDialog(vgui2::Panel *parent);
    ~CCreateMultiplayerGameDialog();

    void Activate() override;
    void OnThink() override;
    void OnKeyCodeTyped(vgui2::KeyCode code) override;
    void OnMousePressed(vgui2::MouseCode code) override;

    void ApplyMultiplayerGameSettings();

protected:
    virtual bool OnOK(bool applyOnly);
    virtual void OnClose();
    virtual void SetTitle(const char *title, bool surfaceTitle);

private:
    CCreateMultiplayerGameServerPage *m_pServerPage;
    CCreateMultiplayerGameGameplayPage *m_pGameplayPage;
    CCreateMultiplayerGameBotPage *m_pBotPage;

    bool m_bBotsEnabled;

    // for loading/saving game config
    KeyValues *m_pBotSavedData;

    vgui2::Menu* map_search_menu_{};
    int map_prefix_search_item_id_{};
    bool open_map_search_menu_{};

    void ShowMapSearchMenu(bool at_cursor);
    MESSAGE_FUNC(OnToggleMapPrefixSearch, "ToggleMapPrefixSearch");
};


#endif // CREATEMULTIPLAYERGAMEDIALOG_H
