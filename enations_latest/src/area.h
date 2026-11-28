//---------------------------------------------------------------------------
//
//	Copyright (c) 1995, 1996. Windward Studios, Inc.
//	All Rights Reserved.
//
//---------------------------------------------------------------------------


#ifndef __AREA_H__
#define __AREA_H__

#include "ui.h"

// area.h : header file
//

const int NUM_AREA_BUTTONS = 17;
const int NUM_STATUS_TEXT = 2;
const int MIN_TEXT_WID = 20;						// first status is this length, second at least this
const int AREA_BTN_HT = 38;							// height of button backdrop
const int AREA_TEXT_HT = 28;						// height of text backdrop

const int AREA_BTN_X_SKIP = 4;					// x skip between buttons
const int AREA_BTN_Y_START = 4;					// where buttons start on the background

// #38 DRAG-PLACE: the most build sites one Shift+drag may lay down. A cap, not a budget
// the player should feel - 64 footprints is a line a third of the way across the map for
// a 2x2 - but a wild drag must not be able to queue hundreds of orders on one crane or
// make the preview pass walk an unbounded list, and a fixed array costs the drag nothing.
const int MAX_DRAG_PLACE = 64;


class CWndInfo;
class CWndOrders;
class CWndListUnits;
class CWndWorld;
class CAreaList;
class SDL2UnitInfoPanel;



/////////////////////////////////////////////////////////////////////////////
// CWndUnitStat window

class CWndUnitStat : public CWndStatBar
{
friend class CUnit;
// Construction
public:
						CWndUnitStat ();
		void		SetUnit (CUnit * pUnit);
		CUnit *	GetUnit () const { return m_pUnit; }
		void		SetText (char const * pStr, CStatInst::IMPORTANCE iImp);
		void		UpdateStat ();

	// Generated message map functions
protected:

	//{{AFX_MSG(CWndUnitStat)
	afx_msg void OnPaint();
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	//}}AFX_MSG
	DECLARE_MESSAGE_MAP()

	CUnit *				m_pUnit;		// unit it is drawing for
};


/////////////////////////////////////////////////////////////////////////////
// CWndArea window

class CWndAreaStatic : public CWndBase
{
friend class CWndArea;
public:
			CWndAreaStatic ();
			~CWndAreaStatic ();

	BOOL			PreCreate ();
	BOOL			OnCommand (WPARAM wParam, LPARAM lParam);
	void			SizeStatus ();
	void			EnableButton (int ID, BOOL bEnable);
	void			ShowButton (int ID, BOOL bShow);
	void			UpdateStat () { m_wndStat.UpdateStat (); }

	void			SetStatusText (char const * pStr, CStatInst::IMPORTANCE iImp) { m_wndStat.SetText (pStr, iImp); }
	void			EnableBar (BOOL bEnable)
												{ m_iNumStatusText = bEnable ? NUM_STATUS_TEXT - 1 : NUM_STATUS_TEXT; }

protected:
	//{{AFX_MSG(CWndAreaStatic)
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnPaint();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg LRESULT OnChildMouseMove (WPARAM wParam, LPARAM lParam);
	//}}AFX_MSG
	DECLARE_MESSAGE_MAP()

			int						m_iXmin = 0;
			int						m_iYmin = 36;   // bar height fallback; PreCreate overwrites
			int						m_iStatusStrt = 0;
			int						m_iStatusCraneStrt = 0;
			int						m_iStatusNoCraneStrt = 0;
			int						m_iNumStatusText = 0;

			CBmButton			m_Btns [NUM_AREA_BUTTONS];
			CWndUnitStat	m_wndStat;								// unit status

			// SDL2 panel for composited rendering
			class SDL2Panel* m_sdlPanel = nullptr;
			class SDL2AreaBar* m_sdl2Bar = nullptr;  // Native SDL2 renderer
			void CaptureToPanel();  // Legacy capture (unused when m_sdl2Bar set)
};


/////////////////////////////////////////////////////////////////////////////
// CWndArea window

class CListUnits : public CList <CUnit *, CUnit *>
{
public:
			void		AddUnit (CUnit * pUnit, BOOL bDoList );
			void		RemoveUnit (CUnit * pUnit);
			void		RemoveAllUnits ( BOOL bDoList );
};


/////////////////////////////////////////////////////////////////////////////
// CWndArea window

class CWndArea : public CWndAnim
{
friend class CWndAreaStatic;
friend class CWndListUnits;
friend class CWndWorld;
friend class CAreaList;
friend class SDL2AreaBar;
// Construction
public:
	// for m_iMode
	enum { normal, normal_select, build_ready, build_loc, ask_tile, rocket_ready, rocket_pos, rocket_wait, veh_route, road_begin, road_set, repair_bldg };

	CWndArea ();
	~CWndArea ();

	BOOL		PreCreateWindow (CREATESTRUCT & cs);
	BOOL		OnCommand (WPARAM wParam, LPARAM lParam);
	void		GetClientRect( LPRECT lpRect ) const;
	void		SetStatusText (const char * psText = NULL, CStatInst::IMPORTANCE iImp = CStatInst::status)
																			{ m_WndStatic.SetStatusText (psText, iImp); }
	void		EnableButton (int ID, BOOL bEnable) { m_WndStatic.EnableButton (ID, bEnable); }
	void		ShowButton (int ID, BOOL bShow) { m_WndStatic.ShowButton (ID, bShow); }
	BOOL		IsButtonEnabled (int ID) const;

	void		SetButtonState ();
	void		SetMouseState ();
	void		BldgCurOff ();
	void		StatUnit (CUnit * pUnit);
	void		CheckZoomBtns ();
    void RequestSmoothZoom(float direction);
    bool IsZoomAnimating() const { return m_zoomDirection != 0; }
    float GetZoomVisualLevel() const;
    void UpdateSmoothZoom();
    // Smooth arrow-key scrolling: a tap glides a quarter screen (the original step),
    // a hold scrolls continuously and eases to a stop on release.
    void ArrowScrollKey(SDL_Scancode sc, bool down);
    void UpdateArrowScroll();
    unsigned char m_arrowHeld = 0;      // bit 0 L, 1 R, 2 U, 3 D
    float m_arrowRemX = 0.0f, m_arrowRemY = 0.0f;   // pixels still to glide
    float m_arrowFracX = 0.0f, m_arrowFracY = 0.0f; // sub-pixel carry
    unsigned int m_arrowLastMs = 0;
    unsigned int m_arrowEditGen = 0;                 // g_enEditKeyGen when an arrow went down
    void MapInputPoint(CPoint& point) const;
    void ReprojectZoomGestures(int oldZoom, int newZoom);
    float m_zoomTarget = -1.0f;
    int m_zoomDirection = 0;
    unsigned int m_zoomStart = 0;
    unsigned int m_zoomDuration = 180;
    float m_zoomFrom = 1.0f;
    int m_wheelAccum = 0;
    float m_wheelFraction = 0.0f;
    CPoint m_panRawPoint = CPoint(0, 0);
    bool m_panRawValid = false;
    CPoint m_zoomPointer = CPoint(0, 0);
    bool m_zoomPointerValid = false;
    void UpdatePointerFeedback(UINT flags, CPoint point, bool notifyBase);
    void UpdateSelectionRect(CPoint point);
    bool IsSelectionDrag(CPoint point) const;
    void UpdateSelectionDragRaw(int x, int y);
    bool m_selectionRawValid = false;
    bool m_selectionDragged = false;
    CPoint m_selectionRawStart = CPoint(0, 0);
    int m_selectionThresholdX = 1, m_selectionThresholdY = 1;
    void SetMouseStateAt(CPoint point);

	void		GiveUnits ( CPlayer * pPlyr );

	CWndStub *	_GetStatBar () { return &(m_WndStatic.m_wndStat); }

	void		GetPanAndVol (CUnit const * pUnit, int & iPan, int & iVol);
	void		SetDestAndSfx ( CVehicle * pVeh, CHexCoord const & hex );
	void		SetDestAndSfx ( CVehicle * pVeh, CSubHex const & sub );

	void		InvalidateSound () { m_bNewSound = TRUE; }
	void		UpdateSound ();

	CUnit *	GetStaticUnit () const { return m_WndStatic.m_wndStat.GetUnit (); }
	CUnit *	GetUnit () { return (m_pUnit); }
	CWndInfo *	GetInfo () { return (m_pWndInfo); }
	int			GetMode () const { return (m_iMode); }

	void		Create (CMapLoc const & ml, CUnit * pUnit, BOOL bFirst);
	// The tactical map needs smooth scrolling — keep it at the full frame rate
	// rather than the reduced rate used for the other game windows.
	bool		RendersEveryFrame () const override { return true; }
	void		ReRender ();
	void		DrawSelectionRect();
	void		DrawSelectionRectGpu();   // GPU split path: draws into m_dibSprite, no save/restore
	void		RestoreSelectionRect();
	void		DrawLineMove();           // preview of the drawn line + per-unit target dots
	void		DrawRouteWaypoints();     // subtle dotted lines through selected vehicles' queued route (Shift held)
	void		DoLineMove( CPoint ptEnd ); // distribute selected vehicles along the line

	// Weapon-range overlay: when set (by the building-info window's "Show Range"
	// toggle), the area map draws a red circle around that building each frame.
	static DWORD	s_dwShowRangeID;
	static void		SetShowRange( DWORD dwID ) { s_dwShowRangeID = dwID; }
	static DWORD	GetShowRange() { return s_dwShowRangeID; }
	void		DrawRangeCircle();        // red range circle for s_dwShowRangeID

	void		Draw();
	void		UnitDying (CUnit * pUnit);
	void		MaterialChange (CUnit const * pUnit);

	void		SelectNone () { m_lstUnits.RemoveAllUnits (TRUE); m_pUnit = NULL; }
	void		AddSelectUnit (CUnit * pUnit);
	void		SubSelectUnit (CUnit * pUnit);
	void		OnlySelectUnit (CUnit * pUnit);
	int			NumSelected () const { return m_lstUnits.GetCount (); }
	int			NumGiveable () const;
	void		GiveSelectedUnits ( CPlayer * pPlyr );

	void		InvalidateWindow (RECT * pRect = NULL);
	void		BuildOn (int iIndex);
	void		BuildWait ();
	void		SelectOff ();
	void		SetupStart ();
	void		SetupDone ();
	void		GotoOn (CVehicle *pUnit, int iMode, int iRouteType = 0, POSITION posRoute = 0);
	void		AttackOn (CVehicle *pUnit);
	void 		Center ( CMapLoc );
	void		Center (CUnit *pUnit);
	CAnimAtr &	GetAA () { return (m_aa); }

	void		PanByPixels (int dxPix, int dyPix);   // free-form scroll by a pixel delta (macOS trackpad two-finger pan)

	void		ReCenter ();
	void		InvalidateStatus ();
	CWnd *	GetExpand ();

	void		MarkUpdateRect( CRect const * );

	CHexCoord	ToBuildUL (CHexCoord & hexCur);
	int		GetBuildDir () const { return ((m_aa.m_iDir + m_iBuildDir) & 3); }

	// #38 DRAG-PLACE live preview, read by the SDL2 terrain overlay pass (through the
	// g_enDragPlace* free functions in area.cpp, so that TU does not have to include this
	// header). The state is the window's: one drag belongs to one area map.
	int			GetDragPlaceCount () const { return ((m_iMode == build_loc) && m_bBuildDrag ? m_nDragSites : 0); }
	CHexCoord	GetDragPlaceSite (int iOn) const { return (m_ahexDrag[iOn]); }	// footprint UL anchor
	BOOL		GetDragPlaceOk (int iOn) const { return (m_abDragOk[iOn] != 0); }	// passed BuildSiteVerdict
	void		GetDragPlaceSize (int & cx, int & cy) const { cx = m_iDragCx; cy = m_iDragCy; }

	static	std::string	sWndCls;

protected:
	CUnit * GetUnitOn (CSubHex & hex);
	void		CaptureMouse () { if (! m_bCapMouse) { if (!m_aa.m_sdlPanel) SetCapture (); m_bCapMouse = TRUE; } }
	void		ReleaseMouse () { if (m_bCapMouse) { if (!m_aa.m_sdlPanel) ReleaseCapture (); m_bCapMouse = FALSE; } }
	void		LoadStaticResources ();
	void		UnloadStaticResources ();
	void		ClrRoadIcons ();
	void		SetRoadIcons ( CHexCoord hex );

	void		PostNcDestroy ();

	// Generated message map functions
	//{{AFX_MSG(CWndArea)
	afx_msg void OnGetMinMaxInfo(MINMAXINFO FAR* lpMMI);
	afx_msg void OnSysCommand(UINT nID, LPARAM lParam);
	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg void OnPaint();
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnMove(int x, int y);
	afx_msg void OnDestroy();
	afx_msg void LastCombat ();
	afx_msg void ZoomIn ();
	afx_msg void ZoomOut ();
	afx_msg void TurnClock ();
	afx_msg void TurnCounter ();
	// Rotate the building/rocket footprint being planned by iStep (+1 = CW, -1 = CCW)
	// and refresh the placement preview. No-op outside build_ready/rocket_ready.
	// Backs the [ / ] hotkeys; Ctrl+RMB (OnRButtonDown) still rotates too.
	void RotateBuildDir ( int iStep );
	afx_msg void ResClicked ();
	afx_msg void StopUnit ();
	afx_msg void ResumeUnit ();
	afx_msg void CenterUnit ();
	afx_msg void DestroyUnit ();
	afx_msg void StopDestroyUnit ();
	afx_msg void CurLeft ();
	afx_msg void CurUp ();
	afx_msg void CurRight ();
	afx_msg void CurDown ();
	afx_msg void RoadUnit ();
	void         RoadOrRoute ();   // 'R' hotkey: crane -> build road, else -> set route
	afx_msg void CancelRoadUnit ();
	afx_msg void BuildUnit ();
	afx_msg void CancelBuildUnit ();
	afx_msg void RouteUnit ();
	afx_msg void UnloadUnit ();
	afx_msg void RetreatUnit ();
	afx_msg void RepairUnit ();
	afx_msg void OppoUnit ();
	afx_msg void CancelRepairUnit ();
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnRButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnRButtonDblClk(UINT nFlags, CPoint point);
	// Modern bindings (2026): MMB held = pan (drag + edge scroll). RMB = command.
	void OnMButtonDown(UINT nFlags, CPoint point);
	void OnMButtonUp(UINT nFlags, CPoint point);
public:
	// Dismiss the Shift+RMB unit-info tooltip (called from the global event pump so ANY
	// click, in any window, closes it; the open gesture re-shows it).
	void HideUnitInfo();
protected:
	// Issue the context command (move/attack/load/unload/repair) for the current
	// selection at `point` — the action half of the original OnLButtonUp, now
	// driven by the right button. Dispatches on m_uMouseMode (kept current by
	// SetMouseState on every mouse-move).
	void DoCommandAt(UINT nFlags, CPoint point);
	void ShiftQueueMove(CVehicle* pVeh, CSubHex const& sub);   // F2: Shift = append a one-shot route waypoint
	// #38 DRAG-PLACE. UpdateBuildDrag re-lays the candidate line for the cursor at `point`
	// (every mouse-move of the drag, and once more from the release so what is queued is
	// exactly what was previewed); EndBuildDrag drops the gesture and its preview.
	void		UpdateBuildDrag(CPoint point);
	void		EndBuildDrag();
	void StopRoute(CVehicle* pVeh);                          // manual move (normal/line) stops/overrides ANY route incl. loop/haul (BUGS.md #6)
	afx_msg void OnActivate(UINT nState, CWnd* pWndOther, BOOL bMinimized);
	afx_msg void OnLButtonDblClk(UINT nFlags, CPoint point);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
    afx_msg BOOL OnMouseWheel( UINT nFlags, short zDelta, CPoint pt );
	afx_msg void OnKeyUp(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);	
	afx_msg void OnCloseWin ();
	afx_msg void OnDeselect();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	//}}AFX_MSG
	DECLARE_MESSAGE_MAP()

	CArray <DWORD, DWORD> m_aSaveSel[10];

	int						m_iMode;			// mode we are in

	int						m_cx;					// client window size
	int						m_cy;

	CUnit *				m_pUnit;			// the unit this window displays
	unsigned 			m_uFlags;			// what we have in the selection list
	enum {veh = 0x01, crane = 0x02, bldg = 0x04, fac = 0x08, 
						attk = 0x10, carrier = 0x20, carryable = 0x40, land_repairable = 0x80,
						sea_repairable = 0x0100, repair = 0x0200, non_crane = 0x0400, truck = 0x0800,
						non_truck = 0x1000, loaded = 0x2000, non_carrier = 0x4000, veh_hurt = 0x8000,
						destroying = 0x010000, can_stop = 0x020000, boat = 0x040000, lc_carryable = 0x080000 };

	unsigned			m_uMouseMode;	// what a LMB will do
							enum { lmb_normal, lmb_nothing, lmb_attack, lmb_goto, lmb_select,
										lmb_repair_bldg, lmb_repair_self, lmb_load, lmb_unload, lmb_line };

	CRect					m_selRect;
	CPoint				m_selOrig;

	// Line movement (drawn formations): RMB-drag with 2+ units selected
	// distributes them along the drawn line. See OnMouseMove / OnRButtonUp.
	BOOL					m_bLineMove;			// current RMB drag is a line-move (not a click command)
	CPoint				m_lineEnd;				// live end of the line during the drag (client px)
	BOOL					m_bCapMouse;	// have we captured the mouse?
	CWndInfo *		m_pWndInfo;		// tooltip window (MFC, legacy)
	SDL2UnitInfoPanel* m_pSdlInfo;	// SDL2 tooltip replacement

	CListUnits		m_lstUnits;
	BYTE *				m_pSelUnder;	// pixels under the selection box

	int						m_iXmin;
	int						m_iYmin;
	CWndAreaStatic m_WndStatic;	// the static window holding the buttons

	CAnimAtr			m_aa;
	int						m_iBuild;			// the index of the building picking a site for
	int						m_iFound;			// foundcost return
	int						m_iBuildDir;	// direction to build in
	int						m_iRouteType;	// route type to add
	POSITION			m_posRoute;				// route item to add after

	CHexCoord *		m_phexRoadPath;					// road const path
	CSprite * *		m_ppUnderSprite;				// sprite road const icon replaced
	int						m_iNumRoadHex;					// how many items in above arrays

	BOOL					m_bUpdateAll;
	BOOL					m_bNewSound;

	BOOL					m_bPanBtnDown;	// TRUE while the pan button (MMB) is held
	BOOL					m_bPanEdgeMode;	// pan mode LOCKED at MMB-press: TRUE = edge-band scroll (pressed in the outer 1/8 band), FALSE = drag-pan ("grab"). One or the other for the whole hold, never both (operator: a drag started center then moved to the edge fired both at once)
	BOOL					m_bRmbCmdDown;	// TRUE while the RMB is held arming a command/line-move
	BOOL					m_bRmbShift;	// Shift state captured at RMB-PRESS (queue vs replace; survives a Shift release before button-up) — lets Shift+drag be a QUEUED line-move
	BOOL					m_bNewPos;
	CPoint				m_ptRMDN;			// point RMB was pressed at (command/line-move origin)
	CPoint				m_ptRMB;			// last pan point (MMB drag-pan delta basis)
	CPoint				m_ptLMB;			// point moved from with LMB
	int						m_iMoveCur;		// which move cur


	CHexCoord			m_hexRoadStart;//where the road starts

	// #38 DRAG-PLACE (Shift+LMB-drag in build_loc lays a line of the armed building).
	// m_hexDragDn is the CURSOR hex the press landed on, stored raw (not as an anchor) so
	// every update re-derives the anchors from the facing and footprint then current, and
	// so the line does not move when the view pans or zooms under it. The sites ARE those
	// anchors, m_abDragOk their BuildSiteVerdict verdicts, and m_iDragCx/Cy the footprint
	// size (dir-swapped, as the cursor is) that both the spacing and the preview use.
	// Fixed arrays: the preview pass must not allocate, and the line is re-laid on every
	// mouse-move of the drag.
	//
	// NOTE: rotating the footprint ([ / ]) mid-drag CANCELS the gesture rather than
	// re-laying it - RotateBuildDir refreshes the preview through OnMouseMove(0, pt), and
	// a synthetic move with no button or Shift in its flags is exactly what EndBuildDrag
	// keys off. Nothing is queued, and the next press starts a fresh line.
	BOOL					m_bBuildDrag;
	CHexCoord			m_hexDragDn;
	CHexCoord			m_ahexDrag[MAX_DRAG_PLACE];
	BYTE					m_abDragOk[MAX_DRAG_PLACE];
	int						m_nDragSites;
	int						m_iDragCx;
	int						m_iDragCy;
	CColorBuffer		m_colorbuffer;

	CScrollBar			m_scrollbarH;
	CScrollBar			m_scrollbarV;
	BOOL					m_bScrollBars;

	static LRESULT CALLBACK MouseProc (int  nCode, WPARAM  wParam,	LPARAM  lParam);

	// this is all global stuff that all the windows can share
	static	int						m_iCount;			// count of windows using this

	static	HHOOK					m_hhk;

	static	std::string			m_sHelp;			// help in normal mode
	static	std::string			m_sHelpBuild;	// what to build
	static	std::string			m_sHelpRoad;	// help when building a road
	static	std::string			m_sHelpCantBuild[9];
	static	std::string			m_sHelpRMB;		// help when the RMB button is down
	static	std::string			m_sHelpOkFarm;
	static	std::string			m_sHelpBadFarm;
	static	std::string			m_sHelpNoFarm;
	static	std::string			m_sHelpOkMine;
	static	std::string			m_sHelpBadMine;
	static	std::string			m_sHelpNoMine;

	static	HCURSOR				m_hCurReg;		// standard cursor
	static	HCURSOR				m_hCurGoto[4];// cursor to send vehicle
	static	HCURSOR				m_hCurWait;		// waiting for ownership of tiles
	static	HCURSOR				m_hCurStart;	// waiting for path to be found
	static	HCURSOR				m_hCurRoadBgn[4]; // haven't started the road yet
	static	HCURSOR				m_hCurRoadSet[4];// laying out the road
	static	HCURSOR				m_hCurTarget[4];	// a targeting cursor
	static	HCURSOR				m_hCurSelect[4];	// select a unit
	static	HCURSOR				m_hCurRoute;	// set a route
	static	HCURSOR				m_hCurMove[9];		// move the screen
	static	HCURSOR				m_hCurLoad[4];		// load unit in vehicle
	static	HCURSOR				m_hCurUnload[4];	// unload unit in vehicle
	static	HCURSOR				m_hCurRepair;	// repair vehicle/bldg
	static	HCURSOR				m_hCurNoRepair;// not on a bldg we can repair

	static	CFont					m_fntInfo;		// font for info window
	static	CBrush				m_brInfo;			// info window
};


// tracks area maps
class CAreaList : public CList <CWndArea *, CWndArea *>
{
public:
	CAreaList ();

	void					EnableWindows ( BOOL bEnable );
	void					AddWindow (CWndArea *);
	void					DestroyWindow (CWndArea *);
	void					DestroyAllWindows ();
	void					SelectOff ();
	void					XilDiscovered ();
	void                    ToggleResourceOverlay () { SetResourceOverlay( !m_bShowRes ); }
	int						GetNumWindows ();
	CWndArea *		BringToTop ();
	CWndArea *		GetTop ();
	void					SetTopArea (CWndArea * p) { m_pTopArea = p; }	// SDL2: track focused area window
	void					MoveSizeToNew ( int xOld, int yOld );
	void					ClampToRow3 ();	// keep maps above the toolbar (m_iRow3)

	void					UnitDying (CUnit * pUnit);
	void					MaterialChange (CUnit const * pUnit) const;

	void					InvalidateStatus (CUnit const * pUnit) const;

	void					SetLastAttack ( CHexCoord const & _hex );
	CHexCoord &		GetLastAttack ( ) { return m_hexLastCombat; }
	BOOL					HaveAttack () const { return m_bLcSet; }

protected:
	void                    SetResourceOverlay( BOOL show );
	BOOL                    m_bShowRes = FALSE;
	CHexCoord			m_hexLastCombat;
	BOOL					m_bLcSet;
	CWndArea *		m_pTopArea = nullptr;	// SDL2: last-focused area window (GetTop)
};


/////////////////////////////////////////////////////////////////////////////
// CWndInfo window

class CWndInfo : public CWndBase
{
// Construction
public:
	CWndInfo();

	CWndInfo *	Create (CPoint & pt, CUnit * pUnit, CWndArea * pPar);

	CUnit * GetUnit () { return (m_pUnit); }

// Attributes
public:

// Operations
public:
	void		Refigure ();

// Overrides
	// ClassWizard generated virtual function overrides
	//{{AFX_VIRTUAL(CWndInfo)
	//}}AFX_VIRTUAL

// Implementation
public:
	virtual ~CWndInfo();

	// Generated message map functions
protected:
	int		FigureHt ();

	//{{AFX_MSG(CWndInfo)
	afx_msg void OnPaint();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	//}}AFX_MSG
	DECLARE_MESSAGE_MAP()

	CUnit *		m_pUnit;

	CDIB *		m_pdib;		// scratch DIB for building up image in paint
};

/////////////////////////////////////////////////////////////////////////////


extern CAreaList theAreaList;


#endif
