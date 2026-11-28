#pragma once

#include <string>
#include <functional>
#include <cstdint>
#include "SDL2DisplayMetrics.h"

struct SDL_Surface;
struct SDL_Rect;
struct SDL_Window;
union SDL_Event;

// Lightweight rectangular region of the SDL2 window surface.
// Each game "window" (CWndArea, CWndWorld, CWndBar) becomes a panel.
// The panel owns its own backbuffer surface; the compositor blits
// all panels to the window surface in z-order each frame.
//
// Panels can optionally be movable/resizable with a title bar.

class SDL2Panel {
public:
    SDL2Panel(const std::string& name, int x, int y, int w, int h, int zOrder = 0);
    ~SDL2Panel();

    // Non-copyable
    SDL2Panel(const SDL2Panel&) = delete;
    SDL2Panel& operator=(const SDL2Panel&) = delete;

    // Blit this panel's backbuffer onto the window surface at our position.
    // If movable, also renders title bar and resize border.
    void Render(SDL_Surface* windowSurface);
    void RenderNativeUi(SDL_Surface* output);

    // Route an SDL event to this panel (hit-test first)
    // Returns true if the event was consumed
    bool HandleEvent(SDL_Event& event);

    // Hit-test: is the given screen-space point inside this panel?
    // If movable, includes the title bar area.
    bool HitTest(int screenX, int screenY) const;

    // Dirty tracking
    void SetDirty() { m_dirty = true; }
    bool IsDirty() const { return m_dirty; }
    void ClearDirty() { m_dirty = false; }

    void Invalidate();

    // Visibility. For a detached panel this also shows/hides its OS window.
    void SetVisible(bool visible);
    bool IsVisible() const { return m_visible; }

    // Z-order (lower = further back, higher = closer to viewer)
    void SetZOrder(int z) { m_zOrder = z; }
    int  GetZOrder() const { return m_zOrder; }

    // Position and size (content area, not including title bar)
    void SetPosition(int x, int y);
    void SetSize(int w, int h);
    void SetRect(int x, int y, int w, int h);

    int GetX() const { return m_x; }
    int GetY() const { return m_y; }
    int GetWidth() const { return m_width; }
    int GetHeight() const { return m_height; }
    int GetLayoutWidth() const { return m_uiScaled ? SDL2DisplayMetrics::InverseEdge(m_width, m_displayMetrics.WindowScaleX()) : m_width; }
    int GetLayoutHeight() const { return m_uiScaled ? SDL2DisplayMetrics::InverseEdge(m_height, m_displayMetrics.WindowScaleY()) : m_height; }
    double GetUiPixelScale() const { return m_uiScaled ? m_displayMetrics.pixelScale : 1; }
    double GetUiWindowScale() const { return m_displayMetrics.WindowScaleY(); }
    int WindowHeightForLayout(int height) const { return m_displayMetrics.WindowY(height); }
    int LayoutLocalX(int x) const { return SDL2DisplayMetrics::InverseEdge(x * m_displayMetrics.densityX, m_displayMetrics.pixelScale); }
    int LayoutLocalY(int y) const { return SDL2DisplayMetrics::InverseEdge(y * m_displayMetrics.densityY, m_displayMetrics.pixelScale); }
    void EnableUiScaling() { m_uiScaled = true; m_uiDesignWidth = m_width; m_uiDesignHeight = m_height; }
    bool HasUiScaling() const { return m_uiScaled; }
    void SetHostGameWindow(class GameWindow* host) { m_hostGameWindow = host; }
    void RefreshDisplayMetrics();
    void ResetPresentationResources();
    void ForgetRelatedPanel(SDL2Panel* panel) {
        if (m_uiParent == panel) m_uiParent = nullptr;
        if (m_bottomChromePanel == panel) m_bottomChromePanel = nullptr;
    }
    int Chrome(int units) const { return (int)std::lround(units * m_displayMetrics.WindowScaleY()); }

    // Access the backbuffer surface
    SDL_Surface* GetSurface() const { return m_surface; }

    // Name/title
    const std::string& GetName() const { return m_name; }
    void SetTitle(const std::string& title) { m_title = title; }

    // Window management
    void SetMovable(bool m) { m_movable = m; }
    bool IsMovable() const { return m_movable; }
    void SetResizable(bool r) { m_resizable = r; }
    bool IsResizable() const { return m_resizable; }
    bool IsDragging() const { return m_dragging; }
    bool IsResizing() const { return m_resizing; }
    // True while the user is actively moving/resizing this panel — whether it's a
    // composited panel or a detached own-window. Used to lift the gameplay render
    // throttle so the drag tracks smoothly.
    bool IsInteracting() const { return m_dragging || m_resizing || m_dDragging || m_dResizing; }

    // Title bar height. Movable panels draw their own purple title bar in BOTH
    // composited and detached (own borderless OS window) modes — detached game
    // windows are borderless so we render the chrome ourselves, the OS only
    // handles the drag/resize via SDL_SetWindowHitTest.
    int GetTitleBarHeight() const { return m_movable ? Chrome(TITLE_BAR_HT) : 0; }

    // Total rect including title bar
    int GetTotalY() const { return m_y - GetTitleBarHeight(); }
    int GetTotalHeight() const { return m_height + GetTitleBarHeight(); }

    // Event handler callback
    using EventCallback = std::function<bool(SDL_Event& event, int localX, int localY)>;
    void SetEventCallback(EventCallback cb) { m_eventCallback = std::move(cb); }

    // Resize callback (called when user resizes the panel)
    using ResizeCallback = std::function<void(int newW, int newH)>;
    void SetResizeCallback(ResizeCallback cb) { m_resizeCallback = std::move(cb); }
    void InvokeResizeCallback(int w, int h) { if (m_resizeCallback) m_resizeCallback(w, h); }

    // Move callback (called whenever the panel's position or size changes).
    // Used to keep the backing hidden MFC window glued under the visible panel
    // so ScreenToClient-based selection/hit-testing stays aligned wherever the
    // panel is dragged (including onto other monitors when detached).
    // Args are the panel's CONTENT rect in panel-local (compositor) coords.
    using MoveCallback = std::function<void(int x, int y, int w, int h)>;
    void SetMoveCallback(MoveCallback cb) { m_moveCallback = std::move(cb); }
    void InvokeMoveCallback() { if (m_moveCallback) m_moveCallback(m_x, m_y, m_width, m_height); }

    // Close callback (called when user clicks title bar close button)
    using CloseCallback = std::function<void()>;
    void SetCloseCallback(CloseCallback cb) { m_closeCallback = std::move(cb); }
    void SetClosable(bool c) { m_closable = c; }

    // Detached window support — panel gets its own OS-level SDL_Window
    // so it can be dragged to other monitors.
    void Detach(class GameWindow* mainWin);  // Create own SDL_Window, owned by main
    void Detach(SDL_Window* ownerWindow);    // Create own SDL_Window, owned by given window
    void Attach(class GameWindow* mainWin = nullptr); // Destroy own window, return to compositor
    bool IsDetached() const { return m_ownWindow != nullptr; }
    // T0b/T1: true when this detached window presents via its own SDL_Renderer
    // (the GPU present path). Used to gate the T1 terrain/sprite layer split.
    bool HasOwnRenderer() const { return m_ownRenderer != nullptr; }
    SDL_Renderer* GetOwnRenderer() const { return m_ownRenderer; }   // for per-renderer terrain/sprite ctx select
    SDL_Window* GetOwnWindow() const { return m_ownWindow; }
    static bool GpuDirtyEnabled();   // Item 5 kill-switch (env EN_DIRTY)

    // True for the GPU-terrain gameplay window (its own renderer + a terrain
    // CAnimAtr). Such a panel must re-present EVERY frame so animated water keeps
    // cycling even when the scene is otherwise static — the compositor's
    // dirty-gate (which spares idle list windows) would otherwise freeze it.
    bool HasGpuTerrain() const { return m_ownRenderer != nullptr && m_terrainAA != nullptr; }
    // The condition under which RenderDetached composites from the sprite layer and
    // never reads m_surface. Defined in the .cpp so the header need not pull in SDL2Terrain.h.
    bool PresentsGpuTerrain() const;
    bool CanSmoothZoom();
    bool EnsureZoomOverlay(SDL_Surface* source);
    void CaptureSoftwareMarquee(bool visible);
    SDL_Surface* GetSoftwareMapSurface(bool refresh = false, bool snapshot = false);
    void SetMapZoomScale(float scale) { m_mapZoomScale = scale; if (scale <= 1.0f) m_zoomPresentationFailed = false; SetDirty(); }
    float GetMapZoomScale() const { return m_mapZoomScale; }
    float GetPresentedMapZoomScale() const { return m_zoomPresentationFailed ? 1.0f : m_mapZoomScale; }
    DWORD GetLastRenderMs() const { return m_lastRenderMs; }

    // T2: the area panel hands us its CAnimAtr so PresentOwn can draw the GPU
    // terrain mesh for its window. nullptr = not a terrain window.
    void SetTerrainAnimAtr( const class CAnimAtr* aa ) { m_terrainAA = aa; }
    uint32_t    GetOwnWindowID() const { return m_ownWindowID; }

    // Optional chrome panel composited along the bottom of this detached window
    // (the area-map button bar). In the GPU-terrain path RenderDetached builds
    // the overlay from the sprite-layer surface only, so the bar — which lives in
    // m_surface — would otherwise be dropped. Drawn as opaque chrome each present.
    void SetBottomChromePanel( SDL2Panel* p ) { m_bottomChromePanel = p; if (p) p->m_uiParent = this; }

    // Render to own detached window (called by compositor for detached panels)
    void RenderDetached();

    // Called by the compositor when the OS moved this panel's detached window
    // (title-bar drag, possibly across monitors). Updates the stored content
    // origin and remembers the placement so the window reopens where the user
    // left it.
    void OnOwnWindowMoved();

    // Forget ALL remembered window placements (process-wide). Used by the
    // "Reset Windows" command so windows stop reopening at their saved spots.
    static void ResetAllPlacements();

    // Suppress syncing position/size to OS window (used during temp coordinate swaps)
    void SuppressWindowSync(bool s) { m_suppressSync = s; }

    // Handle event for detached panel (coords already in content-local space)
    bool HandleDetachedEvent(SDL_Event& event, int localX, int localY);

    // Manual edge/corner resize for the borderless own-window (SDL won't OS-resize
    // a borderless window reliably). Returns true if the event was consumed.
    bool HandleDetachedResize(SDL_Event& event);
    bool IsDetachedResizing() const { return m_dResizing; }

    // Manual title-bar drag for the borderless own-window. Previously the title
    // bar was OS-draggable (SDL_HITTEST_DRAGGABLE), but that hands the move to
    // the Windows modal move loop, which blocks the app's main loop so the game
    // stops rendering until the drag ends. Driving the move ourselves (global
    // mouse delta -> SDL_SetWindowPosition) keeps the render loop running.
    // Returns true if the event was consumed.
    bool HandleDetachedDrag(SDL_Event& event);
    bool IsDetachedDragging() const { return m_dDragging; }

    // Title bar matches the original Enemy Nations caption art (caption2.d24 is
    // 24px tall); the system buttons (winbtn.d24) are 14x14 glyphs in 16px cells.
    static const int TITLE_BAR_HT = 24;
    static const int CLOSE_BTN_SIZE = 16;
    static const int RESIZE_BORDER = 6;
    static constexpr int MIN_WIDTH = 80;
    static const int MIN_HEIGHT = 60;
    // Caption buttons (minimize / maximize / close), right-aligned. Sized to the
    // game's 14x14 system-button art with a little breathing room.
    static const int TITLE_BTN_W = 16;
    static const int TITLE_BTN_H = 16;

    // Title-bar caption button ids (return of HitTestTitleButton).
    enum { TB_BTN_NONE = 0, TB_BTN_MIN = 1, TB_BTN_MAX = 2, TB_BTN_CLOSE = 3 };

private:
    void CreateSurface();
    void FreeSurface();
    // Draw the purple Enemy-Nations-style title bar (gradient + caption text +
    // min/max/close buttons) into `dst` with its top-left at (x, y), width w.
    void DrawTitleBar(SDL_Surface* dst, int x, int y, int w);
    void DestroyOwnWindow();

    // Which caption button (if any) is at screen/window point (sx, sy), using
    // the panel's current (m_x, m_y) title-bar frame. Returns a TB_BTN_* id.
    int HitTestTitleButton(int sx, int sy) const;

    // Detached-window placement memory (keyed by panel name). RememberPlacement
    // records the current OS-window rect; RestoreSavedPlacement re-applies a
    // remembered rect when the window is (re)shown. Together these give every
    // in-game window the same "reopens where you left it" behavior, even for
    // windows that are destroyed and later recreated (e.g. area maps).
    void RememberPlacement();
    void RestoreSavedPlacement();

    // Determine resize edge at screen point (0=none, 1-8 = N,NE,E,SE,S,SW,W,NW)
    int HitTestResize(int screenX, int screenY) const;

    // Enforce minimum position so title bar / resize borders stay on-screen
    void ClampPosition(int& x, int& y) const;

    std::string  m_name;
    std::string  m_title;
    int          m_x;
    int          m_y;
    int          m_width;
    int          m_height;
    int          m_zOrder;
    bool         m_visible;
    bool         m_dirty;
    bool m_uiScaled = false;
    bool m_nativePaint = false;
    double m_uiDesignWidth = 0, m_uiDesignHeight = 0;
    SDL2DisplayMetrics m_displayMetrics;
    class GameWindow* m_hostGameWindow = nullptr;
    SDL2Panel* m_uiParent = nullptr;
    SDL_Surface* m_surface;
    EventCallback m_eventCallback;
    ResizeCallback m_resizeCallback;
    CloseCallback m_closeCallback;
    MoveCallback m_moveCallback;

    // Window management state
    bool m_closable = false;
    bool m_movable = false;
    bool m_resizable = false;
    bool m_dragging = false;
    bool m_resizing = false;
    int  m_dragOffX = 0;
    int  m_dragOffY = 0;
    int  m_resizeEdge = 0;
    int  m_resizeOrigX = 0, m_resizeOrigY = 0;
    int  m_resizeOrigW = 0, m_resizeOrigH = 0;
    int  m_resizeStartX = 0, m_resizeStartY = 0;

    // Detached window state
    SDL_Window* m_ownWindow   = nullptr;
    uint32_t    m_ownWindowID = 0;
    bool        m_suppressSync = false;  // skip SDL_SetWindowPos/Size during temp swaps
    // Manual maximize for the borderless own-window (SDL_MaximizeWindow lands on a
    // stale small rect on Windows — no WS_MAXIMIZEBOX/THICKFRAME to SW_MAXIMIZE with).
    bool        m_ownMaximized = false;
    int         m_preMaxX = 0, m_preMaxY = 0, m_preMaxW = 0, m_preMaxH = 0;

    // When a panel detaches WHILE a load is in progress (loading dialog up), its
    // own window is created hidden and shown on the first post-load RenderDetached
    // — otherwise the freshly-spawned window flashes over the background for a
    // frame before the game finishes loading. m_detachOwner lets RenderDetached
    // re-query whether the load has finished.
    bool                m_deferShow   = false;
    class GameWindow*   m_detachOwner = nullptr;

    // T0b: optional GPU present for the detached window (gated by [Advanced]
    // Renderer). When set, RenderDetached composites the frame into m_ownBack
    // and presents it via m_ownRenderer instead of SDL_GetWindowSurface — this
    // is the surface/window the GPU terrain mesh (T2) will render into.
    struct SDL_Renderer* m_ownRenderer = nullptr;
    struct SDL_Surface*  m_ownBack     = nullptr;   // offscreen frame buffer
    struct SDL_Texture*  m_ownBackTex  = nullptr;   // streaming texture for m_ownBack
    // Item 5 (GPU dirty-rects): persistent composite target for terrain+sprites+fog.
    // Unlike the window backbuffer it survives across frames, so static content can be
    // left untouched and only changed regions redrawn. NULL unless g_enGpuDirty. Sized
    // with m_ownBackW/H (renderer output) in EnsureOwnBack.
    float m_mapZoomScale = 1.0f;
    SDL_Surface* m_zoomOverlay = nullptr;
    SDL_Surface* m_nativeMapSurface = nullptr;
    bool m_marqueeSnapshot = false;
    bool m_zoomPresentationFailed = false;
    SDL_Texture* m_zoomOverlayTex = nullptr;
    struct SDL_Texture*  m_contentRT   = nullptr;
    int m_ownBackW = 0, m_ownBackH = 0;
    const class CAnimAtr* m_terrainAA = nullptr;  // T2: area-map view, else null
    SDL2Panel*  m_bottomChromePanel = nullptr;    // area button bar, composited bottom
    DWORD m_lastRenderMs = 0;                      // last RenderDetached time (throttle)
    void MaybeCreateOwnRenderer();   // called from Detach() if the flag is on
    void DestroyOwnRenderer();       // called from DestroyOwnWindow()
    SDL_Surface* EnsureOwnBack();    // (re)create m_ownBack to renderer output size
    void PresentOwn();               // upload m_ownBack + RenderCopy + Present

    // Manual detached-resize state
    bool m_dResizing   = false;
    int  m_dResizeEdge = 0;            // bitmask: 1=L 2=R 4=T 8=B
    int  m_dStartMX = 0, m_dStartMY = 0;   // global mouse at gesture start
    int  m_dStartWX = 0, m_dStartWY = 0;   // window pos at gesture start
    int  m_dStartWW = 0, m_dStartWH = 0;   // window size at gesture start

    // Live-resize throttle: applying a new size rebuilds the map DIB, which is
    // too expensive to do every mouse-motion. We push the window size (and thus
    // the rebuild + repaint) at ~10 Hz during the drag, holding the latest
    // target so the exact final size is applied on mouse-up.
    uint32_t m_dLastApply = 0;              // SDL_GetTicks of last applied step
    int  m_dPendWX = 0, m_dPendWY = 0;      // latest target window pos
    int  m_dPendWW = 0, m_dPendWH = 0;      // latest target window size
    bool m_dPendValid = false;              // is there an un-applied target?

    // Manual detached title-bar drag state (parallels the resize state above).
    bool m_dDragging = false;
    int  m_dDragStartMX = 0, m_dDragStartMY = 0;  // global mouse at grab
    int  m_dDragStartWX = 0, m_dDragStartWY = 0;  // window pos at grab
};
