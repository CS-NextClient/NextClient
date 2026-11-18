#include "GameUi/OptionsDialog.h"

#include <tier1/strtools.h>
#include <vgui_controls/MessageBox.h>

#include "GameUi/OptionsDialog/OptionsSubVideo.h"

void COptionsDialog::OnCommand(const char* command)
{
    bool applying = V_stricmp(command, "OK") == 0 || V_stricmp(command, "Apply") == 0;
    if (applying && !m_pOptionsSubVideo->SavePendingSettings())
    {
        EnableApplyButton(true);

        vgui2::MessageBox* error = new vgui2::MessageBox("#GameUI_Video", "#GameUI_VideoSettingsSaveError", this);
        error->DoModal();
        return;
    }

    BaseClass::OnCommand(command);
}
