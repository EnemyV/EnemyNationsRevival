//---------------------------------------------------------------------------
//
//	Copyright (c) 1995, 1996. Windward Studios, Inc.
//	All Rights Reserved.
//
//---------------------------------------------------------------------------


#ifndef __LASTPLNT_H__
#define __LASTPLNT_H__

// lastplnt.h : main header file for The Last Planet application
//

// Require stdafx.h (PCH) before this header.
#if !defined(_WINDOWS_)
#error include 'stdafx.h' before including this file for PCH
#endif

#include "resource.h"
#include "version.h"

// #include "area.h"
#include "credits.h"
#include <memory>
#include "cutscene.h"
#include "ipccomm.h"
#include "movie.h"
#include "new_game.h"
#include "toolbar.h"
#include "ui.h"
#include "unit_wnd.h"
#include "world.h"
#include <map>


class CConquerApp;
class CCreateBase;
// CDlgPlyrList removed (Phase 2d).
class SDL2MainMenu;
// CDlgResearch removed (Phase 2d).
class GameWindow;

#ifdef _CHEAT
extern BOOL _bShowRate;
extern BOOL _bClickAny;
extern BOOL _bMaxMaterials;
extern BOOL _bMaxRocket;
extern BOOL _bMaxPower;
extern int  _iFrameRate;
extern BOOL _bShowWorld;
extern BOOL _bShowStatus;
extern BOOL _bSeeAll;
extern BOOL _bShowPos;
extern BOOL _bShowAISelected;
extern int  _iScenarioOn;
#endif


/////////////////////////////////////////////////////////////////////////////
// This garbage is so we can get the exception address from the structured
// exception handler into our catch

const int NUM_EXCEP = 10;

class SE_Exception
{
  public:
    SE_Exception( ) {}
    ~SE_Exception( ) {}
    SE_Exception( unsigned uEc, void* pExCode )
    {
        m_uEc     = uEc;
        m_pExCode = pExCode;
    }

    unsigned int m_uEc;      // exception code
    void*        m_pExCode;  // the location of the exception code
    int          m_stack[NUM_EXCEP];
};

typedef void ( *TRANS_FUNC )( unsigned int u, EXCEPTION_POINTERS* pExp );

extern TRANS_FUNC prevFn;
void              CatchNum( int iNum );
void              CatchSE( SE_Exception e );
void              CatchOther( char const* pContext = NULL );


/////////////////////////////////////////////////////////////////////////////
// AI stuff for building a world
class AIinit
{
  public:
    AIinit( int iDiff, int iNumAI, int iNumHp, int iSize )
    {
        m_iDiff  = iDiff;
        m_iNumAI = iNumAI;
        m_iNumHp = iNumHp;
        m_iSize  = iSize;
    }

    int m_iDiff;
    int m_iNumAI;
    int m_iNumHp;
    int m_iSize;
};


/////////////////////////////////////////////////////////////////////////////
// CDlgMain dialog — excluded from build (Phase 2d). SDL2MainMenu replaces it
// as the live main-menu path. Class body kept for historical reference but
// not compiled. The body is also #if 0'd in lastplnt.cpp.
#if 0  // MFC_LEGACY_MAIN_MENU

class CDlgMain : public CDialog
{
    // Construction
  public:
    CDlgMain( CWnd* pParent = NULL );  // standard constructor
    ~CDlgMain( );

    enum
    {
        NUM_BTNS = 11
    };

    // Dialog Data
    //{{AFX_DATA(CDlgMain)
    enum
    {
        IDD = IDD_MAIN
    };
    // NOTE: the ClassWizard will add data members here
    //}}AFX_DATA

    // Implementation
  protected:
    void UpdateBlk( );

    // ClassWizard generated virtual function overrides
    //{{AFX_VIRTUAL(CDlgMain)
    virtual void PostNcDestroy( ) { delete this; }
    //}}AFX_VIRTUAL

    virtual void DoDataExchange( CDataExchange* pDX );  // DDX/DDV support

    // Generated message map functions
    //{{AFX_MSG(CDlgMain)
    afx_msg int  OnCreate( LPCREATESTRUCT lpCreateStruct );
    virtual BOOL OnInitDialog( );
    virtual void OnOK( ) {}
    virtual void OnCancel( ) {}
    afx_msg void OnPaint( );
    afx_msg void OnMainScenario( );
    afx_msg void OnMainSingle( );
    afx_msg void OnMainCreate( );
    afx_msg void OnMainJoin( );
    afx_msg void OnMainLoad( );
    afx_msg void OnMainExit( );
    afx_msg void OnSize( UINT nType, int cx, int cy );
    afx_msg void OnDrawItem( int nIDCtl, LPDRAWITEMSTRUCT lpDrawItemStruct );
    afx_msg void OnMinimize( );
    afx_msg void OnMainLoadMulti( );
    afx_msg void OnMainCredits( );
    afx_msg void OnMainIntro( );
    afx_msg void OnMainOptions( );
    afx_msg void OnDestroy( );
    afx_msg void OnPaletteChanged( CWnd* pFocusWnd );
    afx_msg BOOL OnQueryNewPalette( );
    afx_msg BOOL OnEraseBkgnd( CDC* pDC );
    //}}AFX_MSG
    DECLARE_MESSAGE_MAP( )

    CDIB* m_pcdibWall;
    CDIB* m_pcdibBtns[NUM_BTNS];
    CDIB* m_pcdibTmp;
    int   m_iWid;
    int   m_iHt;
    BOOL  m_bTile;
};

#endif // MFC_LEGACY_MAIN_MENU

/////////////////////////////////////////////////////////////////////////////
// CDlgVer dialog removed; SDL2VersionDialog (SDL2Dialogs.h) replaces it.

//---------------------------- C Z o o m D a t a ----------------------------
//
// Determine and store lowest zoom level & # of zoom levels in the sprites

class CZoomData
{

  public:
    CZoomData( int nDataZooms );

    int GetFirstZoom( ) const { return m_iFirstZoom; }     // Start zoom level (0 or 1)
    int GetNumDataZooms( ) const { return m_nDataZooms; }  // # zoom levels in enations.dat sprites

  private:
    enum
    {
        MIN_ZOOM_ZERO_MEGS = 24,
        AUTO_SELECT_ZOOM   = NUM_ZOOM_LEVELS
    };

    int m_iFirstZoom;  // Lowest supported zoom level
    int m_nDataZooms;  // # of zooms contained in the sprites
};


/////////////////////////////////////////////////////////////////////////////
// CConquerApp:
// See temp.cpp for the implementation of this class
//

typedef void( FNYIELDFUNC )( );

// CConquerApp inherits from CWinAppStub (no MFC). See winappstub.h.
#include <winappstub.h>
typedef CWinAppStub CConquerAppSuper;

class CConquerApp : public CConquerAppSuper
{
  public:
    CConquerApp( );
    ~CConquerApp( );

    void CreateMain( );
    void DisableMain( );
    void DestroyMain( );
    void DestroyExceptMain( );
    void ReadyToJoin( );
    void ReadyToCreate( );
    void StartCreateWorld( );
    void CreateNewWorld( unsigned uRand, AIinit* pAiData, int iSide, int iSideSize );
    void StartAi( );
    void LetsGo( );
    void CloseWorld( );
    void DestroyWorld( );
    void ClearWorld( );    // clean out existing game to load new game
    void NewWorld( );      // read in sprites etc, before load file
    void RestartWorld( );  // get it going again

    void ShowPlayerList( );

    BOOL LoadData( );

#ifdef BUGBUG
    void LoadVer( );        // load data from the RIF files
    void LoadMain( );       // main screen
    void LoadSfx( );        // for game
    void LoadMidi( );       // for game
    void LoadWav( );        // for game
    void LoadSprites( );    // for game
    void LoadOther( );      // for game
    void LoadLang( );       // language specific part for game
    void UnloadMain( );     // main screen
    void UnloadSfx( );      // for game
    void UnloadMidi( );     // for game
    void UnloadWav( );      // for game
    void UnloadSprites( );  // for game
    void UnloadOther( );    // for game
    void UnloadLang( );     // language specific part for game
#endif
    
    

    CZoomData* GetZoomData( ) const
    {
        ASSERT( m_ptrzoomdata.Value( ) );
        return m_ptrzoomdata.Value( );
    }

    BOOL SaveGame( CWnd* pPar );  // saves game
    BOOL SaveGame( CWndStub* pPar ) { return SaveGame( CWnd::FromHandle( pPar ? pPar->m_hWnd : NULL ) ); }

    void ScenarioStart( );        // set up a scenario
    BOOL ScenarioEnd( );          // is the scenario over?

    void Minimize( );
    void CloseApp( );
    BOOL AmInGame( ) { return ( m_bInGame ); }
    // LOAD-while-in-game crash #2 (mac2): TRUE only while CGame::LoadGame is tearing down +
    // rebuilding the world. During that window the hex/unit maps are RemoveAll'd/half-rebuilt,
    // so game-panel input events (CWndArea::OnMouseMove -> GetHit -> GetVisibleBuilding ->
    // IsVisible) must NOT be dispatched or they deref freed/dangling map state -> SIGSEGV.
    // AmInGame() stays TRUE through teardown (proven), so it can't gate this; this flag does.
    BOOL IsWorldTearingDown( ) { return ( m_bWorldTearingDown ); }
    void SetWorldTearingDown( BOOL b ) { m_bWorldTearingDown = b; }

    void PostIntro( );  // called when movie is over
    void InitCustomUI( );

    int    TextHt( ) const { return ( m_iCharHt ); }
    int    TextWid( ) const { return ( m_iCharWid ); }
    HFONT TextFont( ) { return ( m_Fnt ); }       // Phase 4c prep: was CFont&
    HFONT RDFont( ) { return ( m_FntRD ); }       // R&D desc
    HFONT DescFont( ) { return ( m_FntDesc ); }   // bldg/veh desc
    HFONT CostFont( ) { return ( m_FntCost ); }   // bldg/veh cost win

                                                  // BUGBUG	int		ListHt () const				{return (m_iUnitListHt);}

    int                      GetFirstZoom( ) const { return m_iFirstZoom; }     // Start zoom level (0 or 1)
    int                      GetNumDataZooms( ) const { return m_nDataZooms; }  // # zoom levels in enations.dat sprites
    BOOL                     UseZoom0( ) const { return m_bUseZoom0; }
    BOOL                     Have24Bit( ) const { return m_bHave24; }
    BOOL                     Use8Bit( ) const { return m_bUse8Bit; }
    BOOL                     IsShareware( ) const { return m_bShareware; }
    BOOL                     IsSecondDisk( ) const { return m_bSecondDisk; }
    BOOL                     HaveWAV( ) const { return m_bWAV; }
    int                      GetRifVer( ) const { return m_iRifVer; }
    BOOL                     RequireCD( ) const { return m_iRequireCD; }
    BOOL                     HaveMultVoices( ) const { return m_iMultVoices; }
    BOOL                     HaveIntro( ) const { return m_iHaveIntro; }
    CMusicPlayer::MUSIC_MODE GetMode( ) const { return m_mMode; }
    int                      GetCpuSpeed( ) const { return m_iCpuSpeed; }
    int                      GetCdSpeed( ) const { return m_iCdSpeed; }


    void Log( char const* pText );

    // Phase 4c prep: replace AfxRegisterWndClass — same semantics (idempotent
    // registration of a WNDCLASS), but no MFC dependency.
    static LPCTSTR EnRegisterWndClass( LPCTSTR pszName, UINT style,
                                       HCURSOR hCursor = NULL,
                                       HBRUSH hbrBackground = NULL,
                                       HICON hIcon = NULL )
    {
        WNDCLASS wc;
        HINSTANCE hInst = ::GetModuleHandle( NULL );
        if ( ::GetClassInfo( hInst, pszName, &wc ) )
            return pszName;  // already registered, dedupe
        memset( &wc, 0, sizeof( wc ) );
        wc.style         = style;
        // Route through CWndStub::StaticWndProc so virtuals (OnCreate, OnPaint,
        // etc.) actually fire. Without this, WM_* messages would go straight
        // to DefWindowProc and our handlers never run.
        wc.lpfnWndProc   = &CWndStub::StaticWndProc;
        wc.hInstance     = hInst;
        wc.hCursor       = hCursor;
        wc.hbrBackground = hbrBackground;
        wc.hIcon         = hIcon;
        wc.lpszClassName = pszName;
        ::RegisterClass( &wc );
        return pszName;
    }

    // Phase 4c prep: shadow CWinApp::LoadIcon / LoadStandardCursor with thin Win32
    // wrappers. Same signatures the codebase already calls (`theApp.LoadIcon(IDI_MAIN)`,
    // `theApp.LoadStandardCursor(IDC_ARROW)`), but routes through ::LoadIcon /
    // ::LoadCursor directly instead of MFC's CWinApp implementation in mfc140.dll.
    HICON   LoadIcon( LPCTSTR lpszResourceName ) const
        { return ::LoadIcon( m_hInstance, lpszResourceName ); }
    HICON   LoadIcon( UINT nIDResource ) const
        { return ::LoadIcon( m_hInstance, MAKEINTRESOURCE( nIDResource ) ); }
    HCURSOR LoadStandardCursor( LPCTSTR lpszCursorName ) const
        { return ::LoadCursor( NULL, lpszCursorName ); }
    HCURSOR LoadCursor( LPCTSTR lpszResourceName ) const
        { return ::LoadCursor( m_hInstance, lpszResourceName ); }
    HCURSOR LoadCursor( UINT nIDResource ) const
        { return ::LoadCursor( m_hInstance, MAKEINTRESOURCE( nIDResource ) ); }

    // Overrides
    enum class StartupResult { Ready, Stopped, Failed };
    StartupResult InitializeGame( );
    BOOL InitInstance( ) override { return InitializeGame( ) == StartupResult::Ready; }
    int  ExitInstance( );
    int  Run( );
    BOOL BaseYield( );
    BOOL FullYield( );

    void GraphicsEnginePump( );
    // dwBudgetMs 0 = drain to empty (original semantics). A nonzero budget
    // time-boxes the drain so a message storm (game-start unit creation:
    // ~70 units x N players, each veh_new fanning out to every AI) can't hold
    // one frame for 30-45s — the pump renders, then resumes draining next
    // iteration. FIFO order and processing are unchanged; only how many land
    // per frame.
    void ProcessAllMessages( DWORD dwBudgetMs = 0 );
    void RenderScreens( );
    void _RenderScreens( );

    BOOL YieldAndRenderEvent( );
    BOOL YieldAndRenderNoEvent( );
    BOOL CheckYield( );
    BOOL m_bUseEvents;

    HINSTANCE m_hLibLang;     // localized resources
    int       m_iLangCode;    // language
    int*      m_piLangAvail;  // languages available
    int       m_iNumLang;

    void SetLanguage( int iCode );
    int  GetLanguage( ) const;

    CDlgChatAll* GetDlgChat( );
    void         CloseDlgChat( );

    //{{AFX_MSG(CConquerApp)
    //}}AFX_MSG
    DECLARE_MESSAGE_MAP( )


  public:
    std::string m_sOs;
    std::string m_sNet;
    std::string m_sRif;
    std::string m_sVideo;
    std::string m_sSound;
    std::string m_sSoundVer;
    std::string m_sSpeed;
    int         m_iRestoreRes;
    int         m_iOldWidth;
    int         m_iOldHeight;
    int         m_iOldDepth;

    std::string m_sAppName;  // the name of the application
    std::string m_sClsName;  // main window (for finding 1st instance)
    std::string m_sWndCls;   // CWnd class for pop-up windows

    std::string m_sResIni;   // the [1024x768] for the ini file
    int     m_iScrnX;    // screen width
    int     m_iScrnY;    // screen height
    int     m_iCol1;     // default positions for windows (left of area)
    int     m_iCol2;     // right of area
    int     m_iRow1;     // top of chat
    int     m_iRow2;     // top of advisor
    int     m_iRow3;     // top of button bar
    int     m_iRow4;     // top of drop-down (on right)

    BOOL    m_bPauseOnAct;
    BOOL    m_bSetSysColors;
    BOOL    m_bSubClass;
    std::string m_sCdFile;         // file to check for to insure CD in

    char         m_szMapBPS[4];    // either "08" or "24"
    char         m_szOtherBPS[4];  // either "08" or "24"
    CColorFormat m_MapClrFmt;
    CColorFormat m_OtherClrFmt;

    FILE* m_pLogFile;  // for tracking loading (Phase 4c prep — was CFile*)

    int FlatDimen( ) const { return ( m_iBtnBevel ); }
    int BevelDimen( ) const { return ( m_iBtnBevel ); }

    // windows used while playing
    CWndWorld         m_wndWorld;     // the world map window
    CWndComm          m_wndChat;      // the chat & e-mail window
    CWndBar           m_wndBar;       // the button bar window
    CWndListBuildings m_wndBldgs;     // the buildings listbox
    CWndListVehicles  m_wndVehicles;  // the vehicles listbox
    // CDlgFile removed (Phase 2d) — SDL2FileDialog is the sole replacement.
    // CDlgResearch removed (Phase 2d) — SDL2ResearchDialog is the sole replacement.

    CWndMain      m_wndMain;       // the main window - first created, last destroyed
    // CDlgMain m_pdlgMain removed (Phase 2d) — SDL2MainMenu is the sole path.
    CCreateBase*  m_pCreateGame;   // holder for creating game data & dialogs
    // CWndMovie m_wndMovie removed (Phase 2d) — SDL2VideoPlayer is the sole path.
    CWndCredits   m_wndCredits;    // playing credits
    // CDlgPlyrList removed (Phase 2d) — replaced by SDL2PlayerListDialog (modal).
    CWndCutScene  m_wndCutScene;
    // CDlgChatAll m_pdlgChat removed (Phase 2d) — chat.cpp excluded from build.

    // Phase 8C: SDL2 rendering window
    std::shared_ptr<GameWindow> m_gameWindow;

    // SDL2 main menu (replaces CDlgMain)
    std::unique_ptr<SDL2MainMenu> m_sdlMainMenu;

    CDlgPause* GetDlgPause( );

    HACCEL GetAccel( ) const { return m_hAccel; }

  protected:
    CDlgPause* m_pdlgPause;  // when game paused

    int   m_iCharHt;         // standard font we use
    int   m_iCharWid;
    int   m_iBtnBevel;
    HFONT m_Fnt = NULL;                  // Phase 4c prep: was CFont
    HFONT m_FntRD = NULL;                // cost font (descriptions in dialogs)
    HFONT m_FntDesc = NULL;              // cost font (descriptions in dialogs)
    HFONT m_FntCost = NULL;              // cost font (descriptions in dialogs)

    BOOL                     m_bInGame;  // we're in a game
    BOOL                     m_bWorldTearingDown;  // in CGame::LoadGame teardown+rebuild (gates game-panel events)
    BOOL                     m_bTimeLimit;
    CMusicPlayer::MUSIC_MODE m_mMode;    // music mode

    HACCEL m_hAccel;                     // global accelerators

    DWORD m_dwNextRender;                // time to next 24th of a second
    DWORD m_dwMaxNextRender;             // time to next 24th + 1/12 (max we wait)

    Ptr<CZoomData> m_ptrzoomdata;

    int  m_iFirstZoom;   // Lowest supported zoom level
    int  m_nDataZooms;   // # of zooms contained in the sprites
    int  m_bHave24;      // TRUE if have 24-bit art in RIF
    int  m_bShareware;   // TRUE if shareware version
    int  m_bSecondDisk;  // TRUE if second (friend) disk
    int  m_bWAV;         // TRUE if have digital audio (always have MIDI)
    int  m_iRifVer;      // RIF version number
    int  m_iRequireCD;   // must have CD
    int  m_iMultVoices;  // has multiple voices
    int  m_iHaveIntro;   // has intro
    BOOL m_bUse8Bit;     // must use 8-bit art
    BOOL m_bUseZoom0;    // load zoom 0
    int  m_iCpuSpeed;    // a P/133 should return 133
    int  m_iCdSpeed;     // a 4X CD should return 4
    MSG  m_msgCur;       // current window message?

    BOOL PreTranslateMessage( MSG* pMsg );


#ifdef _DEBUG
  public:
    virtual void AssertValid( ) const;
#endif
};


// CDlgStackDump removed (exception-stack dialog with no live callers)

extern CConquerApp theApp;

#endif
