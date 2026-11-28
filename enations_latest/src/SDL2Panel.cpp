#include "stdafx.h"
#include "en_logpath.h"   // EnLogPath - logs to the launch dir, not the exe dir
#include "SDL2UI.h"   // EnOpenUiFont (hinted font open)
#include "enprobes.h"   // EN_GAMEPLAY_PROBES

#include "SDL2Panel.h"
#include "RenderingAdapter.h"
#include "SDL2UiCanvas.h"
#include "framecap.h"   // #45 frame-capture debug mode
#include "GameWindow.h"
#include "SDL2CreateStatus.h"  // GetCreateStatus()->IsVisible() — defer panel show during load
#include "SDL2MainMenu.h"  // CreateSurfaceFromDIB
#include "bmbutton.h"      // must precede bitmaps.h (provides CBmBtnData)
#include "bitmaps.h"       // theBitmaps, DIB_GOLD, DIB_BORDER_HORZ/VERT
#include "w22_settings.h"  // w22::GetProfileInt — [Advanced] Renderer flag (T0b)
#include "RenderBackend.h"  // RenderBackendIsGpu() — 3-way backend selector
#include "SDL2Sprites.h"   // GPU sprite layer (S1: trees)
#include "SDL2Terrain.h"    // T2: load terrain tile textures on the area renderer
#include "Perf.h"           // present sub-phase profiling counters
#include "base.h"           // T2.3: CAnimAtr::GetSpriteLayerSurface for compositing

#include <SDL.h>
#include <SDL_ttf.h>
#if defined(_WIN32) || defined(__APPLE__)
#include <SDL_syswm.h>
#endif
#include <fstream>
#include <unordered_map>

#ifdef __APPLE__
// objc runtime declared by hand (the objc headers' BOOL collides with the Win32 shim's).
extern "C" {
    void* sel_registerName(const char* name);
    void  objc_msgSend(void);
}
// Height of the camera-notch band at the top of the window's screen (NSScreen
// safeAreaInsets.top, macOS 12+), 0 on displays without one. Hiding the menu bar does
// not make that band drawable: macOS keeps the fullscreen game window below it, and a
// panel placed inside it is covered by black. Intel Macs never had a notch, and their
// struct-return ABI differs, so they report 0.
static int MacNotchTopInset(SDL_Window* w) {
#if defined(__aarch64__) || defined(__arm64__)
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!w || !SDL_GetWindowWMInfo(w, &info) || info.subsystem != SDL_SYSWM_COCOA)
        return 0;
    auto send0 = (void* (*)(void*, void*))objc_msgSend;
    auto responds = (bool (*)(void*, void*, void*))objc_msgSend;
    void* screen = send0((void*)info.info.cocoa.window, sel_registerName("screen"));
    void* selInsets = sel_registerName("safeAreaInsets");
    if (!screen || !responds(screen, sel_registerName("respondsToSelector:"), selInsets))
        return 0;
    struct EnEdgeInsets { double top, left, bottom, right; };
    EnEdgeInsets in = ((EnEdgeInsets (*)(void*, void*))objc_msgSend)(screen, selInsets);
    return in.top > 0 ? (int)(in.top + 0.999) : 0;
#else
    (void)w;
    return 0;
#endif
}
#endif

// Remembered detached-window placements, keyed by panel name. A game window
// (area/world/vehicles) that is closed and reopened — or, like an area map,
// destroyed and later recreated — comes back where the user last dragged and
// sized it. Stored as the global OS-window rect (top-left includes the title
// bar). Process-lifetime only; not persisted to disk.
//
// DELIBERATELY LEAKED, and it must stay that way. ~SDL2Panel reaches this map via
// DestroyOwnWindow() -> RememberPlacement(), and the panels are owned by a chain that
// begins at a GLOBAL: theApp (lastplnt.cpp:371) -> shared_ptr<GameWindow>
// (lastplnt.h:465) -> unique_ptr<SDL2Compositor> (GameWindow.h:355), whose destructor
// calls RemoveAllPanels() (SDL2Compositor.cpp:36). theApp and this map are statics in
// DIFFERENT translation units, so their relative destruction order is UNSPECIFIED — if
// the map is destroyed first, every panel destructor then writes into a dead
// unordered_map. That is not theoretical: it SIGSEGV'd twice on 2026-08-05 (07:01:11 and
// 07:04:40), both KERN_INVALID_ADDRESS near null inside operator[] -> the hash table's
// __emplace_unique_key_args, with RememberPlacement directly above it in the stack.
//
// Order is decided at LINK time, not per run, so the bug is invisible until a relink
// happens to flip it — it fired twice on one build and not once in 24+ shutdowns across
// the rebuilds that followed. Those rebuilds did not fix it, they reshuffled it, and the
// same hazard exists on Linux and Windows because this is shared code. A leaked object is
// never destroyed, so no destructor can run after it and the ordering question disappears.
// The data is process-lifetime by design (see above), so leaking it costs nothing.
static std::unordered_map<std::string, SDL_Rect>& g_savedPlacements =
    *new std::unordered_map<std::string, SDL_Rect>();

static void LogPanel(const std::string& msg) {
#if EN_GAMEPLAY_PROBES
    std::ofstream log(EnLogPath("SDL2Panel.log").c_str(), std::ios::app);
    if (log.is_open()) {
        log << msg << std::endl;
    }
#else
    (void)msg;   // release: panel/renderer lifecycle chatter compiled out
#endif
}

// ---------------------------------------------------------------------------
// Enemy Nations purple title-bar palette (matches the original 1996 chrome:
// a horizontal violet gradient caption with white text and Win95 caption
// buttons, framed by a thin beveled border).
// ---------------------------------------------------------------------------
static const SDL_Color TitleGradL  = {  58,  46, 124, 255 };  // caption gradient, left  (blue-violet)
static const SDL_Color TitleGradR  = { 120, 100, 178, 255 };  // caption gradient, right (periwinkle violet)
static const SDL_Color TitleText   = { 248, 246, 252, 255 };  // caption text (near-white)
static const SDL_Color BorderLight = { 178, 156, 210, 255 };  // (composited) bevel highlight
static const SDL_Color BorderDark  = {  36,  22,  60, 255 };  // (composited) bevel shadow
// Raised 3D window frame (Win9x silver sizing border) for detached windows.
static const SDL_Color FrameFace   = { 212, 208, 200, 255 };
static const SDL_Color FrameHi     = { 255, 255, 255, 255 };
static const SDL_Color FrameSh     = { 128, 128, 128, 255 };
static const SDL_Color FrameDk     = {  64,  64,  64, 255 };
// Win98 caption-button colors (classic 3D double bevel)
static const SDL_Color BtnFace     = { 212, 208, 200, 255 };
static const SDL_Color BtnHi       = { 255, 255, 255, 255 };  // outer top/left
static const SDL_Color BtnLt       = { 223, 223, 223, 255 };  // inner top/left
static const SDL_Color BtnSh       = { 128, 128, 128, 255 };  // inner bottom/right
static const SDL_Color BtnDk       = {  64,  64,  64, 255 };  // outer bottom/right
static const SDL_Color BtnGlyph    = {   0,   0,   0, 255 };

static void FillRectP(SDL_Surface* dst, SDL_Rect r, SDL_Color c) {
    EnUiCanvas::FillRect(dst, &r, SDL_MapRGB(dst->format, c.r, c.g, c.b));
}

// Horizontal left→right gradient fill (one 1px column per step).
static void FillGradientH(SDL_Surface* dst, SDL_Rect r, SDL_Color l, SDL_Color rgt) {
    if (r.w <= 0 || r.h <= 0) return;
    for (int i = 0; i < r.w; i++) {
        float t = (r.w > 1) ? (float)i / (float)(r.w - 1) : 0.0f;
        Uint8 cr = (Uint8)(l.r + (rgt.r - l.r) * t);
        Uint8 cg = (Uint8)(l.g + (rgt.g - l.g) * t);
        Uint8 cb = (Uint8)(l.b + (rgt.b - l.b) * t);
        SDL_Rect col = { r.x + i, r.y, 1, r.h };
        EnUiCanvas::FillRect(dst, &col, SDL_MapRGB(dst->format, cr, cg, cb));
    }
}

// Raised 3D window frame, `th` px thick, drawn as an overlay on the window edge:
// a silver face band with an outer light/dark bevel and an inner sunken edge —
// matching the chunky border around the original Enemy Nations windows.
static void DrawRaisedBorder(SDL_Surface* dst, int x, int y, int w, int h, int th) {
    if (w <= 2 * th || h <= 2 * th) return;
    // Frame ring (face)
    FillRectP(dst, { x, y, w, th }, FrameFace);
    FillRectP(dst, { x, y + h - th, w, th }, FrameFace);
    FillRectP(dst, { x, y, th, h }, FrameFace);
    FillRectP(dst, { x + w - th, y, th, h }, FrameFace);
    // Outer bevel: highlight top/left, shadow bottom/right
    FillRectP(dst, { x, y, w, 1 }, FrameHi);
    FillRectP(dst, { x, y, 1, h }, FrameHi);
    FillRectP(dst, { x + w - 1, y, 1, h }, FrameDk);
    FillRectP(dst, { x, y + h - 1, w, 1 }, FrameDk);
    // Inner sunken edge: shadow top/left, highlight bottom/right (recessed look)
    int ix = x + th - 1, iy = y + th - 1, iw = w - 2 * (th - 1), ih = h - 2 * (th - 1);
    FillRectP(dst, { ix, iy, iw, 1 }, FrameSh);
    FillRectP(dst, { ix, iy, 1, ih }, FrameSh);
    FillRectP(dst, { ix + iw - 1, iy, 1, ih }, FrameHi);
    FillRectP(dst, { ix, iy + ih - 1, iw, 1 }, FrameHi);
}

// --- Enemy Nations gold ornate border art (shared across all detached panels) -
static SDL_Surface* s_goldBg   = nullptr;
static SDL_Surface* s_borderH  = nullptr;  // horizontal border strip (top/bottom)
static SDL_Surface* s_borderV  = nullptr;  // vertical border strip (left/right)
static SDL_Surface* s_winBtn   = nullptr;  // winbtn.d24  (BM24 idx 12): 5col x 2row of 14x14 system-button glyphs
static SDL_Surface* s_caption  = nullptr;  // caption2.d24 (BM24 idx 14): 913x24 active title-bar gradient
static bool         s_goldTried = false;

// BM24 library indices for the window-chrome art (see enations data MISC misc.mif).
static const int BMIDX_WINBTN   = 12;  // system buttons (minimize/maximize/restore/close)
static const int BMIDX_CAPTION  = 14;  // active title bar background (caption2)
// winbtn.d24 cell geometry: each glyph is 14x14, laid out on a 16px pitch with a
// 1px magenta separator. Row 0 = normal, row 1 = pressed.
static const int WINBTN_PITCH = 16;
static const int WINBTN_GLYPH = 14;

static void EnsureGoldArt() {
    if (s_goldTried) return;
    s_goldTried = true;
    CDIB* pGold = theBitmaps.GetByIndex(DIB_GOLD);
    if (pGold) s_goldBg = SDL2MainMenu::CreateSurfaceFromDIB(pGold);
    CDIB* pH = theBitmaps.GetByIndex(DIB_BORDER_HORZ);
    if (pH) s_borderH = SDL2MainMenu::CreateSurfaceFromDIB(pH);
    CDIB* pV = theBitmaps.GetByIndex(DIB_BORDER_VERT);
    if (pV) s_borderV = SDL2MainMenu::CreateSurfaceFromDIB(pV);
    CDIB* pBtn = theBitmaps.GetByIndex(BMIDX_WINBTN);
    if (pBtn) s_winBtn = SDL2MainMenu::CreateSurfaceFromDIB(pBtn);
    CDIB* pCap = theBitmaps.GetByIndex(BMIDX_CAPTION);
    if (pCap) s_caption = SDL2MainMenu::CreateSurfaceFromDIB(pCap);
}

static inline int IMin(int a, int b) { return a < b ? a : b; }

// Frame the rectangle with the carved-gold Enemy Nations border art. Delegates
// to the shared, corner-correct SDL2MainMenu::DrawGoldBorder so every framed
// window/dialog draws an identical border from one implementation.
static int DrawGoldFrame(SDL_Surface* dst, int x, int y, int w, int h) {
    EnsureGoldArt();
    if (!s_borderH && !s_borderV)
        return 0;
    SDL2MainMenu::DrawGoldBorder(dst, x, y, w, h, s_borderH, s_borderV);
    return IMin(s_borderH ? s_borderH->h : 4, s_borderV ? s_borderV->w : 4);
}

// Draw one caption button. Prefers the original Enemy Nations system-button art
// (winbtn.d24): a strip of 14x14 blue glyph cells. glyph 1=minimize, 2=maximize,
// 3=close map to winbtn columns 1, 2 and 4; `pressed` selects the lower (row 1)
// state. Falls back to a Win98 3D double-bevel button if the art is unavailable.
static void DrawCaptionButton(SDL_Surface* dst, SDL_Rect b, int glyph, bool pressed = false) {
    EnsureGoldArt();
    if (s_winBtn) {
        int col;
        switch (glyph) {
            case 1:  col = 1; break;   // minimize (bottom bar)
            case 2:  col = 2; break;   // maximize (single box)
            case 3:  col = 4; break;   // close (X)
            default: col = 0; break;
        }
        int row = pressed ? 1 : 0;
        SDL_Rect src = { col * WINBTN_PITCH + 1, row * WINBTN_PITCH + 1,
                         WINBTN_GLYPH, WINBTN_GLYPH };
        SDL_Rect d   = { b.x + (b.w - WINBTN_GLYPH) / 2,
                         b.y + (b.h - WINBTN_GLYPH) / 2,
                         WINBTN_GLYPH, WINBTN_GLYPH };
        EnUiCanvas::BlitSurface(s_winBtn, &src, dst, &d);
        return;
    }

    // --- Fallback: classic Win98 double-bevel button drawn by hand ---
    FillRectP(dst, b, BtnFace);
    // Outer bevel: white top/left, near-black bottom/right.
    FillRectP(dst, { b.x, b.y, b.w, 1 }, BtnHi);
    FillRectP(dst, { b.x, b.y, 1, b.h }, BtnHi);
    FillRectP(dst, { b.x, b.y + b.h - 1, b.w, 1 }, BtnDk);
    FillRectP(dst, { b.x + b.w - 1, b.y, 1, b.h }, BtnDk);
    // Inner bevel: light-gray top/left, mid-gray bottom/right.
    FillRectP(dst, { b.x + 1, b.y + 1, b.w - 2, 1 }, BtnLt);
    FillRectP(dst, { b.x + 1, b.y + 1, 1, b.h - 2 }, BtnLt);
    FillRectP(dst, { b.x + 1, b.y + b.h - 2, b.w - 2, 1 }, BtnSh);
    FillRectP(dst, { b.x + b.w - 2, b.y + 1, 1, b.h - 2 }, BtnSh);

    Uint32 g = SDL_MapRGB(dst->format, BtnGlyph.r, BtnGlyph.g, BtnGlyph.b);
    int cx = b.x + b.w / 2;
    int cy = b.y + b.h / 2;
    if (glyph == 1) {            // minimize: short bar at the bottom (Win95)
        SDL_Rect bar = { cx - 3, cy + 3, 7, 2 };
        EnUiCanvas::FillRect(dst, &bar, g);
    } else if (glyph == 2) {     // maximize: window box with a thick title edge
        int x0 = cx - 5, y0 = cy - 4, x1 = cx + 5, y1 = cy + 4;
        SDL_Rect top = { x0, y0, x1 - x0, 2 };               // title bar (thick)
        SDL_Rect lft = { x0, y0, 1, y1 - y0 };
        SDL_Rect rgt = { x1 - 1, y0, 1, y1 - y0 };
        SDL_Rect bot = { x0, y1 - 1, x1 - x0, 1 };
        EnUiCanvas::FillRect(dst, &top, g); EnUiCanvas::FillRect(dst, &lft, g);
        EnUiCanvas::FillRect(dst, &rgt, g); EnUiCanvas::FillRect(dst, &bot, g);
    } else if (glyph == 3) {     // close: an X (Win95 — two clean diagonals)
        for (int i = -3; i <= 3; i++) {
            SDL_Rect p1 = { cx - 3 + (i + 3), cy + i, 2, 1 };
            SDL_Rect p2 = { cx - 3 + (i + 3), cy - i, 2, 1 };
            EnUiCanvas::FillRect(dst, &p1, g);
            EnUiCanvas::FillRect(dst, &p2, g);
        }
    }
}

SDL2Panel::SDL2Panel(const std::string& name, int x, int y, int w, int h, int zOrder)
    : m_name(name)
    , m_title(name)
    , m_x(x)
    , m_y(y)
    , m_width(w)
    , m_height(h)
    , m_zOrder(zOrder)
    , m_visible(true)
    , m_dirty(true)
    , m_surface(nullptr)
{
    CreateSurface();
}

SDL2Panel::~SDL2Panel() {
    DestroyOwnWindow();
    if (m_nativeMapSurface) SDL_FreeSurface(m_nativeMapSurface);
    FreeSurface();
}

void SDL2Panel::CreateSurface() {
    if (m_width <= 0 || m_height <= 0) {
        FreeSurface();
        return;
    }

    SDL_Surface* fresh = SDL_CreateRGBSurface(
        0, m_uiScaled ? (int)std::lround(m_width * m_displayMetrics.densityX) : m_width,
           m_uiScaled ? (int)std::lround(m_height * m_displayMetrics.densityY) : m_height, 32,
        0x00FF0000, 0x0000FF00, 0x000000FF, 0);

    if (!fresh) {
        LogPanel("ERROR: Failed to create surface for panel '" + m_name + "': " + SDL_GetError());
        return;  // keep the old surface rather than dropping to nothing
    }

    // Carry the previous content into the resized surface. A live resize fires
    // SIZE_CHANGED ~10x/sec; each one lands here, and a freshly-allocated (black)
    // surface presented before the owner repaints made the window flicker. Blitting
    // the old pixels in (clipped to the overlap) shows the prior frame until the
    // next real repaint, so the resize looks smooth instead of strobing black.
    if (m_surface) {
        SDL_SetSurfaceBlendMode(m_surface, SDL_BLENDMODE_NONE);
        EnUiCanvas::BlitSurface(m_surface, nullptr, fresh, nullptr);
        EnUiCanvas::FreeSurface(m_surface);
    }
    m_surface = fresh;
}

void SDL2Panel::RefreshDisplayMetrics() {
    if (m_suppressSync) return;
    SDL2DisplayMetrics next = m_displayMetrics;
    if (m_uiParent) next = m_uiParent->m_displayMetrics;
    else if (m_ownWindow) next.Refresh(m_ownWindow, m_ownRenderer);
    else if (m_hostGameWindow) next = m_hostGameWindow->GetDisplayMetrics();
    if (!next.valid) return;
    const int oldTitle = GetTitleBarHeight();
    const bool changed = !m_displayMetrics.valid || std::abs(next.pixelScale - m_displayMetrics.pixelScale) > 0.001 ||
        std::abs(next.densityX - m_displayMetrics.densityX) > 0.001 || std::abs(next.densityY - m_displayMetrics.densityY) > 0.001;
    m_displayMetrics = next;
    if (m_ownWindow) {
        SDL_SetWindowData(m_ownWindow, "EN_resizeGrip", (void*)(intptr_t)(Chrome(RESIZE_BORDER + 2) + 1));
        SDL_SetWindowData(m_ownWindow, "EN_titleBarHeight", (void*)(intptr_t)GetTitleBarHeight());
        SDL_SetWindowData(m_ownWindow, "EN_titleButtonsWidth", (void*)(intptr_t)Chrome(3 * TITLE_BTN_W + 5));
    }
    if (!changed) return;
    if (m_uiScaled) {
        const double scale = next.WindowScaleY();
        const bool toolbar = m_name == "toolbar";
        if (!toolbar && !m_uiParent) m_width = std::max(MIN_WIDTH, (int)std::lround(m_uiDesignWidth * next.WindowScaleX()));
        m_height = std::max(1, (int)std::lround(m_uiDesignHeight * scale));
        if (toolbar && m_hostGameWindow) m_y = m_hostGameWindow->GetHeight() - m_height;
        if (m_uiParent) {
            m_width = m_uiParent->m_width;
            m_x = m_uiParent->m_x; m_y = m_uiParent->m_y + m_uiParent->m_height - m_height;
        }
        if (m_ownWindow) {
            SDL_SetWindowSize(m_ownWindow, m_width, m_height + GetTitleBarHeight());
            EnDpi::ClampWindow(m_ownWindow);
            int w, h; SDL_GetWindowSize(m_ownWindow, &w, &h);
            m_width = w; m_height = std::max(1, h - GetTitleBarHeight());
        }
        CreateSurface();
        InvokeResizeCallback(m_width, m_height);
    } else if (m_ownWindow && oldTitle != GetTitleBarHeight()) {
        // Map content uses the existing projection resolution; only its chrome grows.
        SDL_SetWindowSize(m_ownWindow, m_width, m_height + GetTitleBarHeight());
    }
    if (!m_uiScaled && (m_name == "world" || m_name == "radar")) InvokeResizeCallback(m_width, m_height);
    if (m_ownWindow) OnOwnWindowMoved();
    else InvokeMoveCallback();
    SetDirty();
}

void SDL2Panel::FreeSurface() {
    if (m_surface) {
        EnUiCanvas::FreeSurface(m_surface);
        m_surface = nullptr;
    }
}

static void BlitZoomedMap(SDL_Surface*, SDL_Surface*, SDL_Rect, float);

void SDL2Panel::Render(SDL_Surface* windowSurface) {
    if (!m_visible || !m_surface || !windowSurface)
        return;

    // Detached panels render via RenderDetached(), not here
    if (m_ownWindow)
        return;

    SDL_Surface* map = m_mapZoomScale > 1.0f ? GetSoftwareMapSurface(true) : nullptr;
    if (m_mapZoomScale > 1.0f && !map) { m_zoomPresentationFailed = true; SetDirty(); return; }

    // Render title bar if movable
    if (m_movable)
        DrawTitleBar(windowSurface, m_x, m_y - GetTitleBarHeight(), m_width);

    // Blit content
    SDL_Rect dstRect = { m_x, m_y, m_width, m_height };
    if (map) {
        BlitZoomedMap(map, windowSurface, dstRect, m_mapZoomScale);
        if (m_bottomChromePanel && m_bottomChromePanel->GetSurface()) {
            int barH = m_bottomChromePanel->GetHeight();
            SDL_Rect bar = { m_x, m_y + m_height - barH, m_width, barH };
            EnUiCanvas::BlitScaled(m_bottomChromePanel->GetSurface(), nullptr, windowSurface, &bar);
        }
    } else {
        EnUiCanvas::BlitScaled(m_surface, nullptr, windowSurface, &dstRect);
    }

    // Draw border if movable/resizable. Use the ornate Enemy Nations GOLD frame
    // — the SAME art the detached panels draw (RenderOwn ~line 1229) — so the
    // single-window composited panels keep their border art instead of a plain
    // 1px frame (operator-reported "lost their gold borders" in single-window
    // mode). Falls back to the simple raised border if the gold art is missing.
    if (m_movable || m_resizable) {
        int totalY = GetTotalY();
        int totalH = GetTotalHeight();
        EnsureGoldArt();
        if (s_borderH || s_borderV) {
            DrawGoldFrame(windowSurface, m_x, totalY, m_width, totalH);
        } else {
            SDL_Rect borderRect = { m_x - 1, totalY - 1, m_width + 2, totalH + 2 };
            FillRectP(windowSurface, {borderRect.x, borderRect.y, borderRect.w, 1}, BorderLight);
            FillRectP(windowSurface, {borderRect.x, borderRect.y, 1, borderRect.h}, BorderLight);
            FillRectP(windowSurface, {borderRect.x, borderRect.y + borderRect.h - 1, borderRect.w, 1}, BorderDark);
            FillRectP(windowSurface, {borderRect.x + borderRect.w - 1, borderRect.y, 1, borderRect.h}, BorderDark);
        }
    }

    m_dirty = false;
}

void SDL2Panel::RenderNativeUi(SDL_Surface* output) {
    if (!m_surface || !output || !m_visible || !m_uiScaled || m_ownWindow) return;
    SDL_Rect dst = { (int)std::lround(m_x * m_displayMetrics.densityX),
                     (int)std::lround(m_y * m_displayMetrics.densityY),
                     (int)std::lround(m_width * m_displayMetrics.densityX),
                     (int)std::lround(m_height * m_displayMetrics.densityY) };
    SDL_BlitScaled(m_surface, nullptr, output, &dst);
    if (m_movable) {
        m_nativePaint = true;
        DrawTitleBar(output, dst.x, dst.y - (int)std::lround(GetTitleBarHeight() * m_displayMetrics.densityY), m_width);
        m_nativePaint = false;
    }
}

// Bounded by raster size, with no shared font-size mutation across windows.
static TTF_Font* GetTitleFont() {
    static std::unordered_map<int, TTF_Font*> fonts;
    int size = EnUiCanvas::RasterSize(12);
    auto it = fonts.find(size);
    if (it != fonts.end()) return EnUiCanvas::Font(it->second);
    TTF_Font* font = EnOpenUiFont(EnResolveFontPath(), size);
    fonts[size] = font;
    return EnUiCanvas::Font(font);
}
void SDL2Panel::DrawTitleBar(SDL_Surface* dst, int x, int y, int w) {
    const double rasterScale = (m_ownWindow || m_nativePaint) ? m_displayMetrics.pixelScale : m_displayMetrics.WindowScaleY();
    // Composited legacy surfaces use window pixels; detached overlays use drawable pixels.
    EnUiCanvas::Scope canvas(dst, rasterScale, -(int)std::lround(x / rasterScale), -(int)std::lround(y / rasterScale));
    x = 0; y = 0; w = (int)std::lround(w / m_displayMetrics.WindowScaleX());
    // Title-bar background: the original purple caption art (caption2.d24),
    // stretched across the window width. Falls back to a hand-drawn violet
    // gradient if the art is unavailable.
    SDL_Rect tbRect = { x, y, w, TITLE_BAR_HT };
    EnsureGoldArt();
    if (s_caption) {
        SDL_Rect capSrc = { 0, 0, s_caption->w, s_caption->h };
        EnUiCanvas::BlitScaled(s_caption, &capSrc, dst, &tbRect);
    } else {
        FillGradientH(dst, tbRect, TitleGradL, TitleGradR);
        // thin highlight along the very top of the caption
        FillRectP(dst, { x, y, w, 1 }, BorderLight);
    }

    // Caption buttons (right-aligned): minimize, maximize, close.
    // All three are drawn for visual fidelity with the original chrome.
    int byTop = y + (TITLE_BAR_HT - TITLE_BTN_H) / 2;
    int closeX = x + w - 2 - TITLE_BTN_W;
    int maxX   = closeX - 1 - TITLE_BTN_W;
    int minX   = maxX   - 1 - TITLE_BTN_W;
    DrawCaptionButton(dst, { minX,   byTop, TITLE_BTN_W, TITLE_BTN_H }, 1);
    DrawCaptionButton(dst, { maxX,   byTop, TITLE_BTN_W, TITLE_BTN_H }, 2);
    DrawCaptionButton(dst, { closeX, byTop, TITLE_BTN_W, TITLE_BTN_H }, 3);

    // Caption text (left-aligned), clipped so it never runs under the buttons.
    // For a detached window the gold frame wraps the whole window, so inset the
    // text past the left gold border to keep it readable.
    int textLeft = x + 5;
    if (m_ownWindow) {
        EnsureGoldArt();
        textLeft += (s_borderV ? s_borderV->w : 0);
    }
    TTF_Font* font = GetTitleFont();
    if (font && !m_title.empty()) {
        SDL_Surface* textSurf = EnUiCanvas::Text(font, m_title.c_str(), TitleText);
        if (textSurf) {
            SDL_Rect textDst = { textLeft, y + (TITLE_BAR_HT - EnUiCanvas::Height(textSurf)) / 2,
                                 EnUiCanvas::Width(textSurf), EnUiCanvas::Height(textSurf) };
            int maxTextW = (minX - 6) - textLeft;
            if (maxTextW < 0) maxTextW = 0;
            if (textDst.w > maxTextW) textDst.w = maxTextW;
            SDL_Rect textSrc = { 0, 0, textDst.w, textDst.h };
            EnUiCanvas::BlitSurface(textSurf, &textSrc, dst, &textDst);
            EnUiCanvas::FreeSurface(textSurf);
        }
    }
}

// Which caption button is at (sx, sy), in the same coordinate frame as m_x/m_y.
int SDL2Panel::HitTestTitleButton(int sx, int sy) const {
    if (!m_movable) return TB_BTN_NONE;
    const int x = LayoutLocalX(sx - m_x);
    const int y = LayoutLocalY(sy - (m_y - GetTitleBarHeight()));
    const int w = (int)std::lround(m_width / m_displayMetrics.WindowScaleX());
    const int byTop = (TITLE_BAR_HT - TITLE_BTN_H) / 2;
    if (y < byTop || y >= byTop + TITLE_BTN_H) return TB_BTN_NONE;
    const int closeX = w - 2 - TITLE_BTN_W;
    const int maxX = closeX - 1 - TITLE_BTN_W, minX = maxX - 1 - TITLE_BTN_W;
    if (x >= closeX && x < closeX + TITLE_BTN_W) return TB_BTN_CLOSE;
    if (x >= maxX && x < maxX + TITLE_BTN_W) return TB_BTN_MAX;
    if (x >= minX && x < minX + TITLE_BTN_W) return TB_BTN_MIN;
    return TB_BTN_NONE;
}
int SDL2Panel::HitTestResize(int screenX, int screenY) const {
    if (!m_resizable) return 0;

    int totalY = GetTotalY();
    int right = m_x + m_width;
    int bottom = m_y + m_height;

    // Resize zones straddle the panel edge: half inside, half outside.
    // This keeps them reachable even when the panel is against a screen edge.
    int halfIn  = Chrome(RESIZE_BORDER) / 2;
    int halfOut = Chrome(RESIZE_BORDER) - halfIn;

    bool onLeft   = (screenX >= m_x    - halfOut && screenX < m_x    + halfIn);
    bool onRight  = (screenX >= right  - halfIn  && screenX < right  + halfOut);
    bool onTop    = (screenY >= totalY - halfOut && screenY < totalY + halfIn);
    bool onBottom = (screenY >= bottom - halfIn  && screenY < bottom + halfOut);

    if (onTop && onLeft)   return 8;  // NW
    if (onTop && onRight)  return 2;  // NE
    if (onBottom && onLeft)  return 6;  // SW
    if (onBottom && onRight) return 4;  // SE
    if (onTop)    return 1;  // N
    if (onRight)  return 3;  // E
    if (onBottom) return 5;  // S
    if (onLeft)   return 7;  // W
    return 0;
}

bool SDL2Panel::HandleEvent(SDL_Event& event) {
    if (!m_visible)
        return false;

    int screenX = 0, screenY = 0;

    switch (event.type) {
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        screenX = event.button.x;
        screenY = event.button.y;
        break;
    case SDL_MOUSEMOTION:
        screenX = event.motion.x;
        screenY = event.motion.y;
        break;
    case SDL_MOUSEWHEEL:
        SDL_GetMouseState(&screenX, &screenY);
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        if (m_eventCallback)
            return m_eventCallback(event, 0, 0);
        return false;
    default:
        return false;
    }

    // Handle ongoing drag/resize — consume ALL mouse events
    if (m_dragging) {
        if (event.type == SDL_MOUSEMOTION) {
            SetPosition(screenX - m_dragOffX, screenY - m_dragOffY);
        } else if (event.type == SDL_MOUSEBUTTONUP) {
            m_dragging = false;
        }
        return true;  // Always consume during drag
    }

    if (m_resizing) {
        if (event.type == SDL_MOUSEMOTION) {
            int dx = screenX - m_resizeStartX;
            int dy = screenY - m_resizeStartY;
            int newX = m_resizeOrigX, newY = m_resizeOrigY;
            int newW = m_resizeOrigW, newH = m_resizeOrigH;

            if (m_resizeEdge == 3 || m_resizeEdge == 4 || m_resizeEdge == 2)  // E, SE, NE
                newW = m_resizeOrigW + dx;
            if (m_resizeEdge == 7 || m_resizeEdge == 6 || m_resizeEdge == 8) { // W, SW, NW
                newW = m_resizeOrigW - dx;
                newX = m_resizeOrigX + dx;
            }
            if (m_resizeEdge == 5 || m_resizeEdge == 4 || m_resizeEdge == 6)  // S, SE, SW
                newH = m_resizeOrigH + dy;
            if (m_resizeEdge == 1 || m_resizeEdge == 2 || m_resizeEdge == 8) { // N, NE, NW
                newH = m_resizeOrigH - dy;
                newY = m_resizeOrigY + dy;
            }

            if (newW < MIN_WIDTH) newW = MIN_WIDTH;
            if (newH < MIN_HEIGHT) newH = MIN_HEIGHT;

            SetRect(newX, newY, newW, newH);
            if (m_resizeCallback)
                m_resizeCallback(newW, newH);
        } else if (event.type == SDL_MOUSEBUTTONUP) {
            m_resizing = false;
            m_ownMaximized = false;   // a manual resize redefines the "normal" rect
        }
        return true;  // Always consume during resize
    }

    // Hit-test for mouse events (include title bar and resize borders)
    bool inContent = (screenX >= m_x && screenX < m_x + m_width &&
                      screenY >= m_y && screenY < m_y + m_height);
    bool inTitleBar = false;
    if (m_movable) {
        int tbY = m_y - GetTitleBarHeight();
        inTitleBar = (screenX >= m_x && screenX < m_x + m_width &&
                      screenY >= tbY && screenY < m_y);
    }
    int resizeEdge = HitTestResize(screenX, screenY);

    if (!inContent && !inTitleBar && resizeEdge == 0)
        return false;

    // Caption-button click (minimize / maximize / close) on mouse-up.
    if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT && inTitleBar) {
        int btn = HitTestTitleButton(screenX, screenY);
        if (btn == TB_BTN_CLOSE) {
            if (m_closeCallback)      m_closeCallback();
            else if (m_closable)      SetVisible(false);
            // A non-closable own-window (the area/world map) has no close action.
            return true;
        } else if (btn == TB_BTN_MIN && m_ownWindow) {
            SDL_MinimizeWindow(m_ownWindow);
            return true;
        } else if (btn == TB_BTN_MAX && m_ownWindow) {
            // Manual maximize: SDL_MaximizeWindow (SW_MAXIMIZE) on this borderless window
            // comes back at a stale small rect (operator's "minimized the area map,
            // maximize never came back up correctly") — the window has no maximize style
            // for the OS to do it with. Remember the rect and fill the display's usable
            // bounds ourselves; a second click puts the remembered rect back.
            if (SDL_GetWindowFlags(m_ownWindow) & SDL_WINDOW_MINIMIZED)
                SDL_RestoreWindow(m_ownWindow);
            if (m_ownMaximized) {
                SDL_SetWindowPosition(m_ownWindow, m_preMaxX, m_preMaxY);
                SDL_SetWindowSize(m_ownWindow, m_preMaxW, m_preMaxH);
                m_ownMaximized = false;
            } else {
                SDL_GetWindowPosition(m_ownWindow, &m_preMaxX, &m_preMaxY);
                SDL_GetWindowSize(m_ownWindow, &m_preMaxW, &m_preMaxH);
                SDL_Rect rWork;
                int disp = SDL_GetWindowDisplayIndex(m_ownWindow);
                if (disp >= 0 && SDL_GetDisplayUsableBounds(disp, &rWork) == 0) {
                    SDL_SetWindowPosition(m_ownWindow, rWork.x, rWork.y);
                    SDL_SetWindowSize(m_ownWindow, rWork.w, rWork.h);
                    m_ownMaximized = true;
                }
            }
            return true;
        }
    }

    // Show resize cursor when hovering over a resize edge,
    // but not when inside the title bar (title bar wins for dragging).
    if (event.type == SDL_MOUSEMOTION && resizeEdge > 0 && !inTitleBar) {
        static SDL_Cursor* s_sizeWE   = nullptr;
        static SDL_Cursor* s_sizeNS   = nullptr;
        static SDL_Cursor* s_sizeNWSE = nullptr;
        static SDL_Cursor* s_sizeNESW = nullptr;
        if (!s_sizeWE) {
            s_sizeWE   = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_SIZEWE);
            s_sizeNS   = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_SIZENS);
            s_sizeNWSE = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_SIZENWSE);
            s_sizeNESW = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_SIZENESW);
        }
        switch (resizeEdge) {
            case 7: case 3: SDL_SetCursor(s_sizeWE);   break;  // W, E
            case 1: case 5: SDL_SetCursor(s_sizeNS);   break;  // N, S
            case 8: case 4: SDL_SetCursor(s_sizeNWSE); break;  // NW, SE
            case 2: case 6: SDL_SetCursor(s_sizeNESW); break;  // NE, SW
        }
        return true;  // consume — don't send resize-edge hover to content
    }

    // Start drag on title bar click
    if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        if (resizeEdge > 0 && !inTitleBar) {
            m_resizing = true;
            m_resizeEdge = resizeEdge;
            m_resizeStartX = screenX;
            m_resizeStartY = screenY;
            m_resizeOrigX = m_x;
            m_resizeOrigY = m_y;
            m_resizeOrigW = m_width;
            m_resizeOrigH = m_height;
            return true;
        }
        if (inTitleBar) {
            // Don't start a drag if the press lands on a caption button —
            // otherwise the matching mouse-up is swallowed by the m_dragging
            // early-return above and the button would appear dead.
            if (HitTestTitleButton(screenX, screenY) == TB_BTN_NONE) {
                m_dragging = true;
                m_dragOffX = screenX - m_x;
                m_dragOffY = screenY - m_y;
            }
            return true;
        }
    }

    // Content area events go to the callback
    if (inContent) {
        int localX = screenX - m_x;
        int localY = screenY - m_y;
        if (m_uiScaled) {
            localX = SDL2DisplayMetrics::InverseEdge(localX * m_displayMetrics.densityX, m_displayMetrics.pixelScale);
            localY = SDL2DisplayMetrics::InverseEdge(localY * m_displayMetrics.densityY, m_displayMetrics.pixelScale);
        }

        if (m_eventCallback)
            return m_eventCallback(event, localX, localY);
    }

    return true;  // Consumed by hit-test
}

bool SDL2Panel::HitTest(int screenX, int screenY) const {
    if (!m_visible) return false;

    // Content area
    if (screenX >= m_x && screenX < m_x + m_width &&
        screenY >= m_y && screenY < m_y + m_height)
        return true;

    // Title bar
    if (m_movable) {
        int tbY = m_y - GetTitleBarHeight();
        if (screenX >= m_x && screenX < m_x + m_width &&
            screenY >= tbY && screenY < m_y)
            return true;
    }

    // Resize borders
    if (m_resizable && HitTestResize(screenX, screenY) > 0)
        return true;

    return false;
}

void SDL2Panel::SetVisible(bool visible) {
    m_visible = visible;
    // A detached panel owns an OS window — actually show/hide it so "close"
    // makes the window disappear (and the status-bar icon can bring it back).
    if (m_ownWindow) {
        if (visible) {
            // Reopen where the user last left it (no-op the first time, or a
            // no-op if the window never moved).
            RestoreSavedPlacement();
            SDL_ShowWindow(m_ownWindow);
            SDL_RaiseWindow(m_ownWindow);
        } else {
            // Capture the position before hiding so the next open restores it,
            // even if a stray MOVED event was missed.
            RememberPlacement();
            SDL_HideWindow(m_ownWindow);
        }
    }
    SetDirty();
}

// Forget every remembered placement (process-wide). After this, windows open
// at their caller-provided default position until moved again.
void SDL2Panel::ResetAllPlacements() {
    g_savedPlacements.clear();
}

// Record this detached window's current OS rect under its name so a later
// (re)open can restore it. No-op for non-detached panels.
void SDL2Panel::RememberPlacement() {
    if (!m_ownWindow)
        return;
    int wx = 0, wy = 0, ww = 0, wh = 0;
    SDL_GetWindowPosition(m_ownWindow, &wx, &wy);
    SDL_GetWindowSize(m_ownWindow, &ww, &wh);
    if (ww > 0 && wh > 0)
        g_savedPlacements[m_name] = SDL_Rect{ wx, wy, ww, wh };
}

// Re-apply a remembered rect (position + size) to this detached window. Called
// from Detach (recreated windows) and SetVisible(true) (hidden→shown windows).
void SDL2Panel::RestoreSavedPlacement() {
    if (!m_ownWindow)
        return;
    auto it = g_savedPlacements.find(m_name);
    if (it == g_savedPlacements.end())
        return;
    const SDL_Rect& r = it->second;
    int tbH = GetTitleBarHeight();
    int cw = r.w;
    int ch = r.h - tbH;
    if (cw < MIN_WIDTH)  cw = MIN_WIDTH;
    if (ch < MIN_HEIGHT) ch = MIN_HEIGHT;
    if (cw != m_width || ch != m_height) {
        m_width  = cw;
        m_height = ch;
        CreateSurface();
        SDL_SetWindowSize(m_ownWindow, cw, ch + tbH);
        InvokeResizeCallback(m_width, m_height);
    }
    SDL_SetWindowPosition(m_ownWindow, r.x, r.y);
    int gx = r.x, gy = r.y;
    SDL_GetWindowPosition(m_ownWindow, &gx, &gy);  // OS may clamp to a monitor
    m_x = gx;
    m_y = gy + tbH;
    InvokeMoveCallback();
}

// Compositor hook: the OS dragged our borderless window. Keep the stored
// content origin in sync (so GetX/GetY never go stale after a drag) and
// remember the new placement.
void SDL2Panel::OnOwnWindowMoved() {
    if (!m_ownWindow)
        return;
    int wx = 0, wy = 0;
    SDL_GetWindowPosition(m_ownWindow, &wx, &wy);
    m_x = wx;
    m_y = wy + GetTitleBarHeight();
    RememberPlacement();
    InvokeMoveCallback();
    m_dirty = true;
}

void SDL2Panel::Invalidate() {
    if (m_surface) {
        EnUiCanvas::FillRect(m_surface, nullptr, SDL_MapRGB(m_surface->format, 0, 0, 0));
    }
    m_dirty = true;
}

// Clamp position so the title bar and resize borders stay on-screen.
// Called from SetPosition/SetRect to enforce this regardless of caller.
void SDL2Panel::ClampPosition(int& x, int& y) const {
    if (m_ownWindow)
        return;  // detached panels are positioned by the OS
    if (!m_movable && !m_resizable)
        return;  // fixed panels don't need clamping
    if (x < RESIZE_BORDER)
        x = RESIZE_BORDER;
    int minY = GetTitleBarHeight() + RESIZE_BORDER;
    if (y < minY)
        y = minY;
}

void SDL2Panel::SetPosition(int x, int y) {
    ClampPosition(x, y);
    m_x = x;
    m_y = y;
    if (m_ownWindow && !m_suppressSync)
        SDL_SetWindowPosition(m_ownWindow, x, y - GetTitleBarHeight());
    m_dirty = true;
    if (!m_suppressSync)
        InvokeMoveCallback();
}

void SDL2Panel::SetSize(int w, int h) {
    if (m_uiScaled && m_displayMetrics.valid && !m_suppressSync) {
        m_uiDesignWidth = w / m_displayMetrics.WindowScaleX();
        m_uiDesignHeight = h / m_displayMetrics.WindowScaleY();
    }
    if (w == m_width && h == m_height)
        return;
    m_width = w;
    m_height = h;
    CreateSurface();
    if (m_ownWindow && !m_suppressSync) {
        SDL_SetWindowSize(m_ownWindow, w, h + GetTitleBarHeight());
        RememberPlacement();  // remember the new size for reopen
    }
    m_dirty = true;
    if (!m_suppressSync)
        InvokeMoveCallback();
}

void SDL2Panel::SetRect(int x, int y, int w, int h) {
    if (m_uiScaled && m_displayMetrics.valid && !m_suppressSync) {
        m_uiDesignWidth = w / m_displayMetrics.WindowScaleX();
        m_uiDesignHeight = h / m_displayMetrics.WindowScaleY();
    }
    ClampPosition(x, y);
    m_x = x;
    m_y = y;
    if (w != m_width || h != m_height) {
        m_width = w;
        m_height = h;
        CreateSurface();
    }
    if (m_ownWindow && !m_suppressSync) {
        SDL_SetWindowPosition(m_ownWindow, x, y - GetTitleBarHeight());
        SDL_SetWindowSize(m_ownWindow, w, h + GetTitleBarHeight());
    }
    m_dirty = true;
    if (!m_suppressSync)
        InvokeMoveCallback();
}

// ---------------------------------------------------------------------------
// Detached window support
// ---------------------------------------------------------------------------

// Hit-test callback for detached panel windows. The window is borderless and
// we draw our own purple title bar. We return NORMAL everywhere so every press
// reaches our own event handlers: edges/corners drive HandleDetachedResize and
// the title bar drives HandleDetachedDrag. We deliberately do NOT return
// SDL_HITTEST_DRAGGABLE for the title bar — that hands the move to the Windows
// modal move loop, which blocks the app's main loop and freezes rendering until
// the drag ends. Driving the drag ourselves keeps the game rendering.
static SDL_HitTestResult SDLCALL DetachedPanelHitTest(SDL_Window* win, const SDL_Point* pt, void* data) {
    if (EnDpi::IsWayland()) {
        SDL2Panel* panel = (SDL2Panel*)data;
        int w, h; SDL_GetWindowSize(win, &w, &h);
        int grip = panel->Chrome(SDL2Panel::RESIZE_BORDER);
        if (panel->IsResizable()) {
            const bool l = pt->x < grip, r = pt->x >= w - grip, t = pt->y < grip, b = pt->y >= h - grip;
            if (t && l) return SDL_HITTEST_RESIZE_TOPLEFT;
            if (t && r) return SDL_HITTEST_RESIZE_TOPRIGHT;
            if (b && l) return SDL_HITTEST_RESIZE_BOTTOMLEFT;
            if (b && r) return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
            if (l) return SDL_HITTEST_RESIZE_LEFT;
            if (r) return SDL_HITTEST_RESIZE_RIGHT;
            if (t) return SDL_HITTEST_RESIZE_TOP;
            if (b) return SDL_HITTEST_RESIZE_BOTTOM;
        }
        if (panel->IsMovable() && pt->y < panel->GetTitleBarHeight() &&
            pt->x < w - panel->Chrome(3 * SDL2Panel::TITLE_BTN_W + 5)) return SDL_HITTEST_DRAGGABLE;
    }
    return SDL_HITTEST_NORMAL;
}

void SDL2Panel::Detach(GameWindow* mainWin) {
    m_detachOwner = mainWin;  // remembered so RenderDetached can see when the load finishes
    Detach(mainWin ? mainWin->GetWindow() : nullptr);
}

void SDL2Panel::Detach(SDL_Window* ownerWindow) {
    // Single-window mode: keep every panel composited INTO the fullscreen main window
    // instead of spawning a separate top-level SDL window.
    //
    // WHY this is the default in SOFTWARE mode: separate top-level panels are managed
    // windows, so GNOME/Mutter clamps them OUT of the top-left work-area strut (dock 66 +
    // top-bar 32) → the radar/area-map can't reach the corner (the "gap at the top and
    // left" the operator reported repeatedly) and can't be dragged there. The MAIN window
    // is borderless-fullscreen and DOES cover 0,0, so compositing the panels into it lets
    // them sit in the corner AND be dragged anywhere with no WM clamp — matching Windows.
    //
    // It is gated to software mode because the SDL2 GPU terrain (alpha fog, zoom cache,
    // sprite layer) renders ONLY for DETACHED panels (SDL2Compositor "step 5" IsDetached()
    // gate); composited, the area map falls back to the CDIB path — which is EXACTLY the
    // path software mode already uses, so nothing is lost. In GPU (SDL2) mode we stay
    // DETACHED to keep that GPU terrain + MULTI-MONITOR (drag a panel to another screen).
    // EN_SINGLEWIN forces composited; EN_MULTIWIN forces detached (overrides both).
#if defined(__linux__)
    // Linux: single-window (composited) is the DEFAULT in SOFTWARE mode — it closes the
    // GNOME top-left strut "gap" (the radar/panels reach the corner inside the fullscreen
    // main window, which separate top-level windows can't because Mutter clamps them to the
    // 66x32 work-area origin) AND keeps z-order correct (panels are drawn over the
    // background, so clicking the background can't bury them). GPU mode stays DETACHED to
    // keep the SDL2 GPU terrain (renders for detached panels only) + multi-monitor.
    // EN_SINGLEWIN forces composited; EN_MULTIWIN forces detached (overrides both).
    const bool singleWin = (getenv("EN_MULTIWIN") == nullptr) &&
                           ( getenv("EN_SINGLEWIN") != nullptr || !RenderBackendIsGpu() );
#else
    // Win/macOS: no GNOME work-area strut clamp, so detached panels work fine — keep
    // single-window strictly opt-in (unchanged behavior).
    const bool singleWin = (getenv("EN_SINGLEWIN") != nullptr);
#endif
    if (singleWin) {
#if EN_GAMEPLAY_PROBES
        LogPanel("[REN] Detach suppressed (single-window): '" + m_name + "'");
#endif
        return;
    }
#if EN_GAMEPLAY_PROBES
    {
        char b[160];
        sprintf(b, "[REN] Detach '%s' ownWindow=%p ownRenderer=%p (earlyReturn=%d)",
                m_name.c_str(), (void*)m_ownWindow, (void*)m_ownRenderer, m_ownWindow ? 1 : 0);
        LogPanel(b);
        OutputDebugStringA(b); OutputDebugStringA("\n");
    }
#endif
    if (m_ownWindow)
        return;  // already detached

    int tbH = GetTitleBarHeight();

    // m_x/m_y are the CONTENT top-left in compositor (main-window-local) coords.
    // Convert to global screen coords, then place the borderless OS window so
    // its custom title bar sits just above the content.
    int globalX = m_x, globalY = m_y;
    if (ownerWindow) {
        int wx, wy;
        SDL_GetWindowPosition(ownerWindow, &wx, &wy);
        globalX += wx;
        globalY += wy;
    }

    // If a load is in progress (the topmost loading dialog is up), create this
    // window HIDDEN and reveal it on the first RenderDetached after the load
    // finishes — otherwise the spawning window flashes over the background for a
    // frame mid-load. Outside a load, create it shown as before.
    m_deferShow = (m_detachOwner && m_detachOwner->GetCreateStatus()
                   && m_detachOwner->GetCreateStatus()->IsVisible());

    // Borderless: we draw the Enemy-Nations purple chrome ourselves; the OS
    // only performs drag/resize via the hit-test callback below. SKIP_TASKBAR +
    // the owner-window relationship keep it floating above the background.
    Uint32 winFlags = SDL_WINDOW_BORDERLESS | SDL_WINDOW_RESIZABLE | SDL_WINDOW_SKIP_TASKBAR;
#ifdef __APPLE__
    // macOS: a resizable borderless window comes back display-sized at 0,0 (the map
    // fills the screen), so create it fixed and let our own edge code resize it.
    winFlags &= ~SDL_WINDOW_RESIZABLE;
#endif
    // NOTE: do NOT use SDL_WINDOW_ALWAYS_ON_TOP on Linux. On X11 it pins the panel
    // above the WHOLE desktop (it floated over the user's other apps, e.g. the
    // terminal — operator-reported). Instead we set the X11 owner relationship
    // (WM_TRANSIENT_FOR) AFTER creation (see the Linux block below), the
    // X11 equivalent of the Win32 GWLP_HWNDPARENT owner: the panel stays above its
    // OWNER (the main game window) while other apps can still come forward.
#ifdef __APPLE__
    // macOS has neither the Win32 owner (GWLP_HWNDPARENT) nor X11 WM_TRANSIENT_FOR,
    // so keep the detached panels above the main game window via ALWAYS_ON_TOP — this
    // is the panels' established mac behavior (restored after the Linux-only switch to
    // WM_TRANSIENT_FOR). The X11 "covers the whole desktop" problem doesn't apply here.
    winFlags |= SDL_WINDOW_ALWAYS_ON_TOP;
#endif
#if defined(__linux__)
    // Create HIDDEN even when not deferring: SDL_CreateRenderer below RECREATES
    // the X11 window (GL visual) and maps it immediately — before the transient/
    // extents/user-time hints are applied — so Mutter judged the map with no
    // credentials: focus denied, DEMANDS_ATTENTION set, "window is ready" toast
    // (BUGS #33). Mapping only AFTER the hint block gives Mutter the full
    // picture on first map. (m_deferShow windows are shown later by their
    // caller, same as before.)
#else
    if (!m_deferShow) winFlags |= SDL_WINDOW_SHOWN;
#endif
    m_ownWindow = GameWindow::CreateSDLWindow(
        m_title.c_str(), globalX, globalY - tbH, m_width, m_height + tbH, winFlags);

    if (!m_ownWindow) {
        LogPanel("ERROR: Failed to create detached window for '" + m_name + "': " + SDL_GetError());
        return;
    }

    m_ownWindowID = SDL_GetWindowID(m_ownWindow);
    SDL_SetWindowHitTest(m_ownWindow, DetachedPanelHitTest, this);

#ifdef _WIN32
    // Owner relationship: the panel floats above its owner without ALWAYS_ON_TOP.
    if (ownerWindow) {
        SDL_SysWMinfo ownerInfo, panelInfo;
        SDL_VERSION(&ownerInfo.version);
        SDL_VERSION(&panelInfo.version);
        if (SDL_GetWindowWMInfo(ownerWindow, &ownerInfo) &&
            SDL_GetWindowWMInfo(m_ownWindow, &panelInfo)) {
            ::SetWindowLongPtr(panelInfo.info.win.window, GWLP_HWNDPARENT,
                               (LONG_PTR)ownerInfo.info.win.window);
        }
    }
#endif
    // NOTE (Linux/X11): do NOT set X11 window hints (WM_TRANSIENT_FOR, frame
    // extents) here — MaybeCreateOwnRenderer() below can make SDL RECREATE the
    // underlying X11 window for the GL visual, silently wiping any properties
    // set on the original one. They are applied after it instead.

    // T0b: GPU present for this window if the flag is on. Before any resize
    // callback: a callback's metrics refresh takes the window surface, and SDL
    // 2.28+ refuses a renderer on a window that already has one.
    MaybeCreateOwnRenderer();

    // If this window has been opened (and moved/sized) before, reopen it in the
    // same spot. Done before the on-monitor clamp below so a restored rect is
    // still validated against the current display bounds.
    RestoreSavedPlacement();

    // Keep the new window fully on its monitor — a detached map can inherit a
    // near-fullscreen placement from the old composited layout and hang off the
    // screen edges otherwise.
    int desiredX, desiredY, desiredW, desiredH;   // final intended window geometry
    SDL_GetWindowPosition(m_ownWindow, &desiredX, &desiredY);
    SDL_GetWindowSize(m_ownWindow, &desiredW, &desiredH);
    {
        int di = SDL_GetWindowDisplayIndex(m_ownWindow);
        SDL_Rect ub;
        if (di >= 0 && SDL_GetDisplayUsableBounds(di, &ub) == 0) {
            // Left/top floor: on Linux the usable bounds start at the GNOME dock
            // strut (x=66) and shell top bar (y=32), which pushed panels the game
            // lays out at the screen edges (radar/area map, Windows-parity 0)
            // inward — the operator sees a dead gap above the default layout
            // (BUGS #32). The fullscreen game window covers the shell bar anyway,
            // so floor BOTH axes at the full display bounds; the fake
            // _GTK_FRAME_EXTENTS + post-extents re-assert below make the
            // work-area-defeating position stick.
            //
            // macOS has the IDENTICAL problem and the same answer (added 2026-08-08):
            // usable bounds there start below the menu bar (y=31), so panels were floored
            // 31px down while the fullscreen window starts at y=0 — the operator reported
            // exactly the Linux symptom, "there is a gap at the top of the screen... we had
            // the same issue on linux before". Since HideMacDockBar now hides the menu bar
            // and Dock OUTRIGHT, the game genuinely owns the full display and flooring at
            // the usable origin is simply wrong.
            int minX = ub.x;
            int minY = ub.y;
#if defined(__linux__) || defined(__APPLE__)
            SDL_Rect db;
            if (SDL_GetDisplayBounds(di, &db) == 0) {
                minX = db.x;
                minY = db.y;
            }
#endif
#ifdef __APPLE__
            // ...except a notched display, whose top band stays covered even with the
            // menu bar hidden; floor below it so title bars are not lost under it.
            minY += MacNotchTopInset(m_ownWindow);
#endif
            int wx, wy, ww, wh;
            SDL_GetWindowPosition(m_ownWindow, &wx, &wy);
            SDL_GetWindowSize(m_ownWindow, &ww, &wh);
            bool resized = false;
            if (ww > ub.w) { ww = ub.w; resized = true; }
            if (wh > ub.h) { wh = ub.h; resized = true; }
            if (wx + ww > ub.x + ub.w) wx = ub.x + ub.w - ww;
            if (wy + wh > ub.y + ub.h) wy = ub.y + ub.h - wh;
            if (wx < minX) wx = minX;
            if (wy < minY) wy = minY;
            SDL_SetWindowPosition(m_ownWindow, wx, wy);
            if (resized) {
                SDL_SetWindowSize(m_ownWindow, ww, wh);
                m_width  = ww;
                m_height = wh - tbH;
                CreateSurface();
                InvokeResizeCallback(m_width, m_height);
            }
            desiredX = wx; desiredY = wy; desiredW = ww; desiredH = wh;
        }
    }

    // Keep m_x/m_y as global content coords (from the final, clamped window
    // position) so SetPosition and the move-callback (MFC tracking) stay
    // consistent.
    {
        int wx, wy;
        SDL_GetWindowPosition(m_ownWindow, &wx, &wy);
        m_x = wx;
        m_y = wy + tbH;
    }

#if defined(__linux__)
    // Linux/X11 window hints — applied AFTER MaybeCreateOwnRenderer because creating
    // the GPU renderer can make SDL recreate the underlying X11 window (new GL visual),
    // which drops any properties set on the old one.
    //
    // (1) Owner relationship — the X11 equivalent of the Win32 GWLP_HWNDPARENT owner
    // above; implemented in a dedicated TU (x11_transient_linux.cpp) so Xlib's
    // headers/macros stay isolated from this file. WM_TRANSIENT_FOR keeps the panel
    // above its OWNER (the main game window) while OTHER apps (e.g. the user's terminal)
    // can still come forward — unlike SDL_WINDOW_ALWAYS_ON_TOP, which on X11 pinned it
    // above the whole desktop (operator-reported: the area map covered the terminal).
    // Linux-ONLY: macOS uses ALWAYS_ON_TOP (no X11), Windows uses GWLP_HWNDPARENT.
    extern void EnSetX11TransientFor(SDL_Window* panel, SDL_Window* owner);
    if (ownerWindow)
        EnSetX11TransientFor(m_ownWindow, ownerWindow);
    // (2) Fake _GTK_FRAME_EXTENTS top margin so the WM lets the panel be dragged all
    // the way to the screen top (Mutter otherwise clamps the top edge at the
    // gnome-shell strut even during an interactive move) — see the impl comment.
    extern void EnSetX11FakeTopExtent(SDL_Window* panel);
    EnSetX11FakeTopExtent(m_ownWindow);
    // (3) Re-stamp _NET_WM_USER_TIME — the CreateSDLWindow stamp died with the
    // original X11 window if MaybeCreateOwnRenderer recreated it; without it
    // Mutter toasts "window is ready" instead of focusing (BUGS #33).
    extern void EnSetX11UserTimeNow(SDL_Window* win);
    EnSetX11UserTimeNow(m_ownWindow);
    // (4) Re-apply the app icon (_NET_WM_ICON) — wiped by the same recreation.
    GameWindow::ApplyAppIcon(m_ownWindow);
    // Re-assert the intended geometry now that the extents are in place: Mutter
    // clamps the initial MAP to the work area (ignoring our floor above) and
    // "compensates" a post-map extents change by keeping the old visible rect —
    // shifting the client up and GROWING it by the extent (the radar was gaining
    // +32px per game, compounding through the remembered placement). A post-map,
    // post-extents configure sticks at exactly the requested rect.
    SDL_SetWindowSize(m_ownWindow, desiredW, desiredH);
    SDL_SetWindowPosition(m_ownWindow, desiredX, desiredY);
#if EN_GAMEPLAY_PROBES
    LogPanel("Reasserted '" + m_name + "' geometry " + std::to_string(desiredW) + "x" +
             std::to_string(desiredH) + "+" + std::to_string(desiredX) + "+" +
             std::to_string(desiredY));
#endif

    // First map, now that transient/extents/user-time are all in place (see the
    // HIDDEN-create note at winFlags). Deferred windows keep their contract:
    // the caller shows them when loading finishes.
    if (!m_deferShow)
        SDL_ShowWindow(m_ownWindow);
#endif

    // Don't raise a window we created hidden (deferred until load completes) —
    // raising it would SetForegroundWindow and defeat the point.
    if (!m_deferShow)
        SDL_RaiseWindow(m_ownWindow);
#if EN_GAMEPLAY_PROBES
    LogPanel("Detached panel '" + m_name + "' to own window (ID=" + std::to_string(m_ownWindowID) + ")");
#endif
    m_dirty = true;
    InvokeMoveCallback();  // sync the backing MFC window to the new screen pos
}

// ---- T0b: optional GPU present path for the detached window ----
// Mirrors GameWindow's main-window present abstraction. When [Advanced] Renderer
// is on, the whole detached frame (content + chrome) is composited into m_ownBack
// and presented through m_ownRenderer. This is the window/surface the GPU terrain
// mesh (T2) will render into; for T0b it just re-presents today's composite, so
// the result is pixel-parity with the software path.
void SDL2Panel::MaybeCreateOwnRenderer() {
    // DIAG (black-area-map race): log every entry + which gate it hits, so a black game
    // shows exactly where the area renderer setup stops (already-have / no-window / not-GPU).
#if EN_GAMEPLAY_PROBES
    {
        char b[160];
        sprintf(b, "[REN] MaybeCreateOwnRenderer '%s' ownRenderer=%p ownWindow=%p gpu=%d",
                m_name.c_str(), (void*)m_ownRenderer, (void*)m_ownWindow, RenderBackendIsGpu() ? 1 : 0);
        LogPanel(b);
    }
#endif
    if (m_ownRenderer || !m_ownWindow)
        return;
    if (!RenderBackendIsGpu())
        return;  // software present (default) — unchanged behavior
    // No PRESENT_VSYNC (same rationale as the main window: present is called
    // per content-change, not from a single per-frame chokepoint yet).
    m_ownRenderer = SDL_CreateRenderer(m_ownWindow, -1, SDL_RENDERER_ACCELERATED);
    if (!m_ownRenderer) {
        LogPanel("WARN: own-window SDL_CreateRenderer failed for '" + m_name +
                 "', staying software: " + SDL_GetError());
        return;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    EnsureOwnBack();
#if EN_GAMEPLAY_PROBES
    LogPanel("T0b: GPU present active for detached panel '" + m_name + "'");
#endif

    // T2: the area-map panel is the terrain-bearing window — load the baked
    // terrain tile textures onto its renderer so the GPU mesh (T2.3) can draw.
    if (m_name.rfind("area", 0) == 0) {
        int n = SDL2Terrain::Load(m_ownRenderer);
#if EN_GAMEPLAY_PROBES
        char rp[64]; sprintf(rp, "%p", (void*)m_ownRenderer);
        LogPanel("[REN] area renderer CREATED " + std::string(rp) + " loaded " +
                 std::to_string(n) + " tiles");
#endif
        // GPU sprite layer (S1): trees draw on this same renderer.
        SDL2Sprites::SetRenderer(m_ownRenderer);
    }
}

// Item 5 (GPU dirty-rects): runtime kill-switch. DEFAULT ON; EN_DIRTY=0 disables.
// Read once; cached for the process.
bool SDL2Panel::GpuDirtyEnabled() {
    // Default ON: enables incremental GPU sprite capture (the static forest is captured
    // once and kept; only dynamic objects are re-captured each frame) + the persistent
    // content RT + dirty-rect harvest. With it OFF, DiscoverSpritesGpu re-scans the whole
    // ~27k-tree forest and re-captures every sprite EVERY frame (spr.full every frame),
    // which is the dominant zoomed-out CPU cost (~35ms in r.draw). Set EN_DIRTY=0 to disable.
    static int s_on = -1;
    if (s_on < 0) {
        const char* e = SDL_getenv("EN_DIRTY");
        s_on = (e && *e && *e == '0') ? 0 : 1;
    }
    return s_on != 0;
}

void SDL2Panel::DestroyOwnRenderer() {
    // T2/S1: the GPU terrain tiles and sprite atlas are GLOBAL singletons bound to one
    // renderer. During an in-game load the NEW area panel is created (and binds the
    // global state to ITS renderer) BEFORE this OLD panel is destroyed — so only tear
    // the global state down if it is still bound to THIS panel's renderer. Otherwise we
    // would Unload the new panel's tiles / null its sprite renderer → black terrain +
    // flickering trees after the load. (Main-menu load avoids the overlap; this is the
    // in-game-load / new-game path.)
    if (m_name.rfind("area", 0) == 0) {
#if EN_GAMEPLAY_PROBES
        char rp[64]; sprintf(rp, "%p", (void*)m_ownRenderer);
        LogPanel("[REN] area renderer DESTROYED " + std::string(rp));
#endif
        // Terrain AND sprites are per-renderer now: free ONLY this renderer's context
        // (terrain tile textures + RT cache; sprite atlas + composite RT); any OTHER
        // live area map keeps its own, untouched. Must run BEFORE SDL_DestroyRenderer
        // below. Replaces the old "only tear down if we still own the single global
        // state" dance — there is no shared global state anymore.
        SDL2Terrain::ReleaseRenderer(m_ownRenderer);
        SDL2Sprites::ReleaseRenderer(m_ownRenderer);
    }
    if (m_contentRT)  { SDL_DestroyTexture(m_contentRT);  m_contentRT = nullptr; }
    if (m_zoomOverlayTex) { SDL_DestroyTexture(m_zoomOverlayTex); m_zoomOverlayTex = nullptr; }
    if (m_zoomOverlay) { SDL_FreeSurface(m_zoomOverlay); m_zoomOverlay = nullptr; }
    if (m_ownBackTex) { SDL_DestroyTexture(m_ownBackTex); m_ownBackTex = nullptr; }
    if (m_ownBack)    { EnUiCanvas::FreeSurface(m_ownBack);       m_ownBack = nullptr; }
    if (m_ownRenderer){ SDL_DestroyRenderer(m_ownRenderer); m_ownRenderer = nullptr; }
    m_ownBackW = m_ownBackH = 0;
}

SDL_Surface* SDL2Panel::EnsureOwnBack() {
    if (!m_ownRenderer)
        return nullptr;
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(m_ownRenderer, &w, &h);
    if (w <= 0 || h <= 0)
        return nullptr;
    if (m_ownBack && m_ownBackW == w && m_ownBackH == h)
        return m_ownBack;
    if (m_ownBackTex) { SDL_DestroyTexture(m_ownBackTex); m_ownBackTex = nullptr; }
    if (m_ownBack)    { EnUiCanvas::FreeSurface(m_ownBack);       m_ownBack = nullptr; }
    if (m_contentRT)  { SDL_DestroyTexture(m_contentRT);  m_contentRT = nullptr; }
    m_ownBack = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    m_ownBackTex = SDL_CreateTexture(m_ownRenderer, SDL_PIXELFORMAT_ARGB8888,
                                     SDL_TEXTUREACCESS_STREAMING, w, h);
    if (!m_ownBack || !m_ownBackTex) {
        LogPanel("ERROR: own-window back-buffer alloc failed for '" + m_name + "'");
        return nullptr;
    }
    // BLEND so the T2.3 overlay's transparent content lets GPU terrain show through.
    SDL_SetTextureBlendMode(m_ownBackTex, SDL_BLENDMODE_BLEND);
    // Item 5: persistent content RT (terrain+sprites). Lazily created only when the
    // dirty-rect path is enabled; opaque (the terrain clears it each (re)build).
    if (m_terrainAA || GpuDirtyEnabled() || m_displayMetrics.densityX != 1 || m_displayMetrics.densityY != 1) {
        int logicalW, logicalH; SDL_GetWindowSize(m_ownWindow, &logicalW, &logicalH);
        m_contentRT = SDL_CreateTexture(m_ownRenderer, SDL_PIXELFORMAT_ARGB8888,
                                        SDL_TEXTUREACCESS_TARGET, logicalW, logicalH);
        if (m_contentRT)
            SDL_SetTextureBlendMode(m_contentRT, SDL_BLENDMODE_NONE);
    }
    m_ownBackW = w; m_ownBackH = h;
    return m_ownBack;
}

void SDL2Panel::ResetPresentationResources() {
    if (m_zoomOverlayTex) { SDL_DestroyTexture(m_zoomOverlayTex); m_zoomOverlayTex = nullptr; }
    if (m_contentRT) { SDL_DestroyTexture(m_contentRT); m_contentRT = nullptr; }
    if (m_ownBackTex) { SDL_DestroyTexture(m_ownBackTex); m_ownBackTex = nullptr; }
    if (m_ownBack) { EnUiCanvas::FreeSurface(m_ownBack); m_ownBack = nullptr; }
    m_ownBackW = m_ownBackH = 0;
    SetDirty();
}

void SDL2Panel::PresentOwn() {
    if (!m_ownRenderer || !m_ownBack || !m_ownBackTex)
        return;

    // T2.3 layered composite (terrain window): GPU terrain mesh on the bottom,
    // then the transparent overlay (color-keyed sprite layer + chrome) on top.
    if (m_terrainAA && SDL2Terrain::IsLoaded()) {
        int tbH = GetTitleBarHeight();

        // Item 5 Stage 0: route the terrain+sprite composite through a persistent RT
        // instead of straight to the window backbuffer. Behaviour is identical here (we
        // still full-redraw each frame, +1 RenderCopy), but it establishes the surface
        // that later stages update incrementally (static content persists across frames).
        bool useRT = m_contentRT && (m_mapZoomScale > 1.0f || GpuDirtyEnabled() ||
                                     m_displayMetrics.densityX != 1 || m_displayMetrics.densityY != 1);
        SDL_Texture* prevTarget = nullptr;
        if (useRT) {
            prevTarget = SDL_GetRenderTarget(m_ownRenderer);
            SDL_SetRenderTarget(m_ownRenderer, m_contentRT);
        }

        SDL_SetRenderDrawColor(m_ownRenderer, 0, 0, 0, 255);
        SDL_RenderClear(m_ownRenderer);

        // Terrain mesh into the content area (below the title bar). The mesh
        // coords are content-relative, so a viewport offset by tbH places them.
        // (When rendering to m_contentRT the same offset keeps content aligned.)
        SDL_Rect vp = { 0, tbH, m_width, m_height };
        SDL_RenderSetViewport(m_ownRenderer, &vp);
        { Perf::ScopeCounter _ct( "p.terrain" );
          SDL2Terrain::Render(m_ownRenderer, *m_terrainAA); }
        // GPU sprite layer (S1): trees over terrain, under the CPU sprite/chrome
        // overlay. Re-project the view-space tree list to the current UL so they
        // track the panning terrain; drawn in this content viewport (screen = pos-UL).
        CPoint ul = m_terrainAA->GetUL();
        { Perf::ScopeCounter _cs( "p.sprites" );
          SDL2Sprites::Submit(m_ownRenderer, ul.x, ul.y, m_width, m_height); }
        // During a transition the CPU map overlay must travel with the terrain,
        // while the title, frame and button bar remain at their normal size.
        if (useRT && m_mapZoomScale > 1.0f) {
            SDL_Surface* spriteSurf = m_terrainAA->GetSpriteLayerSurface();
            if (spriteSurf) {
                SDL_SetColorKey(spriteSurf, SDL_TRUE, SDL_MapRGB(spriteSurf->format, 255, 0, 255));
                EnsureZoomOverlay(spriteSurf);
                if (m_zoomOverlay && m_zoomOverlayTex) {
                    SDL_FillRect(m_zoomOverlay, nullptr, 0);
                    SDL_BlitSurface(spriteSurf, nullptr, m_zoomOverlay, nullptr);
                    SDL_UpdateTexture(m_zoomOverlayTex, nullptr, m_zoomOverlay->pixels, m_zoomOverlay->pitch);
                    SDL_RenderCopy(m_ownRenderer, m_zoomOverlayTex, nullptr, nullptr);
                }
            }
        }
        SDL_RenderSetViewport(m_ownRenderer, nullptr);

        // Copy the persistent content RT to the window backbuffer before the overlay.
        if (useRT) {
            SDL_SetRenderTarget(m_ownRenderer, prevTarget);
            if (m_mapZoomScale > 1.0f) {
                // m_contentRT is in logical units, but the window target is in output
                // pixels (2x on Retina/HiDPI), so the window-side rects must be scaled
                // or the zoomed map lands at 1/density size in the top-left corner.
                int outW = 0, outH = 0, winW = 0, winH = 0;
                SDL_GetRendererOutputSize(m_ownRenderer, &outW, &outH);
                SDL_GetWindowSize(m_ownWindow, &winW, &winH);
                const float sx = winW > 0 ? (float)outW / winW : 1.0f;
                const float sy = winH > 0 ? (float)outH / winH : 1.0f;
                SDL_Rect src = { 0, tbH, m_width, m_height };
                SDL_Rect viewport = { 0, (int)(tbH * sy + 0.5f),
                                      (int)(m_width * sx + 0.5f), (int)(m_height * sy + 0.5f) };
                SDL_RenderSetViewport(m_ownRenderer, &viewport);
                SDL_FRect dst = { (1.0f - m_mapZoomScale) * m_width * sx * 0.5f,
                                  (1.0f - m_mapZoomScale) * m_height * sy * 0.5f,
                                  m_width * m_mapZoomScale * sx, m_height * m_mapZoomScale * sy };
                SDL_RenderCopyF(m_ownRenderer, m_contentRT, &src, &dst);
                SDL_RenderSetViewport(m_ownRenderer, nullptr);
            } else {
                SDL_RenderCopy(m_ownRenderer, m_contentRT, nullptr, nullptr);
            }
        }

        // Overlay: m_ownBack = sprites (opaque) + chrome (opaque), content
        // transparent → terrain shows through. m_ownBackTex is BLEND mode.
        { Perf::ScopeCounter _co( "p.overlay" );
          SDL_UpdateTexture(m_ownBackTex, nullptr, m_ownBack->pixels, m_ownBack->pitch);
          SDL_RenderCopy(m_ownRenderer, m_ownBackTex, nullptr, nullptr); }
        { Perf::ScopeCounter _cp( "p.present" );
          FrameCap::Capture(m_ownRenderer, "map");   // #45: terrain/area-map frame (no-op unless on)
          SDL_RenderPresent(m_ownRenderer); }
        return;
    }

    SDL_UpdateTexture(m_ownBackTex, nullptr, m_ownBack->pixels, m_ownBack->pitch);
    SDL_RenderClear(m_ownRenderer);
    SDL_RenderCopy(m_ownRenderer, m_ownBackTex, nullptr, nullptr);
    FrameCap::Capture(m_ownRenderer, "map");   // #45 (no-op unless on)
    SDL_RenderPresent(m_ownRenderer);
}

void SDL2Panel::Attach(GameWindow* mainWin) {
    if (!m_ownWindow)
        return;

    int tbH = GetTitleBarHeight();

    // Convert global window position back to main-window-relative content coords.
    int wx = 0, wy = 0;
    if (mainWin && mainWin->GetWindow()) {
        SDL_GetWindowPosition(mainWin->GetWindow(), &wx, &wy);
    }
    int gx, gy;
    SDL_GetWindowPosition(m_ownWindow, &gx, &gy);
    m_x = gx - wx;
    m_y = gy - wy + tbH;  // window top is the title bar; content is tbH below

    DestroyOwnWindow();
#if EN_GAMEPLAY_PROBES
    LogPanel("Attached panel '" + m_name + "' back to compositor");
#endif
    m_dirty = true;
    InvokeMoveCallback();
}

void SDL2Panel::DestroyOwnWindow() {
    if (m_ownWindow) {
        // Capture the final placement so a window that is destroyed and later
        // recreated under the same name (e.g. an area map closed then reopened
        // from the status bar) comes back in the same spot.
        RememberPlacement();
        DestroyOwnRenderer();  // T0b: free renderer/back-buffer before the window
        SDL_DestroyWindow(m_ownWindow);
        m_ownWindow = nullptr;
        m_ownWindowID = 0;
    }
}

// The condition under which RenderDetached composites from the sprite layer and
// never reads m_surface. Single source of truth for that gate, so callers outside
// this file (CWndArea::Draw) can skip work whose only consumer is m_surface.
bool SDL2Panel::PresentsGpuTerrain() const {
    return HasGpuTerrain() && SDL2Terrain::IsLoaded();
}

void SDL2Panel::CaptureSoftwareMarquee(bool visible) {
    m_marqueeSnapshot = false;
    if (visible && m_mapZoomScale > 1.0f) {
        m_marqueeSnapshot = GetSoftwareMapSurface(true, true) != nullptr;
        if (!m_marqueeSnapshot) m_zoomPresentationFailed = true;
    }
}

SDL_Surface* SDL2Panel::GetSoftwareMapSurface(bool refresh, bool snapshot) {
    if (!m_terrainAA || m_terrainAA->UseSplitLayer()) return nullptr;
    CDIB* dib = m_terrainAA->m_dibwnd.GetDIB();
    if (!dib) return nullptr;
    if (!snapshot && !m_marqueeSnapshot) {
        if (SDL_Surface* surface = dib->GetSDLSurface()) return surface;
    }

    // Native Windows DIBs have no SDL backing. Reuse a map-only SDL surface and
    // copy through the existing DIB adapter, which locks and converts its bits.
    int w = dib->GetWidth(), h = dib->GetHeight();
    if (w <= 0 || h <= 0 || dib->GetPitch() <= 0) return nullptr;
    if (m_marqueeSnapshot && m_nativeMapSurface &&
        m_nativeMapSurface->w == w && m_nativeMapSurface->h == h) return m_nativeMapSurface;
    if (m_nativeMapSurface && (m_nativeMapSurface->w != w || m_nativeMapSurface->h != h)) {
        SDL_FreeSurface(m_nativeMapSurface);
        m_nativeMapSurface = nullptr;
    }
    bool created = !m_nativeMapSurface;
    if (created)
        m_nativeMapSurface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!m_nativeMapSurface) return nullptr;
    if ((created || refresh) && !RenderingAdapter::BlitDIBToSurface(m_terrainAA, m_nativeMapSurface, 0, 0)) {
        SDL_FreeSurface(m_nativeMapSurface);
        m_nativeMapSurface = nullptr;
        return nullptr;
    }
    return m_nativeMapSurface;
}

bool SDL2Panel::EnsureZoomOverlay(SDL_Surface* source) {
    if (!source || !m_ownRenderer) return false;
    if (m_zoomOverlay && m_zoomOverlayTex && m_zoomOverlay->w == source->w &&
        m_zoomOverlay->h == source->h) return true;
    if (m_zoomOverlayTex) SDL_DestroyTexture(m_zoomOverlayTex);
    if (m_zoomOverlay) SDL_FreeSurface(m_zoomOverlay);
    m_zoomOverlayTex = nullptr; m_zoomOverlay = nullptr;
    m_zoomOverlay = SDL_CreateRGBSurfaceWithFormat(0, source->w, source->h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (m_zoomOverlay)
        m_zoomOverlayTex = SDL_CreateTexture(m_ownRenderer, SDL_PIXELFORMAT_ARGB8888,
                                            SDL_TEXTUREACCESS_STREAMING, source->w, source->h);
    if (!m_zoomOverlay || !m_zoomOverlayTex) {
        if (m_zoomOverlayTex) SDL_DestroyTexture(m_zoomOverlayTex);
        if (m_zoomOverlay) SDL_FreeSurface(m_zoomOverlay);
        m_zoomOverlayTex = nullptr; m_zoomOverlay = nullptr;
        return false;
    }
    SDL_SetTextureBlendMode(m_zoomOverlayTex, SDL_BLENDMODE_BLEND);
    return true;
}

bool SDL2Panel::CanSmoothZoom() {
    if (m_zoomPresentationFailed) return false;
    if (PresentsGpuTerrain()) {
        // A resize/reset drops the content target; re-create it before deciding
        // that the transition cannot continue.
        if (!m_contentRT && !EnsureOwnBack()) return false;
        return m_contentRT && EnsureZoomOverlay(m_terrainAA->GetSpriteLayerSurface());
    }
    return GetSoftwareMapSurface() != nullptr;
}

// The software DIB contains only map content. Crop around the view centre and
// stretch it into the viewport; chrome is then drawn at its normal size.
static void BlitZoomedMap(SDL_Surface* map, SDL_Surface* output, SDL_Rect dst, float scale) {
    int w = (std::max)(1, (int)std::lround(map->w / scale));
    int h = (std::max)(1, (int)std::lround(map->h / scale));
    SDL_Rect src = { (map->w - w) / 2, (map->h - h) / 2, w, h };
    EnUiCanvas::BlitScaled(map, &src, output, &dst);
}


void SDL2Panel::RenderDetached() {
    if (!m_ownWindow || !m_visible || !m_surface)
        return;
    RefreshDisplayMetrics();

    // T0b: in renderer mode, composite into the offscreen back-buffer (sized to
    // the renderer output, which tracks the window) instead of the window surface
    // — SDL forbids SDL_GetWindowSurface on a window that has a renderer.
    SDL_Surface* winSurf;
    if (m_ownRenderer) {
        winSurf = EnsureOwnBack();
        if (!winSurf)
            return;
    } else {
        winSurf = SDL_GetWindowSurface(m_ownWindow);
        if (!winSurf)
            return;

        // Surface pixels may legitimately differ from SDL window coordinates, but
        // after a manual resize SDL can hand back a surface still sized to the OLD
        // drawable; blitting into it leaves the exposed strip stale. Rebind it
        // whenever it disagrees with the current drawable size.
        int pW = 0, pH = 0;
#if SDL_VERSION_ATLEAST(2, 26, 0)
        SDL_GetWindowSizeInPixels(m_ownWindow, &pW, &pH);
#else
        SDL_GetWindowSize(m_ownWindow, &pW, &pH);
#endif
        if (pW > 0 && pH > 0 && (winSurf->w != pW || winSurf->h != pH)) {
            SDL_DestroyWindowSurface(m_ownWindow);
            RefreshDisplayMetrics();   // density from the rebound surface
            winSurf = SDL_GetWindowSurface(m_ownWindow);
            if (!winSurf) return;
        }
    }

    int tbH = GetTitleBarHeight();
    int W = winSurf->w, H = winSurf->h;

    // T2.3: GPU-terrain window. Build winSurf (m_ownBack) as a transparent
    // OVERLAY — only the color-keyed sprite layer + chrome are opaque; the
    // content area stays transparent so the GPU terrain mesh (drawn in
    // PresentOwn, underneath) shows through.
    bool bGpuTerrain = PresentsGpuTerrain();
    if (bGpuTerrain && m_mapZoomScale > 1.0f &&
        (!m_contentRT || !EnsureZoomOverlay(m_terrainAA->GetSpriteLayerSurface()))) {
        m_zoomPresentationFailed = true; SetDirty(); return;
    }

    SDL_Rect dstRect = { 0, (int)std::lround(tbH * m_displayMetrics.densityY),
                        W, H - (int)std::lround(tbH * m_displayMetrics.densityY) };
    if (bGpuTerrain) {
        Perf::ScopeCounter _cof( "p.ovlfill" );        // MEASURE: full-window CPU overlay fill+blit
        EnUiCanvas::FillRect(winSurf, nullptr, 0x00000000);   // transparent
        SDL_Surface* spriteSurf = m_terrainAA->GetSpriteLayerSurface();
        if (spriteSurf && m_mapZoomScale <= 1.0f) {
            SDL_SetColorKey(spriteSurf, SDL_TRUE,
                            SDL_MapRGB(spriteSurf->format, 255, 0, 255));
            EnUiCanvas::BlitScaled(spriteSurf, nullptr, winSurf, &dstRect);  // legacy map viewport
        }

        // Area button bar lives in the area panel's m_surface (it's blitted there
        // in CWndArea::OnPaint), which the GPU path skips — so composite it here as
        // opaque chrome along the bottom of the content. Without this the bar (build
        // building / build road / zoom / rotate) vanishes once the area window is
        // using the GPU terrain renderer.
        if (m_bottomChromePanel) {
            SDL_Surface* barSurf = m_bottomChromePanel->GetSurface();
            if (barSurf) {
                int barHeight = (int)std::lround(m_bottomChromePanel->GetHeight() * m_displayMetrics.densityY);
                int barOffY = H - barHeight;
                if (barOffY >= dstRect.y) {
                    SDL_Rect bd = { 0, barOffY, W, barHeight };
                    EnUiCanvas::BlitScaled(barSurf, nullptr, winSurf, &bd);
                }
            }
        }
    } else {
        // Clear background, then the full CPU composite (terrain+sprites).
        EnUiCanvas::FillRect(winSurf, nullptr, SDL_MapRGB(winSurf->format, 0, 0, 0));
        SDL_Surface* map = m_mapZoomScale > 1.0f ? GetSoftwareMapSurface(true) : nullptr;
        if (m_mapZoomScale > 1.0f && !map) { m_zoomPresentationFailed = true; SetDirty(); return; }
        if (map) {
            BlitZoomedMap(map, winSurf, dstRect, m_mapZoomScale);
            if (m_bottomChromePanel && m_bottomChromePanel->GetSurface()) {
                int barH = (int)std::lround(m_bottomChromePanel->GetHeight() * m_displayMetrics.densityY);
                SDL_Rect bar = { 0, H - barH, W, barH };
                EnUiCanvas::BlitScaled(m_bottomChromePanel->GetSurface(), nullptr, winSurf, &bar);
            }
        } else {
            EnUiCanvas::BlitScaled(m_surface, nullptr, winSurf, &dstRect);
        }
    }

    // Purple title bar across the top (full width — drawn at the same (0,0)
    // frame the button hit-testing assumes). Drawn before the gold so the
    // frame wraps its outer edge; the title text is inset past the gold below.
    if (m_movable)
        DrawTitleBar(winSurf, 0, 0, m_width);

    // Carved-gold Enemy Nations border around the WHOLE window, so the title
    // bar sits inside the frame and the top is fully bordered (matching the
    // original dialogs). Falls back to a silver raised bevel if art is missing.
    EnsureGoldArt();
    if (s_borderH || s_borderV)
        DrawGoldFrame(winSurf, 0, 0, W, H);
    else
        DrawRaisedBorder(winSurf, 0, 0, W, H, 4);

    if (m_ownRenderer)
        PresentOwn();                       // T0b: upload back-buffer + present via GPU
    else
        SDL_UpdateWindowSurface(m_ownWindow);
    m_dirty = false;
    m_lastRenderMs = GetTickCount();        // for the secondary-window present throttle

    // Reveal a deferred (load-time) window now that its content is drawn — but
    // only once the load has actually finished, so it still can't flash mid-load.
    // We're past the present, so the first visible frame already has full content.
    if (m_deferShow) {
        bool stillLoading = (m_detachOwner && m_detachOwner->GetCreateStatus()
                             && m_detachOwner->GetCreateStatus()->IsVisible());
        if (!stillLoading) {
            SDL_ShowWindow(m_ownWindow);
            SDL_RaiseWindow(m_ownWindow);
            m_deferShow = false;
        }
    }
}

bool SDL2Panel::HandleDetachedEvent(SDL_Event& event, int localX, int localY) {
    if (m_eventCallback)
        return m_eventCallback(event, localX, localY);
    return false;
}

// Manual edge/corner resize of the borderless own-window. We can't rely on the
// OS to resize a borderless window (SDL strips WS_THICKFRAME), so when the user
// presses an edge we capture the mouse and drive SDL_SetWindowSize/Position
// from the global cursor delta. The resulting SDL_WINDOWEVENT_SIZE_CHANGED /
// _MOVED events flow back through the compositor to resize the game surface and
// re-sync the MFC window.
bool SDL2Panel::HandleDetachedResize(SDL_Event& event) {
    if (EnDpi::IsWayland()) return false; // compositor-native hit test; global positions are unavailable
    if (!m_ownWindow) return false;
    const int GRIP = Chrome(RESIZE_BORDER + 2);  // a touch more forgiving than the hit-test

    if (m_dResizing) {
        if (event.type == SDL_MOUSEMOTION) {
            int gx = 0, gy = 0;
            Uint32 btns = SDL_GetGlobalMouseState(&gx, &gy);
            if (!(btns & SDL_BUTTON_LMASK)) {   // #46 self-heal: missed button-up. Apply the
                if (m_dPendValid) {             // pending size, then drop the resize latch +
                    SDL_SetWindowPosition(m_ownWindow, m_dPendWX, m_dPendWY);  // mouse capture.
                    SDL_SetWindowSize(m_ownWindow, m_dPendWW, m_dPendWH);
                    m_dPendValid = false;
                }
                m_dResizing = false;
                SDL_CaptureMouse(SDL_FALSE);
                return true;
            }
            int dx = gx - m_dStartMX, dy = gy - m_dStartMY;
            int nx = m_dStartWX, ny = m_dStartWY, nw = m_dStartWW, nh = m_dStartWH;
            if (m_dResizeEdge & 2) nw = m_dStartWW + dx;                        // right
            if (m_dResizeEdge & 1) { nw = m_dStartWW - dx; nx = m_dStartWX + dx; }  // left
            if (m_dResizeEdge & 8) nh = m_dStartWH + dy;                        // bottom
            if (m_dResizeEdge & 4) { nh = m_dStartWH - dy; ny = m_dStartWY + dy; }  // top
            int minW = MIN_WIDTH;
            int minH = MIN_HEIGHT + GetTitleBarHeight();
            if (nw < minW) { if (m_dResizeEdge & 1) nx -= (minW - nw); nw = minW; }
            if (nh < minH) { if (m_dResizeEdge & 4) ny -= (minH - nh); nh = minH; }
            // Remember the latest target so mouse-up can apply the exact final
            // size, then push to SDL at ~10 Hz. Each push fires SIZE_CHANGED,
            // which rebuilds the map DIB — too slow to run on every one of the
            // ~125 motion events/sec: doing so floods the event queue so the
            // main loop never drains it and never renders, so the window only
            // visibly resizes on mouse-up. Throttling lets the queue drain and
            // the loop repaint the content between steps for live feedback.
            m_dPendWX = nx; m_dPendWY = ny; m_dPendWW = nw; m_dPendWH = nh;
            m_dPendValid = true;
            uint32_t now = SDL_GetTicks();
            if (now - m_dLastApply >= 100) {
                m_dLastApply = now;
                SDL_SetWindowPosition(m_ownWindow, nx, ny);
                SDL_SetWindowSize(m_ownWindow, nw, nh);
                m_dPendValid = false;
            }
            return true;
        }
        if (event.type == SDL_MOUSEBUTTONUP) {
            // Apply the exact final size even if the last motion was throttled.
            if (m_dPendValid) {
                SDL_SetWindowPosition(m_ownWindow, m_dPendWX, m_dPendWY);
                SDL_SetWindowSize(m_ownWindow, m_dPendWW, m_dPendWH);
                m_dPendValid = false;
            }
            m_dResizing = false;
            SDL_CaptureMouse(SDL_FALSE);
            return true;
        }
        return true;  // swallow other events mid-resize
    }

    int mx, my;
    if (event.type == SDL_MOUSEMOTION) { mx = event.motion.x; my = event.motion.y; }
    else if (event.type == SDL_MOUSEBUTTONDOWN) { mx = event.button.x; my = event.button.y; }
    else return false;

    int w = 0, h = 0;
    SDL_GetWindowSize(m_ownWindow, &w, &h);
    int edge = 0;
    if (mx < GRIP)      edge |= 1;
    if (mx >= w - GRIP) edge |= 2;
    if (my < GRIP)      edge |= 4;
    if (my >= h - GRIP) edge |= 8;
    if (edge == 0) return false;

    if (event.type == SDL_MOUSEMOTION) {
        static SDL_Cursor* sWE = nullptr; static SDL_Cursor* sNS = nullptr;
        static SDL_Cursor* sNWSE = nullptr; static SDL_Cursor* sNESW = nullptr;
        if (!sWE) {
            sWE   = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_SIZEWE);
            sNS   = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_SIZENS);
            sNWSE = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_SIZENWSE);
            sNESW = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_SIZENESW);
        }
        bool l = edge & 1, r = edge & 2, t = edge & 4, b = edge & 8;
        if ((l && t) || (r && b))      SDL_SetCursor(sNWSE);
        else if ((r && t) || (l && b)) SDL_SetCursor(sNESW);
        else if (l || r)               SDL_SetCursor(sWE);
        else                           SDL_SetCursor(sNS);
        return true;  // consume so the edge doesn't fall through to content hover
    }

    // MOUSEBUTTONDOWN on an edge → begin manual resize.
    if (event.button.button == SDL_BUTTON_LEFT) {
        m_dResizing = true;
        m_dResizeEdge = edge;
        SDL_GetGlobalMouseState(&m_dStartMX, &m_dStartMY);
        SDL_GetWindowPosition(m_ownWindow, &m_dStartWX, &m_dStartWY);
        SDL_GetWindowSize(m_ownWindow, &m_dStartWW, &m_dStartWH);
        m_dLastApply = 0;       // first motion applies immediately
        m_dPendValid = false;
        SDL_CaptureMouse(SDL_TRUE);
        return true;
    }
    return false;
}

// Manual title-bar drag of the borderless own-window. Mirrors HandleDetachedResize:
// capture the mouse and drive SDL_SetWindowPosition from the global cursor delta,
// so we never enter the OS modal move loop (which would freeze the render loop).
// Resize is checked BEFORE this (edges win), so by here an edge press has already
// been claimed. Returns true if the event was consumed.
bool SDL2Panel::HandleDetachedDrag(SDL_Event& event) {
    if (EnDpi::IsWayland()) return false;
    if (!m_ownWindow) return false;

    if (m_dDragging) {
        if (event.type == SDL_MOUSEMOTION) {
            int gx = 0, gy = 0;
            Uint32 btns = SDL_GetGlobalMouseState(&gx, &gy);
            if (!(btns & SDL_BUTTON_LMASK)) {   // #46 self-heal: missed button-up left the
                m_dDragging = false;            // drag latched + mouse captured (swallows
                SDL_CaptureMouse(SDL_FALSE);    // Cmd-Tab). Clear it on the next motion.
                return true;
            }
            SDL_SetWindowPosition(m_ownWindow,
                                  m_dDragStartWX + (gx - m_dDragStartMX),
                                  m_dDragStartWY + (gy - m_dDragStartMY));
            return true;
        }
        if (event.type == SDL_MOUSEBUTTONUP) {
            m_dDragging = false;
            SDL_CaptureMouse(SDL_FALSE);
            return true;
        }
        return true;  // swallow other events mid-drag
    }

    if (event.type != SDL_MOUSEBUTTONDOWN || event.button.button != SDL_BUTTON_LEFT)
        return false;

    int w = 0, h = 0;
    SDL_GetWindowSize(m_ownWindow, &w, &h);
    int tbH  = GetTitleBarHeight();
    int grip = Chrome(RESIZE_BORDER);
    int px = event.button.x, py = event.button.y;

    // Title-bar band only, excluding the resize grips (handled earlier) and the
    // caption buttons (min/max/close act on their own mouse-up — starting a drag
    // here would swallow that mouse-up and the button would look dead). The
    // button geometry matches the old DetachedPanelHitTest / DrawTitleBar layout.
    if (tbH <= 0 || py < grip || py >= tbH || px < grip || px >= w - grip)
        return false;
    {
        int byTop  = (tbH - Chrome(TITLE_BTN_H)) / 2;
        int closeX = w - 2 - Chrome(TITLE_BTN_W);
        int minX   = closeX - 2 * (Chrome(TITLE_BTN_W) + 1);
        if (py >= byTop && py < byTop + Chrome(TITLE_BTN_H) &&
            px >= minX && px < closeX + Chrome(TITLE_BTN_W))
            return false;  // on a caption button — let the click reach HandleEvent
    }

#if defined(__linux__)
    // Linux/X11: hand the drag to the window manager (Mutter) via _NET_WM_MOVERESIZE
    // instead of driving it ourselves. A borderless SDL window + SDL_SetWindowPosition
    // gets CLAMPED by Mutter to the work area, so a near-fullscreen area map can't be
    // dragged off-screen / into the top-left strut / onto another monitor (#55). The WM's
    // interactive move positions freely (matches Windows). Mutter drives until button-up;
    // we resync on the resulting SDL_WINDOWEVENT_MOVED (OnOwnWindowMoved). Falls through to
    // the manual drag if the WM move can't start (non-X11 / older WM).
    // Default ON; EN_WM_MOVE=0 forces the legacy manual (clamped) drag as a fallback.
    if (!(getenv("EN_WM_MOVE") && getenv("EN_WM_MOVE")[0] == '0')) {
        int gx = 0, gy = 0;
        SDL_GetGlobalMouseState(&gx, &gy);
        extern bool EnStartX11WindowMove(SDL_Window*, int, int);
        if (EnStartX11WindowMove(m_ownWindow, gx, gy))
            return true;
    }
#endif
    SDL_GetGlobalMouseState(&m_dDragStartMX, &m_dDragStartMY);
    SDL_GetWindowPosition(m_ownWindow, &m_dDragStartWX, &m_dDragStartWY);
    m_dDragging = true;
    SDL_CaptureMouse(SDL_TRUE);
    return true;
}
