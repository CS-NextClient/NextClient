#include "GameUi.h"
//#include "BaseUI.h"
#include "OptionsSubVideo.h"
#include "GameUi/OptionsDialog/DisplayModeComboBox.h"
#include "CvarSlider.h"
#include "CvarToggleCheckButton.h"
#include "IGameUIFuncs.h"
//#include "modes.h"
#include "ModInfo.h"
#include "KeyToggleCheckButton.h"

#include <utility>
#include <SDL_video.h>
#include <vgui_controls/MenuItem.h>
#include <vgui_controls/Tooltip.h>
#include <vgui_controls/CheckButton.h>
#include <vgui_controls/ComboBox.h>
#include <KeyValues.h>
#include <vgui/ILocalize.h>
#include <goldsrc/client_api.h>
#include <next_engine_mini/ShaderRendererInterface.h>
#include <next_engine_mini/render_cvars.h>
#include <tier1/strtools.h>
// memdbgon must be the last include file in a .cpp file!!!
#include <tier0/memdbgon.h>

#pragma warning(disable: 4101)

namespace
{
    constexpr cvars::CvarDefinition kStudioShaderDef = render::FindCvar("r_studio_shader");
    static_assert(kStudioShaderDef.name != nullptr);

    constexpr cvars::CvarDefinition kWorldChromeDef = render::FindCvar("r_viewmodel_chrome_world");
    static_assert(kWorldChromeDef.name != nullptr);

    bool CheckBorderlessScalingSupport()
    {
        return (SDL_GL_ExtensionSupported("GL_ARB_texture_rectangle") || SDL_GL_ExtensionSupported("GL_NV_texture_rectangle")) &&
               SDL_GL_GetProcAddress("glGenFramebuffersEXT") && SDL_GL_GetProcAddress("glBindFramebufferEXT") &&
               SDL_GL_GetProcAddress("glBlitFramebufferEXT");
    }
} // namespace

inline bool IsWideScreen ( int width, int height )
{
    // 16:9 or 16:10 is widescreen :)
    if ( (width * 9) == ( height * 16.0f ) || (width * 5.0) == ( height * 8.0 ))
        return true;

    return false;
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
COptionsSubVideo::COptionsSubVideo(
    vgui2::Panel* parent,
    std::shared_ptr<nitro_utils::FileConfigProvider> config,
    render::ShaderRendererInterface* renderer
) :
    PropertyPage(parent, NULL),
    m_pUserConfig(std::move(config)),
    m_Renderer(renderer)
{
    m_pBrightnessSlider = new CCvarSlider( this, "Brightness", "#GameUI_Brightness",
                                           0.0f, 2.0f, "brightness" );

    m_pGammaSlider = new CCvarSlider( this, "Gamma", "#GameUI_Gamma",
                                      1.0f, 3.0f, "gamma" );

    GetVidSettings();

    m_pMode = new vgui2::ComboBox(this, "Resolution", 6, false);

    m_pAspectRatio = new vgui2::ComboBox( this, "AspectRatio", 2, false );

    m_pDetailTextures = new CCvarToggleCheckButton( this, "DetailTextures", "#GameUI_DetailTextures", "r_detailtextures" );
    m_pDetailTextures->SetVisible(false);

    m_pVsync = new CCvarToggleCheckButton( this, "VSync", "#GameUI_VSync", "gl_vsync" );
    m_pVsync->SetVisible(true);

    m_pShaderRenderer = new CCvarToggleCheckButton(this, "ShaderRendering", "#GameUI_ShaderRendering", kStudioShaderDef.name);
    m_pShaderRenderer->SetDefaultValue(V_atof(kStudioShaderDef.default_value) != 0.0f);
    m_pShaderRenderer->AddActionSignalTarget(this);

    m_pWorldChrome = new CCvarToggleCheckButton(this, "WorldChrome", "#GameUI_WorldChrome", kWorldChromeDef.name);
    m_pWorldChrome->SetDefaultValue(V_atof(kWorldChromeDef.default_value) != 0.0f);
    m_pWorldChrome->AddActionSignalTarget(this);

    wchar_t *unicodeText = g_pVGuiLocalize->Find("#GameUI_AspectNormal");
    g_pVGuiLocalize->ConvertUnicodeToANSI(unicodeText, m_pszAspectName[0], 32);
    unicodeText = g_pVGuiLocalize->Find("#GameUI_AspectWide");
    g_pVGuiLocalize->ConvertUnicodeToANSI(unicodeText, m_pszAspectName[1], 32);

    int iNormalItemID = m_pAspectRatio->AddItem( m_pszAspectName[0], NULL );
    int iWideItemID = m_pAspectRatio->AddItem( m_pszAspectName[1], NULL );

    m_bStartWidescreen = IsWideScreen( m_CurrentSettings.w, m_CurrentSettings.h );
    if ( m_bStartWidescreen )
    {
        m_pAspectRatio->ActivateItem( iWideItemID );
    }
    else
    {
        m_pAspectRatio->ActivateItem( iNormalItemID );
    }

    // disable render selection until new render will be ready
    m_pRenderer = nullptr;

    // load up the renderer display names
//    unicodeText = g_pVGuiLocalize->Find("#GameUI_OpenGL");
//    g_pVGuiLocalize->ConvertUnicodeToANSI(unicodeText, m_pszRenderName, 32);

//    m_pRenderer = new vgui2::ComboBox( this, "Renderer", 3, false ); // "#GameUI_Renderer"
//    m_pRenderer->AddItem( m_pszRenderName, NULL );
//    m_pRenderer->ActivateItemByRow( 0 );

    m_pColorDepth = new vgui2::ComboBox( this, "ColorDepth", 2, false );
    m_pColorDepth->AddItem("#GameUI_MediumBitDepth", NULL);
    m_pColorDepth->AddItem("#GameUI_HighBitDepth", NULL);
    m_pColorDepth->SetVisible( false ); // default hide

    m_pDisplayMode = new video_options::DisplayModeComboBox(this);
    m_pDisplayMode->AddItem("#GameUI_DisplayFullscreen", nullptr);
    m_pDisplayMode->AddItem("#GameUI_DisplayBorderless", nullptr);
    m_pDisplayMode->AddItem("#GameUI_DisplayWindowed", nullptr);
    m_pDisplayMode->AddActionSignalTarget(this);

    m_pHDModels = new vgui2::CheckButton( this, "HDModels", "#GameUI_HDModels" );
    m_pHDModels->SetSelected(m_CurrentSettings.hdmodels != 0);
    m_pHDModels->SetVisible(false);

    m_pAddonsFolder = new vgui2::CheckButton( this, "AddonsFolder", "#GameUI_AddonsFolder" );
    m_pAddonsFolder->SetSelected(m_CurrentSettings.addons_folder != 0);
    m_pAddonsFolder->SetVisible(false);

    m_pLowVideoDetail = new vgui2::CheckButton( this, "LowVideoDetail", "#GameUI_LowVideoDetail" );
    m_pLowVideoDetail->SetVisible(true);

    m_pDisableMultitexture = new vgui2::CheckButton( this, "DisableMultitexture", "#GameUI_DisableMultitexture" );
    m_pDisableMultitexture->SetSelected(m_CurrentSettings.disable_multitexture != 0);
    m_pDisableMultitexture->SetVisible(true);
    m_pDisableMultitexture->GetTooltip()->SetTooltipFormatToNoWrap();
    m_pDisableMultitexture->GetTooltip()->SetText("#GameUI_DisableMultitexture_Tooltip");

    m_pStretchAspect = new vgui2::CheckButton( this, "StretchAspect", "#GameUI_StretchAspect" );
    m_pStretchAspect->SetVisible(true);

    m_pMsaa = new vgui2::ComboBox(this, "Msaa", 3, false);
    m_pMsaa->AddItem("#GameUI_MsaaDefault", KeyValues::AutoDelete(new KeyValues("", "samples", -1)));
    m_pMsaa->AddItem("#GameUI_MsaaOff", KeyValues::AutoDelete(new KeyValues("", "samples", 0)));
    m_pMsaa->AddItem("#GameUI_Msaa4x", KeyValues::AutoDelete(new KeyValues("", "samples", 4)));
    m_pMsaa->AddActionSignalTarget(this);
    ResetMsaaSelection();

    LoadControlSettings("Resource\\OptionsSubVideo.res");
    m_pMsaa->GetTooltip()->SetTooltipMaxWidth(360);
    ResetDisplayModeControls();
    PrepareResolutionList();

    m_pShaderRenderer->SetEnabled(false);
    m_pShaderRenderer->GetTooltip()->SetText("#GameUI_ShaderRenderingUnavailableTooltip");
    m_pShaderRenderer->GetTooltip()->SetTooltipMaxWidth(360);
    m_pWorldChrome->GetTooltip()->SetText("#GameUI_WorldChromeTooltip");
    m_pWorldChrome->GetTooltip()->SetTooltipMaxWidth(360);
    UpdateShaderRenderingAvailability();

    bool detailTexturesSupported = engine->pfnGetCvarFloat( "r_detailtexturessupported" ) > 0;
    if ( ModInfo().GetDetailedTexture() )
    {
        if ( !detailTexturesSupported )
            m_pDetailTextures->SetEnabled( false );
    }
    else
    {
        m_pDetailTextures->SetVisible( false );
    }
}

void COptionsSubVideo::OnPageShow()
{
    BaseClass::OnPageShow();
    int item = m_pDisplayMode->GetItemIDFromRow(static_cast<int>(video_settings::ScreenMode::Borderless));
    m_pDisplayMode->SetItemEnabled(item, CheckBorderlessScalingSupport());
}

void COptionsSubVideo::OnThink()
{
    BaseClass::OnThink();
    UpdateShaderRenderingAvailability();
}

void COptionsSubVideo::UpdateShaderRenderingAvailability()
{
    render::ShaderRendererInterface* renderer = m_Renderer;
    bool available = renderer && renderer->is_available();
    if (available == m_pShaderRenderer->IsEnabled())
    {
        return;
    }

    m_pShaderRenderer->SetEnabled(available);
    m_pShaderRenderer->GetTooltip()->SetText(available ? "#GameUI_ShaderRenderingTooltip" : "#GameUI_ShaderRenderingUnavailableTooltip");
}

void COptionsSubVideo::ReadDisplayModeControls()
{
    if (m_CurrentSettings.screen_mode != video_settings::ScreenMode::Borderless)
    {
        m_CurrentSettings.stretch_aspect = m_pStretchAspect->IsSelected();
        m_CurrentSettings.vid_level = m_pLowVideoDetail->IsSelected();
    }

    int row = m_pDisplayMode->GetRowByItemId(m_pDisplayMode->GetActiveItem());
    video_settings::ScreenMode mode = static_cast<video_settings::ScreenMode>(row);
    if (m_CurrentSettings.screen_mode != mode)
    {
        m_CurrentSettings.screen_mode = mode;
        ResetDisplayModeControls();
    }
}

void COptionsSubVideo::ResetDisplayModeControls()
{
    int item_id = m_pDisplayMode->GetItemIDFromRow(static_cast<int>(m_CurrentSettings.screen_mode));
    vgui2::MenuItem* item = m_pDisplayMode->GetMenu()->GetMenuItem(item_id);
    bool enabled = item->IsEnabled();

    // VGUI updates the caption even when a disabled item rejects silent activation.
    item->SetEnabled(true);
    m_pDisplayMode->SilentActivateItem(item_id);
    item->SetEnabled(enabled);

    bool borderless = m_CurrentSettings.screen_mode == video_settings::ScreenMode::Borderless;
    m_pStretchAspect->SilentSetSelected(borderless || m_CurrentSettings.stretch_aspect != 0);
    m_pStretchAspect->SetEnabled(!borderless);
    m_pLowVideoDetail->SilentSetSelected(!borderless && m_CurrentSettings.vid_level != 0);
    m_pLowVideoDetail->SetEnabled(!borderless);
    UpdateMsaaAvailability();
}

void COptionsSubVideo::ResetMsaaSelection()
{
    int samples = m_SavedSettings.msaa_samples;
    int row = samples == 0 ? 1 : samples == 4 ? 2 : 0;
    m_pMsaa->SilentActivateItemByRow(row);
}

void COptionsSubVideo::UpdateMsaaAvailability()
{
    bool available = !m_pLowVideoDetail->IsSelected();
    if (!available)
    {
        ResetMsaaSelection();
    }

    m_pMsaa->SetEnabled(available);
    if (available)
    {
        m_pMsaa->GetTooltip()->SetText("#GameUI_MsaaTooltip");
        return;
    }

    wchar_t detail_caption[128];
    wchar_t hint[512];
    m_pLowVideoDetail->GetText(detail_caption, sizeof(detail_caption));
    g_pVGuiLocalize->ConstructString(hint, sizeof(hint), g_pVGuiLocalize->Find("#GameUI_MsaaLowDetailTooltip"), 1, detail_caption);
    m_pMsaa->GetTooltip()->SetText(CStrAutoEncode(hint).ToString());
}

void COptionsSubVideo::PrepareResolutionList( void )
{
    vmode_t *plist = NULL;
    int count = 0;
    bool bFoundWidescreen = false;
    int nItemsAdded = 0;

    g_pGameUIFuncs->GetVideoModes( &plist, &count );

    // Get selected resolution in list (not current game resolution)
    vmode_t lastSelectedResolution{};
    char szSelectedResolution[256];
    m_pMode->GetItemText(m_pMode->GetActiveItem(), szSelectedResolution, sizeof(szSelectedResolution));
    if (szSelectedResolution[0] != '\0')
        sscanf(szSelectedResolution, "%i x %i", &lastSelectedResolution.iWidth, &lastSelectedResolution.iHeight );

    // Clean up before filling the info again.
    m_pMode->DeleteAllItems();

    int selectedItemID = -1;
    int nearestItemID = -1; int minWidthDiff = INT_MAX;
    for (int i = 0; i < count; i++, plist++)
    {
        // exclude obscenely small resolutions :)
        if (plist->iWidth < 640 || plist->iHeight < 480)
            continue;

        char sz[ 256 ];
        sprintf( sz, "%i x %i", plist->iWidth, plist->iHeight );

        int itemID = -1;
        if ( IsWideScreen( plist->iWidth, plist->iHeight ) )
        {
            if (m_bStartWidescreen)
            {
                itemID = m_pMode->AddItem( sz, NULL );
                nItemsAdded++;
            }

            bFoundWidescreen = true;
        }
        else
        {
            if (!m_bStartWidescreen)
            {
                itemID = m_pMode->AddItem( sz, NULL);
                nItemsAdded++;
            }
        }

        if (itemID == -1)
            continue;

        if ( plist->iWidth == m_CurrentSettings.w &&
             plist->iHeight == m_CurrentSettings.h )
        {
            selectedItemID = itemID;
        }

        int widthDiff = std::abs(plist->iWidth - lastSelectedResolution.iWidth);
        if (widthDiff < minWidthDiff)
        {
            minWidthDiff = widthDiff;
            nearestItemID = itemID;
        }
    }

    m_pAspectRatio->SetEnabled( bFoundWidescreen );

    if ( selectedItemID != -1 )
    {
        m_pMode->ActivateItem( selectedItemID );
    }
    else if (nearestItemID != -1)
    {
        m_pMode->ActivateItem( nearestItemID );
    }
    else
    {
        m_pMode->ActivateItem( 0 );
    }

    if ( nItemsAdded == 0 && count != 0 )
    {
        m_bStartWidescreen = !m_bStartWidescreen;
        m_pAspectRatio->ActivateItem( ( m_pAspectRatio->GetActiveItem() + 1 ) % 2 );
        PrepareResolutionList();
    }
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
COptionsSubVideo::~COptionsSubVideo()
{
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void COptionsSubVideo::OnResetData()
{
    // reset data
    RevertVidSettings();

    // reset UI elements
    m_pBrightnessSlider->Reset();
    m_pGammaSlider->Reset();
    m_pHDModels->SetSelected(m_CurrentSettings.hdmodels);
    m_pAddonsFolder->SetSelected(m_CurrentSettings.addons_folder);
    ResetMsaaSelection();
    ResetDisplayModeControls();
    m_pDisableMultitexture->SetSelected(m_CurrentSettings.disable_multitexture);
    m_pDetailTextures->Reset();
    m_pVsync->Reset();
    m_pShaderRenderer->Reset();
    m_pWorldChrome->Reset();
    UpdateShaderRenderingAvailability();

    SetCurrentResolutionComboItem();
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void COptionsSubVideo::SetCurrentResolutionComboItem()
{
    vmode_t *plist = NULL;
    int count = 0;
    g_pGameUIFuncs->GetVideoModes( &plist, &count );

    int resolution = -1;
    for ( int i = 0; i < count; i++, plist++ )
    {
        if ( plist->iWidth == m_CurrentSettings.w &&
             plist->iHeight == m_CurrentSettings.h )
        {
            resolution = i;
            break;
        }
    }

    if (resolution != -1)
    {
        char sz[256];
        sprintf(sz, "%i x %i", plist->iWidth, plist->iHeight);
        m_pMode->SetText(sz);
    }

    if (m_CurrentSettings.bpp > 16)
    {
        m_pColorDepth->ActivateItemByRow(1);
    }
    else
    {
        m_pColorDepth->ActivateItemByRow(0);
    }
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void COptionsSubVideo::OnApplyChanges()
{
    m_pBrightnessSlider->ApplyChanges();
    m_pGammaSlider->ApplyChanges();
    m_pVsync->ApplyChanges();

    UpdateShaderRenderingAvailability();
    if (m_pShaderRenderer->IsEnabled() && m_pShaderRenderer->HasBeenModified())
    {
        m_pShaderRenderer->ApplyChanges();
    }

    m_pWorldChrome->ApplyChanges();

    if (m_bRestartRequired)
    {
        m_bRestartRequired = false;
        ApplyVidSettings();
    }
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void COptionsSubVideo::GetVidSettings()
{
    // Get original settings
    video_options::VideoSettings* p = &m_SavedSettings;

    g_pGameUIFuncs->GetCurrentVideoMode( &p->w, &p->h, &p->bpp );
    int windowed = 0;
    g_pGameUIFuncs->GetCurrentRenderer(p->renderer, sizeof(p->renderer), &windowed, &p->hdmodels, &p->addons_folder, &p->vid_level);
    int stored_mode = m_pUserConfig->GetValueInt(video_settings::kScreenModeKey, static_cast<int>(video_settings::ScreenMode::Automatic));
    p->screen_mode = video_settings::ResolveScreenMode(video_settings::ReadScreenMode(stored_mode), windowed != 0);
    if (p->screen_mode == video_settings::ScreenMode::Borderless)
    {
        p->vid_level = m_pUserConfig->GetValueInt(video_settings::kBorderlessVideoLevelKey, p->vid_level);
    }

    p->disable_multitexture = m_pUserConfig->GetValueInt("disable_multitexture", 0);
    p->stretch_aspect = m_pUserConfig->GetValueInt("stretch_aspect", 0);
    p->msaa_samples =
        video_settings::NormalizeMsaaMode(m_pUserConfig->GetValueInt(video_settings::kMsaaSamplesKey, video_settings::kDefaultMsaaSamples));

    strlwr( p->renderer );

    m_CurrentSettings = m_SavedSettings;
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void COptionsSubVideo::RevertVidSettings()
{
    m_CurrentSettings = m_SavedSettings;
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
bool COptionsSubVideo::SavePendingSettings()
{
    ReadDisplayModeControls();
    video_options::VideoSettings selected = m_CurrentSettings;

    // Retrieve text from active controls and parse out strings
    if ( m_pMode )
    {
        char sz[256], colorDepth[256];
        m_pMode->GetText(sz, 256);
        m_pColorDepth->GetText(colorDepth, sizeof(colorDepth));

        sscanf(sz, "%i x %i", &selected.w, &selected.h);
        if (strstr(colorDepth, "32"))
        {
            selected.bpp = 32;
        }
        else
        {
            selected.bpp = 16;
        }
    }

    if ( m_pRenderer )
    {
        char sz[ 256 ];
        m_pRenderer->GetText(sz, sizeof(sz));
        strcpy(selected.renderer, "gl");
    }

    if ( m_pHDModels )
    {
        bool checked = m_pHDModels->IsSelected();
        selected.hdmodels = checked ? 1 : 0;
    }

    if ( m_pAddonsFolder )
    {
        bool checked = m_pAddonsFolder->IsSelected();
        selected.addons_folder = checked ? 1 : 0;
    }

    if ( m_pDisableMultitexture )
    {
        bool checked = m_pDisableMultitexture->IsSelected();
        selected.disable_multitexture = checked ? 1 : 0;
    }

    selected.msaa_samples = m_pMsaa->GetActiveItemUserData()->GetInt("samples");

    bool sliders_modified = m_pBrightnessSlider->HasBeenModified() || m_pGammaSlider->HasBeenModified();
    video_options::SaveResult result = m_SavedSettings.SaveChanges(*m_pUserConfig, selected, sliders_modified);
    if (result == video_options::SaveResult::Failed)
    {
        return false;
    }

    m_CurrentSettings = m_SavedSettings;
    m_bRestartRequired = result == video_options::SaveResult::RestartRequired;
    return true;
}

void COptionsSubVideo::ApplyVidSettings()
{
    const video_options::VideoSettings* p = &m_SavedSettings;

    char szCmd[ 256 ];
    // Set mode
    sprintf( szCmd, "_setvideomode %i %i %i\n", p->w, p->h, p->bpp );
    engine->pfnClientCmd( szCmd );

    // Set renderer
    sprintf(szCmd, "_setrenderer %s %s\n", p->renderer, p->screen_mode == video_settings::ScreenMode::Windowed ? "windowed" : "fullscreen");
    engine->pfnClientCmd(szCmd);
    sprintf( szCmd, "_sethdmodels %d\n", p->hdmodels );
    engine->pfnClientCmd(szCmd);
    sprintf( szCmd, "_setaddons_folder %d\n", p->addons_folder );
    engine->pfnClientCmd(szCmd);
    bool borderless = p->screen_mode == video_settings::ScreenMode::Borderless;
    sprintf(szCmd, "_set_vid_level %d\n", borderless ? 0 : p->vid_level);
    engine->pfnClientCmd(szCmd);

    // Force restart of entire engine
    engine->pfnClientCmd("fmod stop\n");
    engine->pfnClientCmd("_restart\n");
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void COptionsSubVideo::OnButtonChecked(KeyValues *data)
{
    int state = data->GetInt("state");
    Panel* pPanel = (Panel*) data->GetPtr("panel", NULL);

    if (pPanel == m_pHDModels)
    {
        if (state != m_CurrentSettings.hdmodels)
        {
            OnDataChanged();
        }
    }

    if (pPanel == m_pAddonsFolder)
    {
        if (state != m_CurrentSettings.addons_folder)
        {
            OnDataChanged();
        }
    }

    if (pPanel == m_pLowVideoDetail && m_pLowVideoDetail->IsEnabled())
    {
        UpdateMsaaAvailability();

        if (m_pLowVideoDetail->IsSelected() != (m_SavedSettings.vid_level != 0))
        {
            OnDataChanged();
        }
    }

    if (pPanel == m_pDisableMultitexture)
    {
        if (state != m_CurrentSettings.disable_multitexture)
        {
            OnDataChanged();
        }
    }

    if (pPanel == m_pStretchAspect && m_pStretchAspect->IsEnabled())
    {
        if (m_pStretchAspect->IsSelected() != (m_SavedSettings.stretch_aspect != 0))
        {
            OnDataChanged();
        }
    }

    if (pPanel == m_pDetailTextures)
    {
        OnDataChanged();
    }

    if (pPanel == m_pVsync)
    {
        OnDataChanged();
    }

    if (pPanel == m_pShaderRenderer && m_pShaderRenderer->IsEnabled() && m_pShaderRenderer->HasBeenModified())
    {
        OnDataChanged();
    }

    if (pPanel == m_pWorldChrome)
    {
        OnDataChanged();
    }
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void COptionsSubVideo::OnTextChanged(Panel *pPanel, const char *pszText)
{
    if (pPanel == m_pMode)
    {
        char sz[ 256 ];
        sprintf(sz, "%i x %i", m_CurrentSettings.w, m_CurrentSettings.h);

        if (strcmp(pszText, sz))
        {
            OnDataChanged();
        }
    }
    else if (pPanel == m_pDisplayMode)
    {
        ReadDisplayModeControls();
        if (m_CurrentSettings.screen_mode != m_SavedSettings.screen_mode)
        {
            OnDataChanged();
        }
    }
    else if (pPanel == m_pMsaa && m_pMsaa->IsEnabled())
    {
        KeyValues* msaa_data = m_pMsaa->GetActiveItemUserData();
        if (msaa_data->GetInt("samples") != m_CurrentSettings.msaa_samples)
        {
            OnDataChanged();
        }
    }
    else if (pPanel == m_pRenderer)
    {
        OnDataChanged();
    }
    else if (pPanel == m_pAspectRatio )
    {
        if ( strcmp(pszText, m_pszAspectName[m_bStartWidescreen] ) )
        {
            m_bStartWidescreen = !m_bStartWidescreen;
            PrepareResolutionList();
        }
    }
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void COptionsSubVideo::OnDataChanged()
{
    PostActionSignal(new KeyValues("ApplyButtonEnable"));
}

void COptionsSubVideo::OnCommand(const char *command)
{
    if (!stricmp(command, "Advanced"))
    {
        if (!m_hVideoAdvancedDialog.Get())
            m_hVideoAdvancedDialog = new CVideoAdvancedDialog(this);

        m_hVideoAdvancedDialog->Activate();
    }

    BaseClass::OnCommand(command);
}
