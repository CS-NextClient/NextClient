//========= Copyright ?1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#include "CreateMultiplayerGameServerPage.h"

#include <cwchar>

#include <KeyValues.h>
#include <vgui_controls/ComboBox.h>
#include <vgui_controls/RadioButton.h>
#include <vgui/ILocalize.h>
#include "FileSystem.h"
#include "GameUi.h"
#include <goldsrc/client_api.h>

#include "ModInfo.h"
//#include "Random.h"

// memdbgon must be the last include file in a .cpp file!!!
#include <tier0/memdbgon.h>

namespace
{
    constexpr int kVisibleMapRows = 12;
}

void CCreateMultiplayerGameServerPage::OnThink()
{
    BaseClass::OnThink();

    vgui2::Menu* menu = m_pMapList->GetMenu();
    bool menu_visible = menu->IsVisible();
    bool visibility_changed = menu_visible != map_menu_visible_;
    map_menu_visible_ = menu_visible;

    if (menu_visible || visibility_changed)
    {
        int item_id = menu->GetActiveItem();
        if (menu->IsValidMenuID(item_id))
        {
            wchar_t name[256] = {};
            menu->GetItemText(item_id, name, sizeof(name) - sizeof(name[0]));

            wchar_t display[256];
            m_pMapList->GetText(display, sizeof(display));
            if (std::wcscmp(display, name) != 0)
            {
                // ComboBox::OnSetText closes the dropdown.
                m_pMapList->SetText(name);
            }
        }
    }

    if (!m_pMapList->HasFocus() && !menu->HasFocus())
    {
        ResetMapSearchPrefix();
        return;
    }

    const wchar_t* prefix = menu->GetTypeAheadPrefix();
    bool show_prefix = prefix[0] != L'\0';
    if (show_prefix)
    {
        wchar_t display[256];
        map_search_prefix_->GetText(display, sizeof(display));
        if (std::wcscmp(display, prefix) != 0)
        {
            map_search_prefix_->SetText(prefix);
        }
    }

    if (map_search_prefix_->IsVisible() != show_prefix)
    {
        map_search_prefix_->SetVisible(show_prefix);
    }
}

void CCreateMultiplayerGameServerPage::OnPageHide()
{
    ResetMapSearchPrefix();
    BaseClass::OnPageHide();
}

void CCreateMultiplayerGameServerPage::OnKeyCodePressed(vgui2::KeyCode code)
{
    if (code == vgui2::KEY_APP && m_pMapList->HasFocus())
    {
        OnKeyCodeTyped(code);
        return;
    }

    BaseClass::OnKeyCodePressed(code);
}

bool CCreateMultiplayerGameServerPage::IsMapPrefixSearchEnabled() const
{
    return m_pMapList->GetMenu()->GetTypeAheadMode() == vgui2::Menu::TYPE_AHEAD_MODE;
}

void CCreateMultiplayerGameServerPage::SetMapPrefixSearchEnabled(bool enabled)
{
    m_pMapList->GetMenu()->SetTypeAheadMode(enabled ? vgui2::Menu::TYPE_AHEAD_MODE : vgui2::Menu::COMPAT_MODE);
    ResetMapSearchPrefix();
}

void CCreateMultiplayerGameServerPage::ResetMapSearchPrefix()
{
    m_pMapList->GetMenu()->ResetTypeAhead();
    map_search_prefix_->SetVisible(false);
}

#define RANDOM_MAP "< Random Map >"

bool CaselessStringLessThan( const CUtlSymbol &lhs, const CUtlSymbol &rhs )
{
    if ( !lhs.IsValid() )
        return false;

    if ( !rhs.IsValid() )
        return true;

    return stricmp( lhs.String(), rhs.String() ) < 0;
}

//-----------------------------------------------------------------------------
// Purpose: Constructor
//-----------------------------------------------------------------------------
CCreateMultiplayerGameServerPage::CCreateMultiplayerGameServerPage(vgui2::Panel *parent, const char *name) : PropertyPage(parent, name), m_MapNames( 0, 0, CaselessStringLessThan )
{
    // we can use this if we decide we want to put "listen server" at the end of the game name
//	static char szHostName[256];
//	_snprintf( szHostName, sizeof( szHostName ) - 1, "%s %s", ModInfo().GetGameDescription(), "Listen Server" );
//	szHostName[sizeof( szHostName ) - 1] = '\0';

    // we can use this if we decide we want to put "listen server" at the end of the game name
    m_pMapList = new vgui2::ComboBox(this, "MapList", kVisibleMapRows, false);
    map_search_prefix_ = new vgui2::Label(this, "MapSearchPrefix", "");
    map_search_prefix_->SetMouseInputEnabled(false);
    map_search_prefix_->SetKeyBoardInputEnabled(false);

    m_pBotQuotaCombo = new vgui2::TextEntry( this, "BotQuotaCombo" );
    m_pEnableTutorCheck = new CCvarToggleCheckButton( this, "CheckButtonTutor", "#CStrike_Tutor_Enabled", "tutor_enable" );
    m_pEnableBotsCheck = new vgui2::CheckButton( this, "EnableBotsCheck", "Enable bots" );

    LoadControlSettings("Resource/CreateMultiplayerGameServerPage.res");

    LoadMapList();

    if ( stricmp( ModInfo().GetGameDescription(), "Condition Zero" ) )
        m_pEnableTutorCheck->SetVisible( false );

    m_szMapName[0]  = 0;
    m_szHostName[0] = 0;
    m_szPassword[0] = 0;
    m_iMaxPlayers = engine->GetMaxClients();

    // make sure this will be a multiplayer game
    if ( m_iMaxPlayers <= 1 )
    {
        m_iMaxPlayers = 20; // this was the default for the old launcher
    }

    // initialize hostname
    SetControlString("ServerNameEdit", ModInfo().GetGameDescription());//szHostName);

    // initialize password
    SetControlString("PasswordEdit", engine->pfnGetCvarString("sv_password"));


//	int maxPlayersEdit = atoi( GetControlString( "MaxPlayersEdit", "-1" ) );
//	if ( maxPlayersEdit <= 1 )
    {
        // initialize maxplayers
        char szBuffer[4];
        _snprintf(szBuffer, sizeof(szBuffer)-1, "%d", m_iMaxPlayers);
        szBuffer[sizeof(szBuffer)-1] = '\0';
        SetControlString("MaxPlayersEdit", szBuffer);
    }
}

//-----------------------------------------------------------------------------
// Purpose: Destructor
//-----------------------------------------------------------------------------
CCreateMultiplayerGameServerPage::~CCreateMultiplayerGameServerPage()
{
}

//-----------------------------------------------------------------------------
// Purpose: called to get the info from the dialog
//-----------------------------------------------------------------------------
void CCreateMultiplayerGameServerPage::OnApplyChanges()
{
    strncpy(m_szHostName, GetControlString("ServerNameEdit", "Half-Life"), DATA_STR_LENGTH);
    strncpy(m_szPassword, GetControlString("PasswordEdit", ""), DATA_STR_LENGTH);
    m_iMaxPlayers = atoi(GetControlString("MaxPlayersEdit", "8"));

    KeyValues *kv = m_pMapList->GetActiveItemUserData();
    strncpy(m_szMapName, kv->GetString("mapname", ""), DATA_STR_LENGTH);
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CCreateMultiplayerGameServerPage::SetBotQuota( int quota )
{
    char buf[32];
    sprintf( buf, "%d", quota );
    m_pBotQuotaCombo->SetText( buf );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CCreateMultiplayerGameServerPage::SetBotsEnabled( bool enabled )
{
    m_pEnableBotsCheck->SetSelected( enabled );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int CCreateMultiplayerGameServerPage::GetBotQuota( void )
{
    char buf[32];
    m_pBotQuotaCombo->GetText( buf, sizeof( buf ) );
    return atoi( buf );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CCreateMultiplayerGameServerPage::GetBotsEnabled( void )
{
    return m_pEnableBotsCheck->IsSelected();
}

//-----------------------------------------------------------------------------
// Purpose: loads the list of available maps into the map list
//-----------------------------------------------------------------------------
void CCreateMultiplayerGameServerPage::LoadMaps( const char *pszPathID )
{
    FileFindHandle_t findHandle = NULL;
    const char *pszMPFilter = ModInfo().GetMPFilter();
    if ( pszMPFilter && pszMPFilter[0] == 0 )
        pszMPFilter = NULL;

    const char *pszFilename = g_pFullFileSystem->FindFirst("maps/*.bsp", &findHandle, pszPathID);
    while (pszFilename)
    {
        // remove the text 'maps/' and '.bsp' from the file name to get the map name
        char mapname[256];

        char *str = (char *)strstr(pszFilename, "maps");
        if (str)
        {
            strncpy(mapname, str + 5, sizeof(mapname) - 1);	// maps + \\ = 5
        }
        else
        {
            strncpy(mapname, pszFilename, sizeof(mapname) - 1);
        }
        str = strstr(mapname, ".bsp");
        if (str)
        {
            *str = 0;
        }

        //!! hack: strip out single player HL maps
        // this needs to be specified in a seperate file
        if (!stricmp(ModInfo().GetGameDescription(), "Half-Life" ) && (mapname[0] == 'c' || mapname[0] == 't') && mapname[2] == 'a' && mapname[1] >= '0' && mapname[1] <= '5')
        {
            goto nextFile;
        }

        if (!stricmp(ModInfo().GetGameDescription(), "Opposing Force" ) && mapname[0] == 'o' && mapname[1] == 'f')
        {
            goto nextFile;
        }

        if ( pszMPFilter && strstr( mapname, pszMPFilter ) )
        {
            goto nextFile;
        }

        // add to the map list
        if ( m_MapNames.Find( mapname ) == m_MapNames.InvalidIndex() )
        {
            m_MapNames.Insert( mapname );
        }

        // get the next file
        nextFile:
        pszFilename = g_pFullFileSystem->FindNext(findHandle);
    }
    g_pFullFileSystem->FindClose(findHandle);
}



//-----------------------------------------------------------------------------
// Purpose: loads the list of available maps into the map list
//-----------------------------------------------------------------------------
void CCreateMultiplayerGameServerPage::LoadMapList()
{
    // clear the current list (if any)
    m_MapNames.RemoveAll();
    ResetMapSearchPrefix();
    m_pMapList->DeleteAllItems();

    // add special "name" to represent loading a randomly selected map
    m_pMapList->AddItem( "#GameUI_RandomMap", new KeyValues( "data", "mapname", RANDOM_MAP ) );

    // iterate the filesystem getting the list of all the files
    // UNDONE: steam wants this done in a special way, need to support that
    const char *pathID = "GAME";
    if ( !stricmp(ModInfo().GetGameDescription(), "Half-Life" ) )
    {
        pathID = NULL; // hl is the base dir
    }

    // Load the GameDir maps
    LoadMaps( pathID );

    // If we're not the Valve directory and we're using a "fallback_dir" in gameinfo.txt then include those maps...
    // (pathID is NULL if we're "Half-Life")
    const char *pszFallback = ModInfo().GetFallbackDir();
    if ( pathID && pszFallback[0] )
    {
        LoadMaps( "GAME_FALLBACK" );
    }

    LoadMaps( "GAMEDOWNLOAD" );

    for ( int i = m_MapNames.FirstInorder(); i != m_MapNames.InvalidIndex(); i = m_MapNames.NextInorder( i ) )
    {
        m_pMapList->AddItem( m_MapNames[i].String(), new KeyValues( "data", "mapname", m_MapNames[i].String() ) );
    }
    m_MapNames.RemoveAll();

    // set the first item to be selected
    m_pMapList->ActivateItem( 0 );
}

void CCreateMultiplayerGameServerPage::RefreshMapList()
{
    char selected_map[DATA_STR_LENGTH];
    selected_map[0] = 0;

    KeyValues *selected_item = m_pMapList->GetActiveItemUserData();
    if (selected_item)
    {
        strncpy(selected_map, selected_item->GetString("mapname", ""), sizeof(selected_map) - 1);
        selected_map[sizeof(selected_map) - 1] = 0;
    }

    LoadMapList();

    if (selected_map[0])
    {
        SetMap(selected_map);
    }
}

bool CCreateMultiplayerGameServerPage::IsRandomMapSelected()
{
    const char *mapname = m_pMapList->GetActiveItemUserData()->GetString("mapname");
    if (!stricmp( mapname, RANDOM_MAP ))
    {
        return true;
    }
    return false;
}

const char *CCreateMultiplayerGameServerPage::GetMapName()
{
    int count = m_pMapList->GetItemCount();

    // if there is only one entry it's the special "select random map" entry
    if( count <= 1 )
        return NULL;

    const char *mapname = m_pMapList->GetActiveItemUserData()->GetString("mapname");
    if (!strcmp( mapname, RANDOM_MAP ))
    {
        int which = engine->pfnRandomLong(1, count - 1);
        mapname = m_pMapList->GetItemUserData( which )->GetString("mapname");
    }

    return mapname;
}

void CCreateMultiplayerGameServerPage::SetMap(const char *mapName)
{
    for (int i = 0; i < m_pMapList->GetItemCount(); i++)
    {
        if (!m_pMapList->IsItemIDValid(i))
            continue;

        if (!stricmp(m_pMapList->GetItemUserData(i)->GetString("mapname"), mapName))
        {
            m_pMapList->ActivateItem(i);
            break;
        }
    }
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CCreateMultiplayerGameServerPage::OnCheckButtonChecked()
{
    SetControlEnabled("SkillLevelExpert", m_pEnableBotsCheck->IsSelected());
    SetControlEnabled("SkillLevelHard", m_pEnableBotsCheck->IsSelected());
    SetControlEnabled("SkillLevelNormal", m_pEnableBotsCheck->IsSelected());
    SetControlEnabled("SkillLevelEasy", m_pEnableBotsCheck->IsSelected());
    SetControlEnabled("BotQuotaCombo", m_pEnableBotsCheck->IsSelected());
    SetControlEnabled("BotDifficultyLabel", m_pEnableBotsCheck->IsSelected());
    SetControlEnabled("BotLabel1", m_pEnableBotsCheck->IsSelected());
    SetControlEnabled("BotLabel2", m_pEnableBotsCheck->IsSelected());
}
