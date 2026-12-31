#include "HudRadarDialog.h"

#include <algorithm>
#include <iterator>

#include <vgui/IInput.h>
#include <vgui/IInputInternal.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/ComboBox.h>
#include <vgui_controls/TextEntry.h>
#include <vgui_controls/QueryBox.h>
#include <vgui_controls/Tooltip.h>
#include <KeyValues.h>
#include <hud/radar_cvars.h>
#include <goldsrc/client_api.h>

#include "GameUi/BasePanel.h"
#include "GameUi/Controls/cvar_context_menu.h"
#include "GameUi/GameUi.h"
#include "OptionsSubGame.h"

using namespace vgui2;
using namespace settings_code;

namespace
{
    struct RadarMapModeDef
    {
        radar::MapMode mode;
        const char* label;
    };

    constexpr RadarMapModeDef kRadarMapModeDefs[] = {
        {radar::MapMode::OverviewTextured, "#GameUI_HudRadar_MapMode_Overview"},
        {radar::MapMode::SliceFlat, "#GameUI_HudRadar_MapMode_GeneratedFlat"},
        {radar::MapMode::SliceTextured, "#GameUI_HudRadar_MapMode_GeneratedTextured"},
    };

    class RadarCvarComboBox : public ComboBox
    {
        DECLARE_CLASS_SIMPLE(RadarCvarComboBox, ComboBox);

    private:
        const char* cvar_{};
        int default_row_{};
        Menu* context_menu_{};

    public:
        RadarCvarComboBox(
            Panel* parent,
            const char* name,
            int rows,
            const char* cvar,
            int default_row
        ) :
            BaseClass(parent, name, rows, false),
            cvar_(cvar),
            default_row_(default_row)
        {
            // The arrow otherwise consumes right clicks before the combo box receives them.
            GetComboButton()->SetMouseInputEnabled(false);
        }

        void OnMousePressed(MouseCode code) override
        {
            if (code == MOUSE_RIGHT && IsEnabled() && IsCursorOver())
            {
                HideMenu();
                CvarContextMenu_Show(this, context_menu_, cvar_, true);

                return;
            }

            BaseClass::OnMousePressed(code);
        }

    private:
        void OnKeyCodeTyped(KeyCode code) override
        {
            if (!IsEnabled())
            {
                return;
            }

            Menu* menu = GetMenu();
            bool navigation =
                code == KEY_UP || code == KEY_DOWN || code == KEY_HOME || code == KEY_END || code == KEY_PAGEUP || code == KEY_PAGEDOWN;
            if (IsDropdownVisible() && navigation && !input()->IsKeyDown(KEY_LALT) && !input()->IsKeyDown(KEY_RALT))
            {
                menu->OnKeyCodeTyped(code);
                return;
            }

            int previous_item = menu->GetCurrentlyHighlightedItem();

            BaseClass::OnKeyCodeTyped(code);

            int selected_item = menu->GetCurrentlyHighlightedItem();
            if (!IsDropdownVisible() && selected_item != previous_item)
            {
                // ComboBox updates the text on navigation without activating the highlighted item.
                menu->SilentActivateItem(selected_item);
            }
        }

        MESSAGE_FUNC(OnResetToDefault, "ResetToDefault")
        {
            ActivateItemByRow(default_row_);
        }
    };

    class RadarSliderValueEntry : public TextEntry
    {
        DECLARE_CLASS_SIMPLE(RadarSliderValueEntry, TextEntry);

    private:
        CCvarSlider* slider_{};

    public:
        RadarSliderValueEntry(Panel* parent, const char* name, CCvarSlider* slider) :
            BaseClass(parent, name),
            slider_(slider)
        {
            SetEditable(false);
        }

        void OnMousePressed(MouseCode code) override
        {
            if (code == MOUSE_RIGHT && IsEnabled())
            {
                slider_->OnMousePressed(code);

                return;
            }

            BaseClass::OnMousePressed(code);
        }
    };

    struct RadarDialogCvar
    {
        const char* field; // checkbox control name; nullptr for slider/combo cvars
        FieldId id;
    };

    constexpr RadarDialogCvar kRadarCvars[] = {
        {nullptr, kRadarMode},
        {nullptr, kRadarMapMode},
        {nullptr, kRadarScale},
        {nullptr, kRadarMapScale},
        {nullptr, kRadarOpacity},
        {nullptr, kRadarNameSize},
        {"RadarRound", kRadarRound},
        {"FullMap", kRadarFullMap},
        {"MapSmoothing", kRadarMapSmoothing},
        {"MapShift", kRadarMapShift},
        {"Rotation", kRadarRotate},
        {"Names", kRadarNames},
        {"Health", kRadarHealth},
        {"Tracks", kRadarTracks},
        {"BlurBackground", kRadarBackground},
    };

    constexpr int CountChecks()
    {
        int count = 0;
        for (const RadarDialogCvar& def : kRadarCvars)
        {
            if (def.field)
            {
                count++;
            }
        }
        return count;
    }
    static_assert(CountChecks() == CHudRadarDialog::kCheckCount);

    constexpr bool AllKnown()
    {
        for (const RadarDialogCvar& def : kRadarCvars)
        {
            if (kFields[def.id].section != kRadar)
            {
                return false;
            }
        }
        return true;
    }
    static_assert(AllKnown());

    constexpr cvars::CvarDefinition kScaleCvar = radar::FindCvar("hud_radar_scale");
    constexpr cvars::CvarDefinition kMapScaleCvar = radar::FindCvar("hud_radar_map_scale");
    constexpr cvars::CvarDefinition kOpacityCvar = radar::FindCvar("hud_radar_opacity");
    constexpr cvars::CvarDefinition kNameSizeCvar = radar::FindCvar("hud_radar_name_size");

    float DefaultValue(const char* cvar)
    {
        return (float)atof(radar::FindCvar(cvar).default_value);
    }

    int MapModeRow(float value)
    {
        radar::MapMode mode = radar::MapModeFromCvar(value);
        auto item = std::find_if(std::begin(kRadarMapModeDefs), std::end(kRadarMapModeDefs), [mode](const RadarMapModeDef& def) {
            return def.mode == mode;
        });

        return static_cast<int>(item - std::begin(kRadarMapModeDefs));
    }

} // namespace

CHudRadarDialog::CHudRadarDialog(Panel* parent, COptionsSubGame& page) :
    BaseClass(parent, "CHudRadarDialog")
{
    game_page_ = &page;
    SetBounds(0, 0, 380, 480);
    SetTitle("#GameUI_HudRadar_Title", true);
    SetSizeable(false);
    SetMoveable(true);
    SetDeleteSelfOnClose(true);

    m_pApplyButton = new Button(this, "Apply", "Apply");

    m_pMode = new RadarCvarComboBox(
        this,
        "RadarMode",
        2,
        "hud_radar_mode",
        DefaultValue("hud_radar_mode") != 0.0f ? 1 : 0
    );
    m_pMode->AddItem("#GameUI_HudRadar_Classic", nullptr);
    m_pMode->AddItem("#GameUI_HudRadar_Advanced", nullptr);
    m_pMode->AddActionSignalTarget(this);

    m_pMapMode = new RadarCvarComboBox(
        this,
        "MapMode",
        static_cast<int>(std::size(kRadarMapModeDefs)),
        "hud_radar_map_mode",
        MapModeRow(DefaultValue("hud_radar_map_mode"))
    );

    for (const RadarMapModeDef& def : kRadarMapModeDefs)
    {
        m_pMapMode->AddItem(def.label, nullptr);
    }

    m_pMapMode->AddActionSignalTarget(this);

    m_pRadarScale = new CCvarSlider(this, "RadarScale", "", kScaleCvar.min_value, kScaleCvar.max_value, kScaleCvar.name);
    m_pMapScale = new CCvarSlider(this, "MapScale", "", kMapScaleCvar.min_value, kMapScaleCvar.max_value, kMapScaleCvar.name);
    m_pOpacity = new CCvarSlider(this, "Opacity", "", kOpacityCvar.min_value, kOpacityCvar.max_value, kOpacityCvar.name);
    m_pNameSize = new CCvarSlider(this, "NameSize", "", kNameSizeCvar.min_value, kNameSizeCvar.max_value, kNameSizeCvar.name);
    m_pRadarScale->SetDefaultValue(DefaultValue(kScaleCvar.name));
    m_pMapScale->SetDefaultValue(DefaultValue(kMapScaleCvar.name));
    m_pOpacity->SetDefaultValue(DefaultValue(kOpacityCvar.name));
    m_pNameSize->SetDefaultValue(DefaultValue(kNameSizeCvar.name));

    m_pRadarScale->AddActionSignalTarget(this);
    m_pMapScale->AddActionSignalTarget(this);
    m_pOpacity->AddActionSignalTarget(this);
    m_pNameSize->AddActionSignalTarget(this);

    m_pRadarScaleText = new RadarSliderValueEntry(this, "RadarScaleText", m_pRadarScale);
    m_pMapScaleText = new RadarSliderValueEntry(this, "MapScaleText", m_pMapScale);
    m_pOpacityText = new RadarSliderValueEntry(this, "OpacityText", m_pOpacity);
    m_pNameSizeText = new RadarSliderValueEntry(this, "NameSizeText", m_pNameSize);

    int check = 0;
    for (const RadarDialogCvar& def : kRadarCvars)
    {
        if (!def.field)
        {
            continue;
        }
        const char* cvar = kFields[def.id].cvar;
        m_pChecks[check] = new CCvarToggleCheckButton(this, def.field, "", cvar);
        m_pChecks[check]->SetDefaultValue(DefaultValue(cvar) != 0.0f);
        m_pChecks[check]->AddActionSignalTarget(this);
        check++;
    }

    LoadControlSettings("Resource\\HudRadarDialog.res");
    FindCheck("hud_radar_map_shift")->GetTooltip()->SetText("#GameUI_HudRadar_MapShiftTooltip");

    m_pMode->SetEditable(false);
    m_pMapMode->SetEditable(false);

    // KeyValues float detection coerces the .res tick captions ("0.50") to "%f" (0.500000).
    char tick_lo[16], tick_hi[16];
    V_sprintf_safe(tick_lo, "%.1f", kScaleCvar.min_value);
    V_sprintf_safe(tick_hi, "%.1f", kScaleCvar.max_value);
    m_pRadarScale->SetTickCaptions(tick_lo, tick_hi);
    V_sprintf_safe(tick_lo, "%.2f", kMapScaleCvar.min_value);
    V_sprintf_safe(tick_hi, "%.2f", kMapScaleCvar.max_value);
    m_pMapScale->SetTickCaptions(tick_lo, tick_hi);
    V_sprintf_safe(tick_lo, "%.1f", kNameSizeCvar.min_value);
    V_sprintf_safe(tick_hi, "%.1f", kNameSizeCvar.max_value);
    m_pNameSize->SetTickCaptions(tick_lo, tick_hi);
}

void CHudRadarDialog::Activate()
{
    const char* level = engine->pfnGetLevelName();
    m_bLiveApply = level && level[0];

    Values values = game_page_->get_radar_settings().Read();
    if (m_bLiveApply)
    {
        for (const RadarDialogCvar& def : kRadarCvars)
        {
            if (values[def.id] != engine->pfnGetCvarFloat(kFields[def.id].cvar))
            {
                preview_.Set(def.id, values[def.id]);
            }
        }
    }

    LoadValues(values);
    baseline_ = ReadControls();
    displayed_ = baseline_;
    defaults_requested_ = false;
    m_pApplyButton->SetEnabled(false);

    BaseClass::Activate();
    input()->SetAppModalSurface(GetVPanel());

    // Resource loading and reparenting must finish before positioning the dialog.
    BasePanel()->PositionOptionsSubDialog(*this);
}

void CHudRadarDialog::OnClose()
{
    m_bLiveApply = false;
    preview_.Restore();
    input()->ReleaseAppModalSurface();
    GameUI().EndPanelOverGame();
    BaseClass::OnClose();
}

// VGUI action signals are posted, so a flag cleared at the end of the call arrives too late.
// The combo boxes need their own silent setter: TextChanged is posted from a later message.
void CHudRadarDialog::SetControlsSilent(bool silent)
{
    m_pMode->SetSilentMode(silent);
    m_pMapMode->SetSilentMode(silent);

    m_pRadarScale->SetSilentMode(silent);
    m_pMapScale->SetSilentMode(silent);
    m_pOpacity->SetSilentMode(silent);
    m_pNameSize->SetSilentMode(silent);

    m_pRadarScaleText->SetSilentMode(silent);
    m_pMapScaleText->SetSilentMode(silent);
    m_pOpacityText->SetSilentMode(silent);
    m_pNameSizeText->SetSilentMode(silent);

    for (int i = 0; i < kCheckCount; i++)
    {
        m_pChecks[i]->SetSilentMode(silent);
    }
}

void CHudRadarDialog::LoadValues(const Values& values)
{
    SetControlsSilent(true);

    m_pMode->SilentActivateItemByRow(values[kRadarMode] != 0.0f ? 1 : 0);
    m_pMapMode->SilentActivateItemByRow(MapModeRow(values[kRadarMapMode]));
    SyncCvarControls(values);
    UpdateTexts();
    UpdateEnabledStates();

    SetControlsSilent(false);
}

void CHudRadarDialog::SyncCvarControls(const Values& values)
{
    m_pRadarScale->SetPreviewValue(values[kRadarScale]);
    m_pMapScale->SetPreviewValue(values[kRadarMapScale]);
    m_pOpacity->SetPreviewValue(values[kRadarOpacity]);
    m_pNameSize->SetPreviewValue(values[kRadarNameSize]);

    int check = 0;
    for (const RadarDialogCvar& def : kRadarCvars)
    {
        if (def.field)
        {
            CCvarToggleCheckButton* button = m_pChecks[check++];
            button->Reset();
            button->SetSelected(values[def.id] != 0.0f);
        }
    }
}

void CHudRadarDialog::UpdateTexts()
{
    char buf[32];
    Q_snprintf(buf, sizeof(buf), " %.2f", m_pRadarScale->GetSliderValue());
    m_pRadarScaleText->SetText(buf);
    Q_snprintf(buf, sizeof(buf), " %.2f", m_pMapScale->GetSliderValue());
    m_pMapScaleText->SetText(buf);
    Q_snprintf(buf, sizeof(buf), " %.0f%%", m_pOpacity->GetSliderValue());
    m_pOpacityText->SetText(buf);
    Q_snprintf(buf, sizeof(buf), " %.2f", m_pNameSize->GetSliderValue());
    m_pNameSizeText->SetText(buf);
}

Values CHudRadarDialog::ReadControls() const
{
    Values values{};
    values[kRadarMode] = m_pMode->GetActiveItem() != 0 ? 1.0f : 0.0f;
    values[kRadarMapMode] = static_cast<float>(kRadarMapModeDefs[m_pMapMode->GetActiveItem()].mode);
    values[kRadarScale] = m_pRadarScale->GetSliderValue();
    values[kRadarMapScale] = m_pMapScale->GetSliderValue();
    values[kRadarOpacity] = m_pOpacity->GetSliderValue();
    values[kRadarNameSize] = m_pNameSize->GetSliderValue();

    int check = 0;
    for (const RadarDialogCvar& def : kRadarCvars)
    {
        if (def.field)
        {
            values[def.id] = m_pChecks[check++]->IsSelected() ? 1.0f : 0.0f;
        }
    }

    return values;
}

void CHudRadarDialog::ApplyValues(bool commit)
{
    Values values = ReadControls();
    COptionsSubGame* page = game_page_.Get();
    for (const RadarDialogCvar& def : kRadarCvars)
    {
        FieldId id = def.id;
        if (defaults_requested_ || values[id] != displayed_[id])
        {
            preview_.Set(id, values[id]);
        }
        if (commit && (defaults_requested_ || values[id] != baseline_[id]))
        {
            preview_.Confirm(id, page ? &page->get_radar_settings() : nullptr);
        }
    }

    if (defaults_requested_ || values != displayed_)
    {
        SetControlsSilent(true);
        SyncCvarControls(values);
        SetControlsSilent(false);
        displayed_ = values;
    }

    if (commit)
    {
        baseline_ = values;
        defaults_requested_ = false;
        m_pApplyButton->SetEnabled(false);
    }
}

void CHudRadarDialog::ResetToDefaults()
{
    Values defaults{};
    for (const RadarDialogCvar& def : kRadarCvars)
    {
        defaults[def.id] = DefaultValue(kFields[def.id].cvar);
    }

    LoadValues(defaults);
    defaults_requested_ = true;
    MarkModified();
}

void CHudRadarDialog::MarkModified()
{
    m_pApplyButton->SetEnabled(defaults_requested_ || ReadControls() != baseline_);
    if (m_bLiveApply)
    {
        ApplyValues(false);
    }
}

CCvarToggleCheckButton* CHudRadarDialog::FindCheck(const char* cvar) const
{
    int check = 0;
    for (const RadarDialogCvar& def : kRadarCvars)
    {
        if (!def.field)
        {
            continue;
        }
        if (!stricmp(kFields[def.id].cvar, cvar))
        {
            return m_pChecks[check];
        }
        check++;
    }
    return nullptr;
}

void CHudRadarDialog::UpdateEnabledStates()
{
    bool advanced = m_pMode->GetActiveItem() != 0;
    bool name_size_enabled = advanced && FindCheck("hud_radar_names")->IsSelected();
    radar::MapMode map_mode = kRadarMapModeDefs[m_pMapMode->GetActiveItem()].mode;
    bool sliced_map = map_mode == radar::MapMode::SliceFlat || map_mode == radar::MapMode::SliceTextured;
    CCvarToggleCheckButton* map_smoothing = FindCheck("hud_radar_map_smoothing");

    m_pMapMode->SetEnabled(advanced);
    m_pRadarScale->SetEnabled(advanced);
    m_pRadarScaleText->SetEnabled(advanced);
    m_pMapScale->SetEnabled(advanced);
    m_pMapScaleText->SetEnabled(advanced);
    m_pOpacity->SetEnabled(advanced);
    m_pOpacityText->SetEnabled(advanced);
    m_pNameSize->SetEnabled(name_size_enabled);
    m_pNameSizeText->SetEnabled(name_size_enabled);

    for (CCvarToggleCheckButton* check : m_pChecks)
    {
        check->SetEnabled(advanced && (check != map_smoothing || sliced_map));
    }

    SetControlEnabled("LabelMapMode", advanced);
    SetControlEnabled("LabelRadarScale", advanced);
    SetControlEnabled("LabelMapScale", advanced);
    SetControlEnabled("LabelOpacity", advanced);
    SetControlEnabled("LabelNameSize", name_size_enabled);
    SetControlEnabled("Defaults", advanced);
}

// In a level, edits are already applied live, so Esc must not silently discard them.
void CHudRadarDialog::ShowCloseConfirm()
{
    QueryBox* box = new QueryBox("#GameUI_HudRadar_Title", "#GameUI_HudRadar_ConfirmClose", this);
    box->SetOKButtonText("#GameUI_HudRadar_ApplyChanges");
    box->SetCancelButtonText("#GameUI_HudRadar_Discard");
    box->SetOKCommand(new KeyValues("Command", "command", "ConfirmApply"));
    box->SetCancelCommand(new KeyValues("Command", "command", "ConfirmDiscard"));
    box->AddActionSignalTarget(this);
    box->DoModal();
}

void CHudRadarDialog::OnCommand(const char* command)
{
    if (!stricmp(command, "Ok") || !stricmp(command, "ConfirmApply"))
    {
        ApplyValues(true);
        Close();
        return;
    }
    if (!stricmp(command, "Apply"))
    {
        ApplyValues(true);
        return;
    }
    if (!stricmp(command, "UseDefaults"))
    {
        ResetToDefaults();
        return;
    }
    if (!stricmp(command, "Close") || !stricmp(command, "ConfirmDiscard"))
    {
        Close();
        return;
    }
    BaseClass::OnCommand(command);
}

void CHudRadarDialog::OnKeyCodeTyped(KeyCode code)
{
    if (code == KEY_ESCAPE)
    {
        if (m_bLiveApply && (defaults_requested_ || ReadControls() != baseline_))
        {
            ShowCloseConfirm();
        }
        else
        {
            Close();
        }
        return;
    }
    BaseClass::OnKeyCodeTyped(code);
}

void CHudRadarDialog::OnControlModified(Panel*)
{
    UpdateTexts();
    MarkModified();
}

void CHudRadarDialog::OnCheckButtonChecked(Panel*)
{
    UpdateEnabledStates();
    MarkModified();
}

void CHudRadarDialog::OnTextChanged(Panel*)
{
    UpdateEnabledStates();
    MarkModified();
}
