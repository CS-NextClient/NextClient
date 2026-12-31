#pragma once

#include <vgui_controls/PHandle.h>

#include "vgui_controls/PropertyDialog.h"
#include "vgui_controls/KeyRepeat.h"
#include "utldict.h"

class COptionsDialog : public vgui2::PropertyDialog
{
    DECLARE_CLASS_SIMPLE(COptionsDialog, vgui2::PropertyDialog);

    CUtlDict<vgui2::PropertyPage*> m_tabNames;

public:
    // Keep the VGUI registration field between the tab map and the page pointers to preserve the panel layout.
    MESSAGE_FUNC(OnGameUIHidden, "GameUIHidden");

private:
    class COptionsSubMultiplayer *m_pOptionsSubMultiplayer;
    class COptionsSubGame *m_pOptionsSubGame;
    class COptionsSubKeyboard *m_pOptionsSubKeyboard;
    class COptionsSubMouse *m_pOptionsSubMouse;
    class COptionsSubAudio *m_pOptionsSubAudio;
    class COptionsSubVideo *m_pOptionsSubVideo;
    class COptionsSubVoice *m_pOptionsSubVoice;
    class OptionsSubMiscellaneous *m_pOptionsSubMiscellaneous;
    vgui2::PHandle active_subdialog_;

public:
    explicit COptionsDialog(vgui2::Panel* parent);
    ~COptionsDialog(void);

    void OnCommand(const char* command) override;
    void OnKeyCodeTyped(vgui2::KeyCode code) override;
    void OpenTab(const char* tabName);
    void OpenCrosshairSettings();
    void OpenRadarSettings();
    void PositionSubDialog(vgui2::Panel &dialog);
    void Activate(void);
    void OnClose(void);

protected:
    void PostChildPaint() override;
};