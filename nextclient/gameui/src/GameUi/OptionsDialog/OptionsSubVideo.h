//========= Copyright ?1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#ifndef OPTIONS_SUB_VIDEO_H
#define OPTIONS_SUB_VIDEO_H
#ifdef _WIN32
#pragma once
#endif

#include <memory>

#include <vgui_controls/Panel.h>
#include <vgui_controls/ComboBox.h>
#include <vgui_controls/PropertyPage.h>
#include <nitro_utils/config/FileConfigProvider.h>
#include "GameUi/OptionsDialog/VideoSettings.h"
#include "VideoAdvancedDialog.h"
#include "IGameUIFuncs.h"

namespace vgui2
{
    class CheckButton;
    class ComboBox;
}

namespace render
{
    class ShaderRendererInterface;
} // namespace render
class CCvarSlider;
class CCvarToggleCheckButton;

//-----------------------------------------------------------------------------
// Purpose: Video Details, Part of OptionsDialog
//-----------------------------------------------------------------------------
class COptionsSubVideo : public vgui2::PropertyPage
{
    DECLARE_CLASS_SIMPLE( COptionsSubVideo, vgui2::PropertyPage );

private:
    std::shared_ptr<nitro_utils::FileConfigProvider> m_pUserConfig;
    render::ShaderRendererInterface* m_Renderer;

    video_options::VideoSettings m_SavedSettings;
    video_options::VideoSettings m_CurrentSettings;

    // These message registrations contribute fields before the control pointers.
    MESSAGE_FUNC( OnDataChanged, "ControlModified" );
    MESSAGE_FUNC_PARAMS( OnButtonChecked, "CheckButtonChecked", panel);
    MESSAGE_FUNC_PTR_CHARPTR( OnTextChanged, "TextChanged", panel, text );

    vgui2::ComboBox *m_pMode;
    vgui2::ComboBox *m_pRenderer;
    vgui2::ComboBox *m_pColorDepth;
    vgui2::ComboBox* m_pDisplayMode{};
    vgui2::ComboBox *m_pAspectRatio;
    vgui2::ComboBox* m_pMsaa{};
    CCvarToggleCheckButton *m_pDetailTextures;
    CCvarToggleCheckButton *m_pVsync;
    CCvarToggleCheckButton* m_pShaderRenderer{};
    CCvarToggleCheckButton* m_pWorldChrome{};
    vgui2::CheckButton *m_pHDModels;
    vgui2::CheckButton *m_pAddonsFolder;
    vgui2::CheckButton *m_pLowVideoDetail;
    vgui2::CheckButton *m_pDisableMultitexture;
    vgui2::CheckButton *m_pStretchAspect;

    CCvarSlider		*m_pBrightnessSlider;
    CCvarSlider		*m_pGammaSlider;

    char            m_pszRenderName[32];
    char            m_pszAspectName[2][32];

    int             m_iStartResolution;
    bool			m_bStartWidescreen;
    bool m_bRestartRequired{};

    vgui2::DHANDLE<CVideoAdvancedDialog> m_hVideoAdvancedDialog;

public:
    COptionsSubVideo(vgui2::Panel* parent, std::shared_ptr<nitro_utils::FileConfigProvider> config, render::ShaderRendererInterface* renderer);
    ~COptionsSubVideo();

    virtual void OnResetData();
    virtual void OnApplyChanges();
    virtual void OnCommand(const char *command);
    void OnPageShow() override;
    void OnThink() override;
    bool SavePendingSettings();

private:
    void		GetVidSettings();
    void		RevertVidSettings();
    void ApplyVidSettings();

    void        SetCurrentResolutionComboItem();
    void UpdateShaderRenderingAvailability();
    void ReadDisplayModeControls();
    void ResetDisplayModeControls();
    void UpdateMsaaAvailability();
    void ResetMsaaSelection();

    void		PrepareResolutionList( void );
};



#endif // OPTIONS_SUB_VIDEO_H
