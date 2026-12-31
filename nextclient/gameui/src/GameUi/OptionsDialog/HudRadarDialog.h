#pragma once

#include <vgui_controls/Frame.h>
#include <vgui_controls/PHandle.h>

#include "GameUi/SettingsShare.h"
#include "CvarToggleCheckButton.h"
#include "CvarSlider.h"

class COptionsSubGame;

namespace vgui2
{
    class ComboBox;
    class TextEntry;
    class Button;
} // namespace vgui2

class CHudRadarDialog : public vgui2::Frame
{
    DECLARE_CLASS_SIMPLE(CHudRadarDialog, vgui2::Frame);

public:
    // Array bounds must precede the fields that use them.
    static constexpr int kCheckCount = 9;

private:
    vgui2::ComboBox* m_pMode;
    vgui2::ComboBox* m_pMapMode;

    CCvarSlider* m_pRadarScale;
    CCvarSlider* m_pMapScale;
    CCvarSlider* m_pOpacity;
    CCvarSlider* m_pNameSize;
    vgui2::TextEntry* m_pRadarScaleText;
    vgui2::TextEntry* m_pMapScaleText;
    vgui2::TextEntry* m_pOpacityText;
    vgui2::TextEntry* m_pNameSizeText;

    CCvarToggleCheckButton* m_pChecks[kCheckCount];

    vgui2::Button* m_pApplyButton;

    vgui2::DHANDLE<COptionsSubGame> game_page_;
    settings_share::RadarPreview preview_;
    settings_code::Values baseline_{};
    settings_code::Values displayed_{};
    bool defaults_requested_{};
    bool m_bLiveApply{};

public:
    CHudRadarDialog(vgui2::Panel* parent, COptionsSubGame& page);

    void Activate() override;
    void OnClose() override;
    void OnCommand(const char* command) override;
    void OnKeyCodeTyped(vgui2::KeyCode code) override;

    MESSAGE_FUNC_PTR(OnControlModified, "ControlModified", panel);
    MESSAGE_FUNC_PTR(OnCheckButtonChecked, "CheckButtonChecked", panel);
    MESSAGE_FUNC_PTR(OnTextChanged, "TextChanged", panel);

private:
    void LoadValues(const settings_code::Values& values);
    void SyncCvarControls(const settings_code::Values& values);
    settings_code::Values ReadControls() const;
    void ApplyValues(bool commit);
    void ResetToDefaults();
    void UpdateTexts();
    void MarkModified();
    void UpdateEnabledStates();
    void SetControlsSilent(bool silent);
    CCvarToggleCheckButton* FindCheck(const char* cvar) const;
    void ShowCloseConfirm();
};
