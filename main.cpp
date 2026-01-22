#include <windows.h>

#undef max

#undef min

#include <windowsx.h>
#include "ui_panel.h"
#include "app_visibility.h"
#include "token_list.h"
#include "location_list.h"
#include <vector>
#include <string>
#include <cwchar>
#include <cwctype>
#include <cmath>
#include <algorithm>
#include <gdiplus.h>
#include <commdlg.h>
#include "board_types.h"
#include "fov.h"
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "Comdlg32.lib")

using namespace Gdiplus;

// Types are provided by board_types.h: POINTF, Wall, Door, Token

// Forward decl: LOS region builder used by tooltip/drawing
static HRGN BuildCurrentFovRegion();

// Save API (implemented in Save_Maps.cpp)
bool SaveSceneToFile(const wchar_t* path,
    const std::vector<Token>& tokens,
    const std::vector<Wall>& walls,
    const std::vector<Door>& doors,
    const std::vector<Location>& locations,
    int gridSize,
    bool gridVisible,
    float bgScale,
    int bgOffsetX,
    int bgOffsetY,
    const std::wstring& bgImagePath);

bool LoadSceneFromFile(const wchar_t* path,
    std::vector<Token>& tokens,
    std::vector<Wall>& walls,
    std::vector<Door>& doors,
    std::vector<Location>& locations,
    int& gridSize,
    bool& gridVisible,
    float& bgScale,
    int& bgOffsetX,
    int& bgOffsetY,
    std::wstring& bgImagePath);

static const int DEFAULT_GRID = 50;
static const int BOLD_EVERY = 5;

static std::vector<Token> g_tokens;
static bool g_snap = true;
static int g_grid = DEFAULT_GRID;
static int g_dragIndex = -1;
static POINTF g_dragOffsetW = {0,0}; // mouse - token center during drag (world space)
static HFONT g_font = nullptr;
static bool g_deleteMode = false; // toggled by UI panel
static bool g_wallMode = false;   // toggled by UI panel (stub for future add-walls feature)
static bool g_isGMMode = true;    // GM mode gate (stub; always true for now)
static bool g_showGrid = true;     // grid visibility toggle (GM UI)
static bool g_showFOV = true;     // toggle FOV overlay
static float g_fovRange = 600.0f; // adjustable line-of-sight range in world pixels
static int   g_fovRays  = 256;    // adjustable number of rays (quality/perf)

// Wall drawing state
static std::vector<Wall> g_walls;           // committed walls
static bool g_isDrawingWall = false;        // currently building a wall
static std::vector<POINTF> g_currWallPts;   // in-progress points
static POINT g_mousePos = {0,0};            // current mouse pos (for preview)
static int g_hoverTokenIndex = -1;          // hovered token index for tooltip
static int g_hoverLocationIndex = -1;       // hovered location index for tooltip
static bool g_isLoadingScene = false;       // guard to avoid re-entrant painting/timer during scene loads
// Game View: follow-a-token selection and idle mouse tracking
static int  g_followTokenIndex = -1;        // -1 = none; valid index to gently move mouse toward
static DWORD g_lastUserMouseTick = 0;       // last time user moved mouse (for idle detection)
// Follow smoothing state (screen space)
static double g_followCursorX = 0.0, g_followCursorY = 0.0; // last commanded screen position
static bool   g_followCursorValid = false;
static float  g_followVelX = 0.0f, g_followVelY = 0.0f;     // velocity in px/s
static POINT  g_lastFollowClientPos = { -10000, -10000 };    // last commanded client pos (to detect synthetic moves)
static bool   g_lastFollowClientValid = false;

// Middle-mouse panning state
static bool g_isPanning = false;
static POINT g_panStart = {0,0};
static int g_panStartOffX = 0, g_panStartOffY = 0;
static bool g_trackingMouseLeave = false;   // Track WM_MOUSELEAVE for tooltip hide
// GM utility: pick-location mode centers camera on next left click
static bool g_pickLocationMode = false;

// Door drawing state
static std::vector<Door> g_doors;           // doors (toggleable segments)
static bool g_doorMode = false;             // toggled by UI panel
static bool g_isDrawingDoor = false;        // currently placing a door (awaiting second click)
static POINTF g_doorStart = {0,0};          // first click position in world

// Location markers (added via "Add Location"): stored in world coordinates with name + map association
static std::vector<Location> g_locations;

// Background image state
static ULONG_PTR g_gdiplusToken = 0;
static Image* g_bgImage = nullptr;
static float g_bgScale = 1.0f; // 0.1 .. 3.0
static int g_bgOffsetX = 0;    // panning offset in pixels
static int g_bgOffsetY = 0;    // panning offset in pixels
static int g_viewW = 0, g_viewH = 0; // client size cache
static std::wstring g_bgImagePath;    // path for persistence
static std::wstring g_currentScenePath; // last saved/loaded scene path (for auto-save in Game View)
static float g_bgAlpha = 1.0f;        // 0.0 (transparent) .. 1.0 (opaque)
static bool g_isFullscreen = false;   // borderless fullscreen state
static DWORD g_savedStyle = 0, g_savedExStyle = 0; // windowed style backup
static WINDOWPLACEMENT g_savedPlacement = { sizeof(WINDOWPLACEMENT) }; // windowed placement backup
// Transient status overlay (e.g., autosave messages)
static std::wstring g_statusText;     // text to show
static DWORD        g_statusUntil = 0; // GetTickCount() deadline for message visibility

// Cached per-token FOV visibility (updated each frame in Paint)
static std::vector<bool> g_tokenInFov; // true if token center is inside players' FOV in Game View

bool App_TokenIsInFov(int index) {
    // If index invalid or no data yet, default-allow to avoid hiding info incorrectly in editor
    if (index < 0) return true;
    if ((size_t)index >= g_tokenInFov.size()) return true;
    return g_tokenInFov[index];
}

// Show a non-blocking status message overlay for a short time
static inline void ShowStatusNow(HWND hWnd, const std::wstring& text, DWORD durationMs = 1800) {
    g_statusText = text;
    g_statusUntil = GetTickCount() + durationMs;
    if (hWnd && IsWindow(hWnd)) InvalidateRect(hWnd, nullptr, FALSE);
}

// Track the current scene path centrally so all loaders update it consistently
static void App_SetCurrentScenePath(const std::wstring& path) {
    g_currentScenePath = path;
}
static void App_ClearCurrentScenePath() {
    g_currentScenePath.clear();
}

// Utility: get executable directory for autosave fallback
static std::wstring GetExeDir() {
    wchar_t buf[MAX_PATH] = L"";
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n == 0) return L".";
    std::wstring p(buf, n);
    size_t pos = p.find_last_of(L"\\/");
    if (pos != std::wstring::npos) p.erase(pos);
    return p;
}

// Unified scene save helper used by Save button and Game View autosave
static bool App_SaveCurrentScene(HWND hWnd, bool promptIfNoPath, bool showErrors) {
    std::wstring path = g_currentScenePath;
    if (path.empty() && promptIfNoPath) {
        wchar_t file[1024] = L"";
        OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hWnd;
        ofn.lpstrFilter = L"Scene Files (*.json)\0*.json\0All Files (*.*)\0*.*\0\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = (DWORD)(sizeof(file)/sizeof(file[0]));
        ofn.lpstrDefExt = L"json";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (GetSaveFileNameW(&ofn)) {
            path = file;
            g_currentScenePath = path;
        }
    }
    if (path.empty()) return false;
    if (!SaveSceneToFile(path.c_str(), g_tokens, g_walls, g_doors, g_locations, g_grid, g_showGrid, g_bgScale, g_bgOffsetX, g_bgOffsetY, g_bgImagePath)) {
        if (showErrors) MessageBoxW(hWnd, L"Failed to save scene.", L"TokenBoard", MB_OK | MB_ICONERROR);
        return false;
    }
    return true;
}

// Forward declarations for screen/world transforms (definitions below)
static inline int to_screen_x(int wx);
static inline int to_screen_y(int wy);
static inline int to_world_x(int sx);
static inline int to_world_y(int sy);

static inline float dist2(float x1, float y1, float x2, float y2) {
    float dx = x1 - x2, dy = y1 - y2; return dx*dx + dy*dy; }

// Floating tooltip for hovered location name
static void DrawLocationTooltip(HDC hdc, const RECT& rc) {
    if (g_hoverLocationIndex < 0 || g_hoverLocationIndex >= (int)g_locations.size()) return;
    if (g_isPanning || g_dragIndex >= 0 || g_isDrawingWall || g_isDrawingDoor) return;
    const Location& loc = g_locations[g_hoverLocationIndex];
    if (!loc.visible) return;
    if (loc.name.empty()) return;

    // Measure text
    HFONT oldF = (HFONT)SelectObject(hdc, g_font);
    SetBkMode(hdc, TRANSPARENT);
    RECT tr{0,0,0,0};
    DrawTextW(hdc, loc.name.c_str(), (int)loc.name.size(), &tr, DT_CALCRECT | DT_SINGLELINE);
    int padX = 8, padY = 4;
    int w = (tr.right - tr.left) + padX * 2;
    int h = (tr.bottom - tr.top) + padY * 2;

    // Position above the location marker (14x14 square)
    int sx = to_screen_x((int)loc.pos.x);
    int sy = to_screen_y((int)loc.pos.y);
    // In Game View, hide tooltip if marker is outside LOS
    if (UiPanel_IsGameView()) {
        HRGN hFov = BuildCurrentFovRegion();
        bool inside = !hFov || PtInRegion(hFov, sx, sy);
        if (hFov) DeleteObject(hFov);
        if (!inside) { SelectObject(hdc, oldF); return; }
    }
    int half = 7; // marker half-size
    int left = sx - w / 2;
    int top = sy - half - h - 8;
    if (top < rc.top + 4) top = sy + half + 8;
    if (left < rc.left + 4) left = rc.left + 4;
    if (left + w > rc.right - 4) left = rc.right - 4 - w;

    RECT box{ left, top, left + w, top + h };
    HBRUSH bg = CreateSolidBrush(RGB(25, 26, 31));
    HBRUSH border = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(hdc, &box, bg);
    FrameRect(hdc, &box, border);

    RECT textRc{ left + padX, top + padY, left + w - padX, top + h - padY };
    SetTextColor(hdc, RGB(240, 240, 240));
    DrawTextW(hdc, loc.name.c_str(), (int)loc.name.size(), &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    DeleteObject(bg);
    DeleteObject(border);
    SelectObject(hdc, oldF);
}

// Floating tooltip for hovered token name
static void DrawTokenTooltip(HDC hdc, const RECT& rc) {
    if (g_hoverTokenIndex < 0 || g_hoverTokenIndex >= (int)g_tokens.size()) return;
    if (g_isPanning || g_dragIndex >= 0 || g_isDrawingWall || g_isDrawingDoor) return;
    const Token& t = g_tokens[g_hoverTokenIndex];
    // If a location is hovered, prefer showing the location tooltip instead
    if (g_hoverLocationIndex >= 0) return;
    if (!t.visible) return;
    if (t.label.empty()) return;
    // In Game View, suppress enemy tooltip if outside FOV (GM secrecy)
    if (UiPanel_IsGameView() && t.isEnemy) {
        if (!App_TokenIsInFov(g_hoverTokenIndex)) return;
    }

    // Measure text
    HFONT oldF = (HFONT)SelectObject(hdc, g_font);
    SetBkMode(hdc, TRANSPARENT);
    RECT tr{0,0,0,0};
    DrawTextW(hdc, t.label.c_str(), (int)t.label.size(), &tr, DT_CALCRECT | DT_SINGLELINE);
    int padX = 8, padY = 4;
    int w = (tr.right - tr.left) + padX * 2;
    int h = (tr.bottom - tr.top) + padY * 2;

    // Position above the token; if not enough space, place below
    int sx = to_screen_x((int)t.pos.x);
    int sy = to_screen_y((int)t.pos.y);
    int rpx = (int)std::lround((float)t.r * g_bgScale);
    int left = sx - w / 2;
    int top = sy - rpx - h - 8;
    if (top < rc.top + 4) top = sy + rpx + 8;
    if (left < rc.left + 4) left = rc.left + 4;
    if (left + w > rc.right - 4) left = rc.right - 4 - w;

    RECT box{ left, top, left + w, top + h };
    HBRUSH bg = CreateSolidBrush(RGB(25, 26, 31));
    HBRUSH border = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(hdc, &box, bg);
    FrameRect(hdc, &box, border);

    RECT textRc{ left + padX, top + padY, left + w - padX, top + h - padY };
    SetTextColor(hdc, RGB(240, 240, 240));
    DrawTextW(hdc, t.label.c_str(), (int)t.label.size(), &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    DeleteObject(bg);
    DeleteObject(border);
    SelectObject(hdc, oldF);
}

// Toggle borderless fullscreen for the main window
static void ToggleFullscreen(HWND hWnd) {
    if (!g_isFullscreen) {
        // Save windowed styles and placement
        g_savedStyle = (DWORD)GetWindowLongPtrW(hWnd, GWL_STYLE);
        g_savedExStyle = (DWORD)GetWindowLongPtrW(hWnd, GWL_EXSTYLE);
        g_savedPlacement.length = sizeof(WINDOWPLACEMENT);
        GetWindowPlacement(hWnd, &g_savedPlacement);

        // Determine target monitor and bounds
        HMONITOR mon = MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{}; mi.cbSize = sizeof(mi);
        GetMonitorInfoW(mon, &mi);

        // Remove overlapped styles to make it borderless
        DWORD fsStyle = g_savedStyle & ~(WS_OVERLAPPEDWINDOW);
        SetWindowLongPtrW(hWnd, GWL_STYLE, fsStyle);
        SetWindowLongPtrW(hWnd, GWL_EXSTYLE, g_savedExStyle & ~(WS_EX_WINDOWEDGE));

        // Resize to cover the entire monitor
        SetWindowPos(hWnd, HWND_TOP,
            mi.rcMonitor.left, mi.rcMonitor.top,
            mi.rcMonitor.right - mi.rcMonitor.left,
            mi.rcMonitor.bottom - mi.rcMonitor.top,
            SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);

        g_isFullscreen = true;
    } else {
        // Restore styles and window placement
        SetWindowLongPtrW(hWnd, GWL_STYLE, g_savedStyle);
        SetWindowLongPtrW(hWnd, GWL_EXSTYLE, g_savedExStyle);
        SetWindowPlacement(hWnd, &g_savedPlacement);
        SetWindowPos(hWnd, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        g_isFullscreen = false;
    }
    InvalidateRect(hWnd, nullptr, FALSE);
}

static inline int snapi(int v, int s) { return (int)std::lround((double)v / s) * s; }
static inline int snap_celli(int v, int s) { int cell = (int)std::floor((double)v / s); return cell * s + s/2; }

// Distance from point to segment squared
static inline float dist_pt_seg2(float px, float py, float x1, float y1, float x2, float y2) {
    float vx = x2 - x1, vy = y2 - y1;
    float wx = px - x1, wy = py - y1;
    float c1 = vx*wx + vy*wy;
    if (c1 <= 0) return dist2(px, py, x1, y1);
    float c2 = vx*vx + vy*vy;
    if (c2 <= 1e-6f) return dist2(px, py, x1, y1); // degenerate
    float t = c1 / c2; if (t >= 1) return dist2(px, py, x2, y2);
    float projx = x1 + t*vx, projy = y1 + t*vy;
    return dist2(px, py, projx, projy);
}

#if 0 // Disabled duplicate: screen-space version; use the world-space version below.
static int HitTestWall(POINT pt) {
    const float tol = 6.0f; // pixels
    const float tol2 = tol*tol;
    // test segments first
    for (int wi = (int)g_walls.size()-1; wi >= 0; --wi) {
        const auto& w = g_walls[wi];
        if (w.pts.size() >= 2) {
            for (size_t i = 1; i < w.pts.size(); ++i) {
                float d2 = dist_pt_seg2((float)pt.x, (float)pt.y, w.pts[i-1].x, w.pts[i-1].y, w.pts[i].x, w.pts[i].y);
                if (d2 <= tol2) return wi;
            }
        }
        // also allow click near a node
        for (const auto& p : w.pts) {
            if (dist2((float)pt.x, (float)pt.y, p.x, p.y) <= tol2) return wi;
        }
    }
    return -1;
}
#endif

static void AddDefaultToken(RECT rc) {
    Token t{};
    t.pos.x = (rc.right - rc.left) * 0.5f;
    t.pos.y = (rc.bottom - rc.top) * 0.5f;
    t.r = 24;
    t.color = RGB(46, 204, 113); // green
    t.label = L"T" + std::to_wstring(g_tokens.size()+1);
    t.img = nullptr; t.imgPath.clear();
    t.losRange = g_fovRange;
    t.visible = true;
    t.isEnemy = false; // default new tokens to player (non-enemy)
    if (g_snap) { t.pos.x = (float)snap_celli((int)t.pos.x, g_grid); t.pos.y = (float)snap_celli((int)t.pos.y, g_grid); }
    g_tokens.push_back(t);
}

static void DrawGrid(HDC hdc, RECT rc) {
    HPEN thin = CreatePen(PS_SOLID, 1, RGB(42,45,55));
    HPEN bold = CreatePen(PS_SOLID, 1, RGB(58,61,71));

    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    // Grid in world units, transformed by camera scale + offset
    int originX = g_bgOffsetX;
    int originY = g_bgOffsetY;

    // Step in screen pixels between grid lines (uniform camera zoom)
    int step = std::max(1, (int)std::lround((float)g_grid * g_bgScale));

    // Find first vertical line on screen >= 0
    int startX = (int)std::floor((-originX) / (double)step) * step + originX;
    int startY = (int)std::floor((-originY) / (double)step) * step + originY;

    // Determine world index for bolding
    int baseIdxX = (int)std::floor(((double)(startX - originX)) / (double)step);
    int baseIdxY = (int)std::floor(((double)(startY - originY)) / (double)step);

    for (int k = 0, x = startX; x <= w + step; x += step, ++k) {
        int idx = baseIdxX + k;
        HPEN use = (idx % BOLD_EVERY == 0 ? bold : thin);
        HPEN old = (HPEN)SelectObject(hdc, use);
        MoveToEx(hdc, x, 0, nullptr); LineTo(hdc, x, h);
        SelectObject(hdc, old);
    }
    for (int k = 0, y = startY; y <= h + step; y += step, ++k) {
        int idx = baseIdxY + k;
        HPEN use = (idx % BOLD_EVERY == 0 ? bold : thin);
        HPEN old = (HPEN)SelectObject(hdc, use);
        MoveToEx(hdc, 0, y, nullptr); LineTo(hdc, w, y);
        SelectObject(hdc, old);
    }

    DeleteObject(thin);
    DeleteObject(bold);
}

// Camera transform: uniform zoom for all world elements (background, tokens, walls, grid)
static inline int to_screen_x(int wx) {
    // sx = wx * scale + offsetX
    return (int)std::lround((float)wx * g_bgScale + (float)g_bgOffsetX);
}
static inline int to_screen_y(int wy) {
    // sy = wy * scale + offsetY
    return (int)std::lround((float)wy * g_bgScale + (float)g_bgOffsetY);
}
static inline int to_world_x(int sx) {
    // wx = (sx - offsetX) / scale
    return (int)std::lround(((float)sx - (float)g_bgOffsetX) / std::max(g_bgScale, 1e-6f));
}
static inline int to_world_y(int sy) {
    // wy = (sy - offsetY) / scale
    return (int)std::lround(((float)sy - (float)g_bgOffsetY) / std::max(g_bgScale, 1e-6f));
}

// --- Simple input helpers ---
static bool PromptForMapFile(HWND owner, std::wstring& outPath) {
    wchar_t file[1024] = L"";
    OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Map Files (*.map;*.json;*.png;*.jpg)\0*.map;*.json;*.png;*.jpg\0All Files (*.*)\0*.*\0\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = (DWORD)(sizeof(file)/sizeof(file[0]));
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) { outPath = file; return true; }
    return false;
}

struct TextPromptState { HWND hWnd{}; HWND hEdit{}; std::wstring* out{}; bool done=false; bool result=false; std::wstring title; std::wstring prompt; };

static LRESULT CALLBACK TextPromptWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    TextPromptState* st = (TextPromptState*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
        st = (TextPromptState*)cs->lpCreateParams;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)st);
        // controls
        CreateWindowExW(0, L"STATIC", st->prompt.c_str(), WS_CHILD|WS_VISIBLE, 12, 12, 336, 20, hWnd, (HMENU)0, nullptr, nullptr);
        st->hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL, 12, 38, 336, 24, hWnd, (HMENU)1001, nullptr, nullptr);
        CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD|WS_VISIBLE|WS_TABSTOP, 180, 72, 80, 26, hWnd, (HMENU)IDOK, nullptr, nullptr);
        CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD|WS_VISIBLE|WS_TABSTOP, 268, 72, 80, 26, hWnd, (HMENU)IDCANCEL, nullptr, nullptr);
        SetWindowTextW(hWnd, st->title.c_str());
        SetFocus(st->hEdit);
        return 0; }
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDOK: {
            int len = GetWindowTextLengthW(st->hEdit);
            std::wstring tmp;
            if (len > 0) {
                tmp.resize(len + 1);
                int got = GetWindowTextW(st->hEdit, tmp.data(), len + 1);
                if (got >= 0) tmp.resize(got); else tmp.clear();
            }
            if (st->out) *st->out = tmp;
            st->result = true; st->done = true; DestroyWindow(hWnd); return 0; }
        case IDCANCEL:
            st->result = false; st->done = true; DestroyWindow(hWnd); return 0;
        }
        break;
    case WM_CLOSE:
        st->result = false; st->done = true; DestroyWindow(hWnd); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static bool PromptForText(HWND owner, const wchar_t* title, const wchar_t* prompt, std::wstring& out) {
    static bool sReg = false;
    if (!sReg) {
        WNDCLASSW wc{}; wc.lpfnWndProc = TextPromptWndProc; wc.hInstance = (HINSTANCE)GetWindowLongPtr(owner, GWLP_HINSTANCE);
        wc.lpszClassName = L"TT_TextPrompt"; wc.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        sReg = RegisterClassW(&wc) != 0;
    }
    TextPromptState st{}; st.out = &out; st.title = title; st.prompt = prompt;
    HWND hDlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"TT_TextPrompt", title, WS_CAPTION|WS_SYSMENU|WS_POPUP, CW_USEDEFAULT, CW_USEDEFAULT, 368, 140, owner, nullptr, (HINSTANCE)GetWindowLongPtr(owner, GWLP_HINSTANCE), &st);
    if (!hDlg) return false;
    // center
    RECT rcW{}; GetWindowRect(owner, &rcW); RECT rcD{}; GetWindowRect(hDlg, &rcD);
    int dx = (rcW.left + rcW.right)/2 - (rcD.right - rcD.left)/2;
    int dy = (rcW.top + rcW.bottom)/2 - (rcD.bottom - rcD.top)/2;
    SetWindowPos(hDlg, HWND_TOPMOST, dx, dy, 0, 0, SWP_NOSIZE|SWP_SHOWWINDOW);
    // modal loop
    MSG msg;
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            SendMessageW(hDlg, WM_COMMAND, IDOK, 0);
            continue;
        } else if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            SendMessageW(hDlg, WM_COMMAND, IDCANCEL, 0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return st.result;
}

// --- Keyboard movement (smooth pan) state ---
static bool g_moveLeft = false, g_moveRight = false, g_moveUp = false, g_moveDown = false; // set by Ctrl+WASD
static float g_camVelX = 0.0f, g_camVelY = 0.0f; // pixels/second in screen space
static double g_camAccumX = 0.0, g_camAccumY = 0.0; // sub-pixel accumulators
static DWORD g_lastUpdateTick = 0; // for delta time
static const UINT TIMER_ID_STARTUP = 1;
static const UINT TIMER_ID_UPDATE  = 2; // ~60 FPS update

static inline int ClampI(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
static inline float ClampF(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

static inline bool IsEnemy(const Token& t) {
    return t.isEnemy;
}

static void DrawToken(HDC hdc, const Token& t) {
    // no drop shadow; just compute radius in screen pixels
    int rpx = (int)std::lround((float)t.r * g_bgScale);

    int cx = to_screen_x((int)t.pos.x);
    int cy = to_screen_y((int)t.pos.y);
    if (t.img) {
        Graphics gfx(hdc);
        int diam = rpx * 2;
        Rect dest(cx - rpx, cy - rpx, diam, diam);
        // Clip to circle for a round token look
        GraphicsPath path; path.AddEllipse(dest);
        Region clip(&path);
        Region oldClip; gfx.GetClip(&oldClip);
        gfx.SetClip(&clip, CombineModeReplace);
        gfx.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        gfx.DrawImage(t.img, dest);
        gfx.SetClip(&oldClip, CombineModeReplace);
        // no outline for image-backed tokens (per preference)
    } else {
        HBRUSH br = CreateSolidBrush(t.color);
        HPEN   brd = CreatePen(PS_SOLID, 2, RGB(255,255,255));
        HBRUSH oldB2 = (HBRUSH)SelectObject(hdc, br);
        HPEN   oldP2 = (HPEN)SelectObject(hdc, brd);
        Ellipse(hdc, cx - rpx, cy - rpx, cx + rpx, cy + rpx);
        SelectObject(hdc, oldB2); SelectObject(hdc, oldP2);
        DeleteObject(br); DeleteObject(brd);
    }
    // (label removed; shown as a floating tooltip on hover)
}

static void DrawEnemies(HDC hdc) {
    SetBkMode(hdc, TRANSPARENT);
    HFONT oldF = (HFONT)SelectObject(hdc, g_font);
    for (const auto& t : g_tokens) if (IsEnemy(t) && t.visible) DrawToken(hdc, t);
    SelectObject(hdc, oldF);
}

static void DrawPlayers(HDC hdc) {
    SetBkMode(hdc, TRANSPARENT);
    HFONT oldF = (HFONT)SelectObject(hdc, g_font);
    for (const auto& t : g_tokens) if (!IsEnemy(t) && t.visible) DrawToken(hdc, t);
    SelectObject(hdc, oldF);
}

// Build current FOV region for the view using players (non-enemy tokens) and occluders
static HRGN BuildCurrentFovRegion() {
    // Guard invalid view size (can be 0 during initial/transition paints)
    if (g_viewW <= 0 || g_viewH <= 0) return nullptr;
    RECT rc{ 0, 0, g_viewW, g_viewH };
    // Build origins (players only) and per-range
    std::vector<POINTF> origins; origins.reserve(g_tokens.size());
    std::vector<float>  losRanges; losRanges.reserve(g_tokens.size());
    for (const auto& t : g_tokens) if (!IsEnemy(t)) { origins.push_back(t.pos); losRanges.push_back(t.losRange); }
    if (origins.empty()) return nullptr; // nothing to show/clip
    // Occluders: walls + visible doors
    std::vector<Wall> occ; occ.reserve(g_walls.size() + g_doors.size());
    occ.insert(occ.end(), g_walls.begin(), g_walls.end());
    for (const auto& d : g_doors) if (d.visible) occ.push_back(Wall{ std::vector<POINTF>{ d.a, d.b } });
    // Build region; caller owns and must DeleteObject(HRGN)
    return Fov_BuildVisibilityHRGN_Varying(rc, origins, occ, g_bgOffsetX, g_bgOffsetY, g_bgScale, losRanges, g_fovRays);
}

// Draw square location markers (screen-space fixed size) at stored world positions
static void DrawLocations(HDC hdc) {
    const int half = 7; // 14x14 square
    HBRUSH fill = CreateSolidBrush(RGB(255, 200, 80));
    HBRUSH border = CreateSolidBrush(RGB(25, 26, 31));
    HRGN hFov = nullptr;
    bool limitByFov = UiPanel_IsGameView();
    if (limitByFov) hFov = BuildCurrentFovRegion();
    for (const auto& loc : g_locations) {
        if (!loc.visible) continue;
        int sx = to_screen_x((int)loc.pos.x);
        int sy = to_screen_y((int)loc.pos.y);
        if (limitByFov && hFov && !PtInRegion(hFov, sx, sy)) continue;
        RECT r{ sx - half, sy - half, sx + half, sy + half };
        FillRect(hdc, &r, fill);
        FrameRect(hdc, &r, border);
    }
    if (hFov) DeleteObject(hFov);
    DeleteObject(fill);
    DeleteObject(border);
}

// Hit-test for location markers in screen space (matches DrawLocations square size)
static int HitTestLocationScreen(POINT pt) {
    const int half = 7;
    HRGN hFov = nullptr;
    bool limitByFov = UiPanel_IsGameView();
    if (limitByFov) hFov = BuildCurrentFovRegion();
    for (int i = (int)g_locations.size() - 1; i >= 0; --i) {
        if (!g_locations[i].visible) continue;
        int sx = to_screen_x((int)g_locations[i].pos.x);
        int sy = to_screen_y((int)g_locations[i].pos.y);
        if (limitByFov && hFov && !PtInRegion(hFov, sx, sy)) continue;
        RECT r{ sx - half, sy - half, sx + half, sy + half };
        if (pt.x >= r.left && pt.x <= r.right && pt.y >= r.top && pt.y <= r.bottom) { if (hFov) DeleteObject(hFov); return i; }
    }
    if (hFov) DeleteObject(hFov);
    return -1;
}

static void DrawWalls(HDC hdc) {
    // Pen styles
    HPEN wallPen = CreatePen(PS_SOLID, 3, RGB(200,200,200));
    HPEN previewPen = CreatePen(PS_DOT, 2, RGB(255,220,100));
    HBRUSH nodeBrush = CreateSolidBrush(RGB(255,220,100));
    HBRUSH wallNodeBrush = CreateSolidBrush(RGB(180,180,180));

    // Draw committed walls
    for (const auto& w : g_walls) {
        if (w.pts.size() < 2) continue;
        HPEN oldP = (HPEN)SelectObject(hdc, wallPen);
        MoveToEx(hdc, to_screen_x((int)w.pts[0].x), to_screen_y((int)w.pts[0].y), nullptr);
        for (size_t i = 1; i < w.pts.size(); ++i) {
            LineTo(hdc, to_screen_x((int)w.pts[i].x), to_screen_y((int)w.pts[i].y));
        }
        SelectObject(hdc, oldP);
        // draw nodes for committed wall
        for (const auto& p : w.pts) {
            RECT r{ to_screen_x((int)p.x) - 3, to_screen_y((int)p.y) - 3, to_screen_x((int)p.x) + 3, to_screen_y((int)p.y) + 3 };
            HBRUSH oldB = (HBRUSH)SelectObject(hdc, wallNodeBrush);
            FillRect(hdc, &r, wallNodeBrush);
            SelectObject(hdc, oldB);
        }
    }

    // Draw in-progress wall
    if (g_isDrawingWall && !g_currWallPts.empty()) {
        HPEN oldPP = (HPEN)SelectObject(hdc, previewPen);
        MoveToEx(hdc, to_screen_x((int)g_currWallPts[0].x), to_screen_y((int)g_currWallPts[0].y), nullptr);
        for (size_t i = 1; i < g_currWallPts.size(); ++i) {
            LineTo(hdc, to_screen_x((int)g_currWallPts[i].x), to_screen_y((int)g_currWallPts[i].y));
        }
        // preview to mouse
        const POINTF& last = g_currWallPts.back();
        MoveToEx(hdc, to_screen_x((int)last.x), to_screen_y((int)last.y), nullptr);
        LineTo(hdc, g_mousePos.x, g_mousePos.y); // mouse is already in screen space
        SelectObject(hdc, oldPP);
        // nodes
        for (const auto& p : g_currWallPts) {
            RECT r{ to_screen_x((int)p.x) - 3, to_screen_y((int)p.y) - 3, to_screen_x((int)p.x) + 3, to_screen_y((int)p.y) + 3 };
            HBRUSH oldB = (HBRUSH)SelectObject(hdc, nodeBrush);
            FillRect(hdc, &r, nodeBrush);
            SelectObject(hdc, oldB);
        }
    }

    DeleteObject(wallPen);
    DeleteObject(previewPen);
    DeleteObject(nodeBrush);
    DeleteObject(wallNodeBrush);
}

static void DrawDoors(HDC hdc) {
    // Doors draw like walls when visible. Preview when placing.
    HPEN doorPen = CreatePen(PS_SOLID, 3, RGB(200,200,200));
    HPEN previewPen = CreatePen(PS_DOT, 2, RGB(255,220,100));
    HBRUSH nodeBrush = CreateSolidBrush(RGB(200,200,200));

    // Draw committed doors (visible only)
    for (const auto& d : g_doors) {
        if (!d.visible) continue;
        HPEN oldP = (HPEN)SelectObject(hdc, doorPen);
        MoveToEx(hdc, to_screen_x((int)d.a.x), to_screen_y((int)d.a.y), nullptr);
        LineTo(hdc, to_screen_x((int)d.b.x), to_screen_y((int)d.b.y));
        SelectObject(hdc, oldP);
        // endpoints
        RECT ra{ to_screen_x((int)d.a.x) - 3, to_screen_y((int)d.a.y) - 3, to_screen_x((int)d.a.x) + 3, to_screen_y((int)d.a.y) + 3 };
        RECT rb{ to_screen_x((int)d.b.x) - 3, to_screen_y((int)d.b.y) - 3, to_screen_x((int)d.b.x) + 3, to_screen_y((int)d.b.y) + 3 };
        HBRUSH oldB = (HBRUSH)SelectObject(hdc, nodeBrush);
        FillRect(hdc, &ra, nodeBrush);
        FillRect(hdc, &rb, nodeBrush);
        SelectObject(hdc, oldB);
    }

    // Draw in-progress door preview
    if (g_doorMode && g_isDrawingDoor) {
        HPEN oldPP = (HPEN)SelectObject(hdc, previewPen);
        MoveToEx(hdc, to_screen_x((int)g_doorStart.x), to_screen_y((int)g_doorStart.y), nullptr);
        LineTo(hdc, g_mousePos.x, g_mousePos.y);
        SelectObject(hdc, oldPP);
        RECT r{ to_screen_x((int)g_doorStart.x) - 3, to_screen_y((int)g_doorStart.y) - 3, to_screen_x((int)g_doorStart.x) + 3, to_screen_y((int)g_doorStart.y) + 3 };
        HBRUSH oldB = (HBRUSH)SelectObject(hdc, nodeBrush);
        FillRect(hdc, &r, nodeBrush);
        SelectObject(hdc, oldB);
    }

    DeleteObject(doorPen);
    DeleteObject(previewPen);
    DeleteObject(nodeBrush);
}

static void DrawBackground(HDC hdc, const RECT& rcClient) {
    if (!g_bgImage) return;
    Graphics gfx(hdc);
    int imgW = (int)g_bgImage->GetWidth();
    int imgH = (int)g_bgImage->GetHeight();
    if (imgW <= 0 || imgH <= 0) return;

    int dstW = (int)(imgW * g_bgScale);
    int dstH = (int)(imgH * g_bgScale);

    int viewW = rcClient.right - rcClient.left;
    int viewH = rcClient.bottom - rcClient.top;

    // Top-left of image in screen space is the camera offset
    int x = rcClient.left + g_bgOffsetX;
    int y = rcClient.top  + g_bgOffsetY;

    Rect dest(x, y, dstW, dstH);
    gfx.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    gfx.DrawImage(g_bgImage, dest, 0, 0, imgW, imgH, UnitPixel);

    // cache view for transforms
    g_viewW = viewW; g_viewH = viewH;
}

static int HitTestToken(POINT pt) {
    POINT pWorld{ to_world_x(pt.x), to_world_y(pt.y) };
    for (int i = (int)g_tokens.size()-1; i >= 0; --i) {
        const auto& t = g_tokens[i];
        if (!t.visible) continue;
        if (dist2((float)pWorld.x, (float)pWorld.y, t.pos.x, t.pos.y) <= (float)(t.r*t.r)) return i;
    }
    return -1;
}

#if 1
// Active world-space HitTestWall: convert mouse (screen) to world and test against walls
static int HitTestWall(POINT pt) {
    POINT pWorld{ to_world_x(pt.x), to_world_y(pt.y) };
    const float tol = (g_bgScale > 0.0f ? 6.0f / g_bgScale : 6.0f); // ~6px in screen space
    const float tol2 = tol*tol;
    // test segments first
    for (int wi = (int)g_walls.size()-1; wi >= 0; --wi) {
        const auto& w = g_walls[wi];
        if (w.pts.size() >= 2) {
            for (size_t i = 1; i < w.pts.size(); ++i) {
                float d2 = dist_pt_seg2((float)pWorld.x, (float)pWorld.y, w.pts[i-1].x, w.pts[i-1].y, w.pts[i].x, w.pts[i].y);
                if (d2 <= tol2) return wi;
            }
        }
        // also allow click near a node
        for (const auto& p : w.pts) {
            if (dist2((float)pWorld.x, (float)pWorld.y, p.x, p.y) <= tol2) return wi;
        }
    }
    return -1;
}
#endif
#if 1
// Door hit-test in world space (similar tolerance as walls)
static int HitTestDoor(POINT pt) {
    POINT pWorld{ to_world_x(pt.x), to_world_y(pt.y) };
    const float tol = (g_bgScale > 0.0f ? 6.0f / g_bgScale : 6.0f);
    const float tol2 = tol * tol;
    for (int di = (int)g_doors.size() - 1; di >= 0; --di) {
        const auto& d = g_doors[di];
        float d2 = dist_pt_seg2((float)pWorld.x, (float)pWorld.y, d.a.x, d.a.y, d.b.x, d.b.y);
        if (d2 <= tol2) return di;
        if (dist2((float)pWorld.x, (float)pWorld.y, d.a.x, d.a.y) <= tol2) return di;
        if (dist2((float)pWorld.x, (float)pWorld.y, d.b.x, d.b.y) <= tol2) return di;
    }
    return -1;
}
#endif
#if 0 // Duplicate HitTestWall (screen-space). Disabled; use world-space version below.
static int HitTestWall(POINT pt) {
    const float tol = 6.0f; // pixels
    const float tol2 = tol*tol;
    for (int wi = (int)g_walls.size()-1; wi >= 0; --wi) {
        const auto& w = g_walls[wi];
        if (w.pts.size() >= 2) {
            for (size_t i = 1; i < w.pts.size(); ++i) {
                float d2 = dist_pt_seg2((float)pt.x, (float)pt.y, w.pts[i-1].x, w.pts[i-1].y, w.pts[i].x, w.pts[i].y);
                if (d2 <= tol2) return wi;
            }
        }
        for (const auto& p : w.pts) {
            if (dist2((float)pt.x, (float)pt.y, p.x, p.y) <= tol2) return wi;
        }
    }
    return -1;
}
#endif

static void EnsureFont(HDC hdc) {
    if (g_font) return;
    LOGFONTW lf{}; lf.lfHeight = -18; lf.lfWeight = FW_BOLD; wcscpy_s(lf.lfFaceName, L"Segoe UI");
    g_font = CreateFontIndirectW(&lf);
    UiPanel_SetFont(g_font);
    TokenList_SetFont(g_font);
    LocationList_SetFont(g_font);
}

static void Paint(HWND hWnd) {
    PAINTSTRUCT ps; HDC hdc = BeginPaint(hWnd, &ps);
    RECT rc; GetClientRect(hWnd, &rc);
    if (g_isLoadingScene) {
        // Minimal paint while loading to avoid touching data structures being swapped
        HBRUSH bg = CreateSolidBrush(RGB(30,31,37));
        FillRect(hdc, &rc, bg); DeleteObject(bg);
        EndPaint(hWnd, &ps);
        return;
    }

    // double buffer
    HDC mdc = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right-rc.left, rc.bottom-rc.top);
    HBITMAP oldBmp = (HBITMAP)SelectObject(mdc, bmp);

    EnsureFont(mdc);
    // Clear background first so grid and image draw predictably
    HBRUSH bg = CreateSolidBrush(RGB(30,31,37));
    FillRect(mdc, &rc, bg); DeleteObject(bg);
    // Always draw background (also in Game View) so location loads show immediately
    DrawBackground(mdc, rc);
    if (g_showGrid) { DrawGrid(mdc, rc); }
    DrawWalls(mdc);
    DrawDoors(mdc);
    // Build player FOV region occluders: walls + visible doors
    std::vector<POINTF> origins; origins.reserve(g_tokens.size());
    for (const auto& t : g_tokens) if (!IsEnemy(t)) origins.push_back(t.pos);
    std::vector<float> losRanges; losRanges.reserve(origins.size());
    for (const auto& t : g_tokens) if (!IsEnemy(t)) losRanges.push_back(t.losRange);
    std::vector<Wall> occ; occ.reserve(g_walls.size() + g_doors.size());
    occ.insert(occ.end(), g_walls.begin(), g_walls.end());
    for (const auto& d : g_doors) if (d.visible) occ.push_back(Wall{ std::vector<POINTF>{ d.a, d.b } });
    HRGN hFov = Fov_BuildVisibilityHRGN_Varying(rc, origins, occ, g_bgOffsetX, g_bgOffsetY, g_bgScale, losRanges, g_fovRays);
    // Update per-token FOV mask for use by other panels (Game View secrecy rules)
    g_tokenInFov.assign(g_tokens.size(), true);
    if (UiPanel_IsGameView()) {
        for (size_t i = 0; i < g_tokens.size(); ++i) {
            const Token& t = g_tokens[i];
            int sx = to_screen_x((int)t.pos.x);
            int sy = to_screen_y((int)t.pos.y);
            bool inside = (hFov == nullptr) ? true : !!PtInRegion(hFov, sx, sy);
            g_tokenInFov[i] = inside;
        }
    }
    if (hFov) SelectClipRgn(mdc, hFov);
    DrawEnemies(mdc); // enemies only where visible
    SelectClipRgn(mdc, nullptr);
    // FOV overlay for ambience
    Fov_DrawOverlay_Varying(mdc, rc, origins, occ, g_bgOffsetX, g_bgOffsetY, g_bgScale, g_showFOV, g_bgAlpha, losRanges, g_fovRays);
    DrawPlayers(mdc);
    // Draw location markers last so they appear above tokens and overlays
    DrawLocations(mdc);
    // Draw hovered tooltips above everything (location has priority over token)
    DrawLocationTooltip(mdc, rc);
    DrawTokenTooltip(mdc, rc);

    // Transient status overlay (e.g., autosave message)
    if (!g_statusText.empty() && (g_statusUntil == 0 || GetTickCount() <= g_statusUntil)) {
        HFONT oldF2 = (HFONT)SelectObject(mdc, g_font);
        SetBkMode(mdc, TRANSPARENT);
        RECT tr{0,0,0,0};
        DrawTextW(mdc, g_statusText.c_str(), (int)g_statusText.size(), &tr, DT_CALCRECT | DT_SINGLELINE);
        int padX = 12, padY = 8;
        int w = (tr.right - tr.left) + padX * 2;
        int h = (tr.bottom - tr.top) + padY * 2;
        int left = rc.left + 12;
        int top  = rc.bottom - h - 12;
        RECT box{ left, top, left + w, top + h };
        HBRUSH bg = CreateSolidBrush(RGB(25, 26, 31));
        HBRUSH border = CreateSolidBrush(RGB(255, 255, 255));
        FillRect(mdc, &box, bg);
        FrameRect(mdc, &box, border);
        RECT tx{ left + padX, top + padY, left + w - padX, top + h - padY };
        SetTextColor(mdc, RGB(240, 240, 240));
        DrawTextW(mdc, g_statusText.c_str(), (int)g_statusText.size(), &tx, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DeleteObject(bg); DeleteObject(border);
        SelectObject(mdc, oldF2);
    }

    // (HUD text moved into the UI panel)

    BitBlt(hdc, 0, 0, rc.right-rc.left, rc.bottom-rc.top, mdc, 0, 0, SRCCOPY);
    SelectObject(mdc, oldBmp);
    if (hFov) DeleteObject(hFov);
    DeleteObject(bmp); DeleteDC(mdc);

    EndPaint(hWnd, &ps);
}

static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        RECT rc; GetClientRect(hWnd, &rc);
        AddDefaultToken(rc);
        SetFocus(hWnd);
        // Defer opening UI panel until window is shown to avoid z-order issues
        SetTimer(hWnd, TIMER_ID_STARTUP, 120, nullptr);
        // Smooth camera update timer (~60 FPS)
        SetTimer(hWnd, TIMER_ID_UPDATE, 16, nullptr);
        g_lastUpdateTick = GetTickCount();
        // Initialize Token List panel and bind data
        TokenList_Init((HINSTANCE)GetWindowLongPtr(hWnd, GWLP_HINSTANCE), hWnd);
        TokenList_BindTokens(&g_tokens);
        // Initialize Locations List panel and bind data
        LocationList_Init((HINSTANCE)GetWindowLongPtr(hWnd, GWLP_HINSTANCE), hWnd);
        LocationList_BindLocations(&g_locations);
        return 0; }
    case WM_PAINT:
        Paint(hWnd); return 0;
    case WM_SIZE:
        InvalidateRect(hWnd, nullptr, FALSE); return 0;
    case WM_ERASEBKGND:
        // We draw the entire client area with double-buffering. Avoid flicker.
        return 1;
    case WM_LBUTTONDOWN: {
        g_mousePos = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        // In Game View, clicking a location marker loads its scene
        if (UiPanel_IsGameView()) {
            int li = HitTestLocationScreen(g_mousePos);
            if (li >= 0) {
                if (!g_locations[li].mapPath.empty()) {
                    PostMessageW(hWnd, WM_APP + 16, (WPARAM)li, 0);
                } else {
                    MessageBoxW(hWnd, L"This location has no associated scene file.", L"TokenBoard", MB_OK | MB_ICONINFORMATION);
                }
                return 0;
            }
        }
        // If in Add Location mode (GM View), place a square marker at the clicked world point and prompt for map/name, then exit the mode
        if (g_pickLocationMode && g_isGMMode && UiPanel_GetActiveTab() == UiPanelTab::GMView) {
            int x = g_mousePos.x, y = g_mousePos.y;
            int wx = to_world_x(x), wy = to_world_y(y);
            bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
            bool snapOn = g_snap ^ alt;
            if (snapOn) { wx = snap_celli(wx, g_grid); wy = snap_celli(wy, g_grid); }
            Location loc{}; loc.visible = true; loc.pos.x = (float)wx; loc.pos.y = (float)wy;
            // Choose map file (optional)
            std::wstring chosenMap;
            if (PromptForMapFile(hWnd, chosenMap)) loc.mapPath = chosenMap;
            // Name prompt (optional)
            std::wstring name;
            if (PromptForText(hWnd, L"Location Name", L"Enter location name:", name) && !name.empty()) {
                loc.name = name;
            } else {
                // default: use file stem if available, otherwise sequential name
                if (!loc.mapPath.empty()) {
                    const wchar_t* p = loc.mapPath.c_str(); const wchar_t* lastSlash = wcsrchr(p, L'\\');
                    const wchar_t* base = lastSlash ? lastSlash + 1 : p; const wchar_t* dot = wcsrchr(base, L'.');
                    if (dot && dot > base) loc.name.assign(base, dot - base); else loc.name = base;
                } else {
                    loc.name = L"Location " + std::to_wstring(g_locations.size() + 1);
                }
            }
            g_locations.push_back(std::move(loc));
            g_pickLocationMode = false;
            UiPanel_SetLocationHighlight(false);
            InvalidateRect(hWnd, nullptr, FALSE);
            return 0;
        }
        if (g_wallMode && g_isGMMode) {
            // Wall drawing flow: first click starts, subsequent clicks add vertices
            int x = g_mousePos.x, y = g_mousePos.y;
            // Convert to world space and snap in world pixels
            bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
            bool shf = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            int wx = to_world_x(x), wy = to_world_y(y);
            bool snapOn = g_snap ^ alt;
            if (snapOn) { wx = snap_celli(wx, g_grid); wy = snap_celli(wy, g_grid); }
            POINTF p{ (float)wx, (float)wy };
            if (!g_isDrawingWall) {
                g_isDrawingWall = true;
                g_currWallPts.clear();
                g_currWallPts.push_back(p);
            } else {
                // Shift-constrain to horizontal/vertical from last vertex
                if (shf && !g_currWallPts.empty()) {
                    const POINTF& last = g_currWallPts.back();
                    float dx = p.x - last.x;
                    float dy = p.y - last.y;
                    if (fabsf(dx) >= fabsf(dy)) p.y = last.y; else p.x = last.x;
                }
                // add a directional change/vertex
                g_currWallPts.push_back(p);
            }
            InvalidateRect(hWnd, nullptr, FALSE);
        } else if (g_doorMode && g_isGMMode) {
            // Door placement: first click sets start, second click commits the door
            int x = g_mousePos.x, y = g_mousePos.y;
            bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
            bool shf = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            int wx = to_world_x(x), wy = to_world_y(y);
            bool snapOn = g_snap ^ alt;
            if (snapOn) { wx = snap_celli(wx, g_grid); wy = snap_celli(wy, g_grid); }
            POINTF p{ (float)wx, (float)wy };
            if (!g_isDrawingDoor) {
                g_isDrawingDoor = true;
                g_doorStart = p;
            } else {
                // Commit door
                if (shf) {
                    float dx = p.x - g_doorStart.x;
                    float dy = p.y - g_doorStart.y;
                    if (fabsf(dx) >= fabsf(dy)) p.y = g_doorStart.y; else p.x = g_doorStart.x;
                }
                if (!(p.x == g_doorStart.x && p.y == g_doorStart.y)) {
                    Door d{ g_doorStart, p, true };
                    g_doors.push_back(d);
                }
                g_isDrawingDoor = false;
            }
            InvalidateRect(hWnd, nullptr, FALSE);
        } else {
            int i = HitTestToken(g_mousePos);
            if (i >= 0) {
                g_dragIndex = i;
                g_dragOffsetW.x = (float)g_mousePos.x - (float)to_screen_x((int)g_tokens[i].pos.x);
                g_dragOffsetW.y = (float)g_mousePos.y - (float)to_screen_y((int)g_tokens[i].pos.y);
                SetCapture(hWnd);
            } else {
                int di = HitTestDoor(g_mousePos);
                if (di >= 0 && g_isGMMode) {
                    g_doors[di].visible = !g_doors[di].visible;
                    InvalidateRect(hWnd, nullptr, FALSE);
                    return 0;
                }
            }
        }
        return 0; }
    case WM_APP + 17: { // Toggle location visibility (wParam=index)
        int idx = (int)wParam;
        if (idx >= 0 && idx < (int)g_locations.size()) {
            g_locations[idx].visible = !g_locations[idx].visible;
            InvalidateRect(hWnd, nullptr, FALSE);
            LocationList_Invalidate();
        }
        return 0; }
    case WM_APP + 18: { // Toggle Fullscreen from UI panel
        ToggleFullscreen(hWnd);
        UiPanel_SetFullscreenHighlight(g_isFullscreen);
        return 0; }
    case WM_MOUSEMOVE:
        g_mousePos.x = GET_X_LPARAM(lParam);
        g_mousePos.y = GET_Y_LPARAM(lParam);
        {
            // Ignore synthetic mouse moves caused by our own SetCursorPos during follow
            bool synthetic = false;
            if (g_lastFollowClientValid) {
                int dx = std::abs(g_mousePos.x - g_lastFollowClientPos.x);
                int dy = std::abs(g_mousePos.y - g_lastFollowClientPos.y);
                synthetic = (dx <= 1 && dy <= 1);
            }
            if (!synthetic) {
                g_lastUserMouseTick = GetTickCount();
            }
        }
        {
            // Feed Token List panel with current mouse coords and hovered token
            int wx = to_world_x(g_mousePos.x);
            int wy = to_world_y(g_mousePos.y);
            TokenList_SetMouseCoords(wx, wy, g_mousePos.x, g_mousePos.y);
            LocationList_SetMouseCoords(wx, wy, g_mousePos.x, g_mousePos.y);
            POINT pt{ g_mousePos.x, g_mousePos.y };
            int hover = HitTestToken(pt);
            if (hover != g_hoverTokenIndex) {
                g_hoverTokenIndex = hover;
                InvalidateRect(hWnd, nullptr, FALSE);
            }
            int locHover = HitTestLocationScreen(pt);
            if (locHover != g_hoverLocationIndex) {
                g_hoverLocationIndex = locHover;
                InvalidateRect(hWnd, nullptr, FALSE);
            }
            // Start tracking mouse leave so we can hide tooltip when cursor exits
            if (!g_trackingMouseLeave) {
                TRACKMOUSEEVENT tme{}; tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE; tme.hwndTrack = hWnd;
                if (TrackMouseEvent(&tme)) g_trackingMouseLeave = true;
            }
            TokenList_SetHoveredIndex(hover);
            LocationList_SetHoveredIndex(locHover);
            bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
            if (g_isPanning) {
                int dx = g_mousePos.x - g_panStart.x;
                int dy = g_mousePos.y - g_panStart.y;
                g_bgOffsetX = g_panStartOffX + dx;
                g_bgOffsetY = g_panStartOffY + dy;
                InvalidateRect(hWnd, nullptr, FALSE);
            } else if (g_dragIndex >= 0) {
                POINT pt{ g_mousePos.x, g_mousePos.y };
                float nxf = (float)pt.x - g_dragOffsetW.x;
                float nyf = (float)pt.y - g_dragOffsetW.y;
                int wx = to_world_x((int)std::lround(nxf));
                int wy = to_world_y((int)std::lround(nyf));
                bool snapOn = g_snap ^ alt;
                if (snapOn) { wx = snap_celli(wx, g_grid); wy = snap_celli(wy, g_grid); }
                g_tokens[g_dragIndex].pos.x = (float)wx;
                g_tokens[g_dragIndex].pos.y = (float)wy;
                InvalidateRect(hWnd, nullptr, FALSE);
            } else if (g_isDrawingWall || g_isDrawingDoor) {
                // just update preview
                InvalidateRect(hWnd, nullptr, FALSE);
            }
        }
        return 0;
    case WM_MOUSELEAVE:
        g_trackingMouseLeave = false;
        if (g_hoverTokenIndex != -1) { g_hoverTokenIndex = -1; InvalidateRect(hWnd, nullptr, FALSE); }
        if (g_hoverLocationIndex != -1) { g_hoverLocationIndex = -1; InvalidateRect(hWnd, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONUP:
        if (g_dragIndex >= 0) { g_dragIndex = -1; ReleaseCapture(); }
        return 0;
    case WM_MBUTTONDOWN: {
        // Begin panning the background
        g_isPanning = true;
        g_panStart.x = GET_X_LPARAM(lParam);
        g_panStart.y = GET_Y_LPARAM(lParam);
        g_panStartOffX = g_bgOffsetX;
        g_panStartOffY = g_bgOffsetY;
        SetCapture(hWnd);
        return 0; }
    case WM_MBUTTONUP:
        if (g_isPanning) { g_isPanning = false; ReleaseCapture(); }
        return 0;
    case WM_RBUTTONDOWN: {
        if (g_deleteMode) {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            // try locations first (they draw above others)
            int li = HitTestLocationScreen(pt);
            if (li >= 0 && li < (int)g_locations.size()) {
                g_locations.erase(g_locations.begin() + li);
                if (g_hoverLocationIndex == li) g_hoverLocationIndex = -1;
                InvalidateRect(hWnd, nullptr, FALSE);
                LocationList_Invalidate();
                return 0;
            }
            int i = HitTestToken(pt);
            if (i >= 0 && i < (int)g_tokens.size()) {
                if (g_tokens[i].img) { delete g_tokens[i].img; g_tokens[i].img = nullptr; }
                g_tokens.erase(g_tokens.begin() + i);
                InvalidateRect(hWnd, nullptr, FALSE);
                return 0;
            }
            // try walls
            int wi = HitTestWall(pt);
            if (wi >= 0 && wi < (int)g_walls.size()) {
                g_walls.erase(g_walls.begin() + wi);
                InvalidateRect(hWnd, nullptr, FALSE);
                return 0;
            }
            // try doors
            int di = HitTestDoor(pt);
            if (di >= 0 && di < (int)g_doors.size()) {
                g_doors.erase(g_doors.begin() + di);
                InvalidateRect(hWnd, nullptr, FALSE);
                return 0;
            }
        } else if (g_wallMode && g_isGMMode && g_isDrawingWall) {
            // Finish the current wall on right-click (do not add extra vertex)
            if (g_currWallPts.size() >= 2) {
                g_walls.push_back(Wall{ g_currWallPts });
            }
            g_currWallPts.clear();
            g_isDrawingWall = false;
            InvalidateRect(hWnd, nullptr, FALSE);
            return 0;
        } else if (g_doorMode && g_isGMMode && g_isDrawingDoor) {
            // Cancel current door placement on right-click
            g_isDrawingDoor = false;
            InvalidateRect(hWnd, nullptr, FALSE);
            return 0;
        }
        break; }
    case WM_LBUTTONDBLCLK: {
        // Quick finish for wall drawing
        if (g_wallMode && g_isGMMode && g_isDrawingWall) {
            if (g_currWallPts.size() >= 2) {
                g_walls.push_back(Wall{ g_currWallPts });
            }
            g_currWallPts.clear();
            g_isDrawingWall = false;
            InvalidateRect(hWnd, nullptr, FALSE);
            return 0;
        }
        return 0; }
    case WM_APP + 1: { // Place Player from UI panel
        RECT rc; GetClientRect(hWnd, &rc);
        AddDefaultToken(rc);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0; }
    case WM_APP + 2: { // Place Enemy from UI panel
        RECT rc; GetClientRect(hWnd, &rc);
        // Create a red enemy token variant
        Token t{};
        t.pos.x = (rc.right - rc.left) * 0.5f;
        t.pos.y = (rc.bottom - rc.top) * 0.5f;
        t.r = 24;
        t.color = RGB(231, 76, 60); // red
        t.label = L"E" + std::to_wstring(g_tokens.size()+1);
        t.img = nullptr; t.imgPath.clear();
        t.losRange = g_fovRange; // value is ignored for enemies but kept initialized
        t.visible = true;
        t.isEnemy = true; // ensure persistent enemy classification
        if (g_snap) { t.pos.x = (float)snap_celli((int)t.pos.x, g_grid); t.pos.y = (float)snap_celli((int)t.pos.y, g_grid); }
        g_tokens.push_back(t);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0; }
    case WM_APP + 3: { // Toggle/Set delete mode from UI panel
        // Semantics: wParam==1 => enable, wParam==0 => disable, otherwise toggle
        bool newDel;
        if (wParam == 1) newDel = true;
        else if (wParam == 0) newDel = false;
        else newDel = !g_deleteMode;
        // If enabling delete mode, turn off wall mode for safety and cancel in-progress wall
        if (!g_deleteMode && newDel) {
            if (g_wallMode) {
                g_wallMode = false;
                if (g_isDrawingWall) { g_currWallPts.clear(); g_isDrawingWall = false; }
            }
            if (g_doorMode) {
                g_doorMode = false;
                if (g_isDrawingDoor) { g_isDrawingDoor = false; }
            }
        }
        g_deleteMode = newDel;
        return 0; }
    case WM_APP + 4: { // Add Walls from UI panel
        bool newState = !g_wallMode;
        g_wallMode = newState; // set explicit state
        // Cancel any in-progress wall if turning off
        if (!g_wallMode && g_isDrawingWall) { g_currWallPts.clear(); g_isDrawingWall = false; InvalidateRect(hWnd, nullptr, FALSE); }
        // If turning on walls, turn off door mode
        if (g_wallMode) { if (g_isDrawingDoor) g_isDrawingDoor = false; g_doorMode = false; }
        return 0; }
    case WM_APP + 9: { // Add Doors from UI panel
        bool newState = !g_doorMode;
        g_doorMode = newState;
        if (!g_doorMode && g_isDrawingDoor) { g_isDrawingDoor = false; InvalidateRect(hWnd, nullptr, FALSE); }
        if (g_doorMode) {
            // ensure walls and delete mode are off when enabling doors
            if (g_isDrawingWall) { g_currWallPts.clear(); g_isDrawingWall = false; }
            g_wallMode = false;
            g_deleteMode = false;
        }
        return 0; }
    case WM_APP + 5: { // Load Background Image
        wchar_t file[1024] = L"";
        OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hWnd;
        ofn.lpstrFilter = L"Image Files (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0All Files (*.*)\0*.*\0\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = (DWORD)(sizeof(file)/sizeof(file[0]));
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) {
            // Load image
            if (g_bgImage) { delete g_bgImage; g_bgImage = nullptr; }
            g_bgImage = Image::FromFile(file, FALSE);
            if (g_bgImage && g_bgImage->GetLastStatus() == Ok) {
                g_bgImagePath = file;
                InvalidateRect(hWnd, nullptr, FALSE);
            } else {
                if (g_bgImage) { delete g_bgImage; g_bgImage = nullptr; }
                g_bgImagePath.clear();
                MessageBoxW(hWnd, L"Failed to load image.", L"TokenBoard", MB_OK | MB_ICONERROR);
            }
        }
        return 0; }
    case WM_APP + 6: { // Set Background Scale percent in wParam (10..300)
        int pct = (int)wParam; if (pct < 10) pct = 10; if (pct > 300) pct = 300;
        g_bgScale = pct / 100.0f;
        UiPanel_SetBgScalePercent(pct);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0; }
    case WM_APP + 20: { // Set FOV Shading Alpha percent in wParam (0..100)
        int pct = (int)wParam; if (pct < 0) pct = 0; if (pct > 100) pct = 100;
        g_bgAlpha = pct / 100.0f;
        UiPanel_SetBgAlphaPercent(pct);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0; }
    case WM_APP + 21: { // Set follow token index for Game View mouse attraction (-1 for none)
        int idx = (int)wParam;
        if (idx < -1) idx = -1;
        if (idx >= (int)g_tokens.size()) idx = -1;
        g_followTokenIndex = idx;
        // Keep Token List UI in sync if visible
        TokenList_SetFollowIndex(g_followTokenIndex);
        // Reset smoothing state
        if (g_followTokenIndex >= 0) {
            POINT cur{}; GetCursorPos(&cur);
            g_followCursorX = (double)cur.x; g_followCursorY = (double)cur.y;
            g_followCursorValid = true;
            g_followVelX = g_followVelY = 0.0f;
            g_lastFollowClientValid = false; // will be set after next SetCursorPos
        } else {
            g_followCursorValid = false;
            g_followVelX = g_followVelY = 0.0f;
            g_lastFollowClientValid = false;
        }
        return 0; }
    case WM_APP + 7: { // Toggle Token panel (Editor in GM/Tokens; read-only list in Game View)
        bool newVis = !TokenList_IsVisible();
        if (newVis) {
            TokenList_SetReadOnly(UiPanel_IsGameView());
        }
        TokenList_Show(newVis);
        UiPanel_SetTokenViewHighlight(newVis);
        return 0; }
    case WM_APP + 8: { // Set Token panel visibility (wParam: 1=show, 0=hide). Read-only in Game View.
        bool newState = (wParam != 0);
        if (newState) {
            TokenList_SetReadOnly(UiPanel_IsGameView());
        }
        TokenList_Show(newState);
        UiPanel_SetTokenViewHighlight(newState);
        return 0; }
    case WM_APP + 15: { // Toggle Locations list panel
        bool newVis = !LocationList_IsVisible();
        LocationList_Show(newVis);
        UiPanel_SetLocationsViewHighlight(newVis);
        return 0; }
    case WM_APP + 16: { // Load scene or background from a clicked location (wParam=index)
        if (g_isLoadingScene) return 0; // ignore if already loading
        int idx = (int)wParam;
        if (idx >= 0 && idx < (int)g_locations.size()) {
            // Copy the target path; do NOT keep a reference because g_locations will be swapped during load
            std::wstring loadPath = g_locations[idx].mapPath;
            if (!loadPath.empty()) {
                // Enter loading state to prevent re-entrant paint/timer and follow-cursor motion
                g_isLoadingScene = true; KillTimer(hWnd, TIMER_ID_UPDATE);
                g_followTokenIndex = -1; TokenList_SetFollowIndex(-1);
                g_followCursorValid = false; g_followVelX = g_followVelY = 0.0f; g_lastFollowClientValid = false;
                // Determine file extension
                std::wstring::size_type dot = loadPath.find_last_of(L'.');
                std::wstring ext = (dot != std::wstring::npos) ? loadPath.substr(dot) : L"";
                std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c){ return (wchar_t)towlower(c); });
                auto isImageExt = [](const std::wstring& e){ return e == L".png" || e == L".jpg" || e == L".jpeg" || e == L".bmp"; };
                // Auto-save current scene in Game View before switching (unified + silent fallback)
                if (UiPanel_IsGameView()) {
                    if (!App_SaveCurrentScene(hWnd, /*promptIfNoPath*/false, /*showErrors*/false)) {
                        std::wstring savePath = g_currentScenePath;
                        if (savePath.empty()) {
                            savePath = GetExeDir() + L"\\Autosave.json";
                            g_currentScenePath = savePath; // use autosave until user saves elsewhere
                        }
                        SaveSceneToFile(savePath.c_str(), g_tokens, g_walls, g_doors, g_locations, g_grid, g_showGrid, g_bgScale, g_bgOffsetX, g_bgOffsetY, g_bgImagePath);
                        ShowStatusNow(hWnd, L"Autosaved to " + savePath);
                    } else {
                        ShowStatusNow(hWnd, L"Autosaved to " + g_currentScenePath);
                    }
                }
                // Prepare temp containers (copy of WM_APP+12 flow)
                std::vector<Token> ntokens;
                std::vector<Wall>  nwalls;
                std::vector<Door>  ndoors;
                std::vector<Location> nlocations;
                int   ngrid = g_grid;
                bool  ngridVisible = g_showGrid;
                float nbgScale = g_bgScale;
                int   nOffX = g_bgOffsetX;
                int   nOffY = g_bgOffsetY;
                std::wstring nbgImagePath = g_bgImagePath;

                bool sceneLoaded = false;
                if (ext == L".json") {
                    sceneLoaded = LoadSceneFromFile(loadPath.c_str(), ntokens, nwalls, ndoors, nlocations, ngrid, ngridVisible, nbgScale, nOffX, nOffY, nbgImagePath);
                }

                if (sceneLoaded) {
                    // Temporarily unbind panels during swap to avoid painting mid-swap
                    TokenList_BindTokens(nullptr);
                    LocationList_BindLocations(nullptr);
                    // Free current images
                    if (g_bgImage) { delete g_bgImage; g_bgImage = nullptr; }
                    for (auto& t : g_tokens) { if (t.img) { delete t.img; t.img = nullptr; } }

                    // Commit new state
                    g_tokens = std::move(ntokens);
                    g_walls  = std::move(nwalls);
                    g_doors  = std::move(ndoors);
                    g_locations = std::move(nlocations);
                    g_grid = ngrid;
                    g_showGrid = ngridVisible;
                    g_bgScale = nbgScale;
                    g_bgOffsetX = nOffX;
                    g_bgOffsetY = nOffY;
                    g_bgImagePath = std::move(nbgImagePath);

                    // Reload background image
                    if (!g_bgImagePath.empty()) {
                        Image* img = Image::FromFile(g_bgImagePath.c_str(), FALSE);
                        if (img && img->GetLastStatus() == Ok) {
                            g_bgImage = img;
                        } else {
                            if (img) delete img;
                            g_bgImagePath.clear();
                        }
                    }

                    // Reload token images
                    for (auto& t : g_tokens) {
                        t.img = nullptr;
                        if (!t.imgPath.empty()) {
                            Image* im = Image::FromFile(t.imgPath.c_str(), FALSE);
                            if (im && im->GetLastStatus() == Ok) {
                                t.img = im;
                            } else {
                                if (im) delete im;
                            }
                        }
                    }

                    // Reset UI interaction state
                    g_dragIndex = -1;
                    g_isDrawingWall = false; g_currWallPts.clear();
                    g_isDrawingDoor = false;

                    // Sync UI with loaded scene settings
                    UiPanel_SetGridHighlight(g_showGrid);
                    UiPanel_SetSnapHighlight(g_snap);
                    UiPanel_SetBgScalePercent(ClampI((int)std::lround(g_bgScale * 100.0f), 10, 300));
                    // Clear hover indices after load to avoid stale references
                    g_hoverTokenIndex = -1;
                    g_hoverLocationIndex = -1;
                    TokenList_SetHoveredIndex(-1);
                    LocationList_SetHoveredIndex(-1);
                    // Clear follow index (tokens list changed)
                    g_followTokenIndex = -1;
                    // Ensure panels are bound to current vectors
                    TokenList_BindTokens(&g_tokens);
                    LocationList_BindLocations(&g_locations);
                    // Reset per-token FOV cache
                    g_tokenInFov.clear();
                    InvalidateRect(hWnd, nullptr, FALSE);
                    TokenList_Invalidate();
                    LocationList_Invalidate();
                    // Track current scene path for future auto-saves
                    App_SetCurrentScenePath(loadPath);
                    // Also autosave immediately after entering the new scene so its JSON timestamp updates
                    // (kept silent; no prompts or error UI during Game View navigation)
                    if (App_SaveCurrentScene(hWnd, /*promptIfNoPath*/false, /*showErrors*/false)) {
                        ShowStatusNow(hWnd, L"Autosaved to " + g_currentScenePath);
                    }
                    // Leave loading state
                    g_isLoadingScene = false; SetTimer(hWnd, TIMER_ID_UPDATE, 16, nullptr);
                } else if (isImageExt(ext)) {
                    // Background-only load: swap background image, clear tokens/walls/doors
                    TokenList_BindTokens(nullptr);
                    LocationList_BindLocations(nullptr);
                    if (g_bgImage) { delete g_bgImage; g_bgImage = nullptr; }
                    g_bgImagePath = loadPath;
                    Image* img = Image::FromFile(g_bgImagePath.c_str(), FALSE);
                    if (img && img->GetLastStatus() == Ok) {
                        g_bgImage = img;
                        g_tokens.clear();
                        g_walls.clear();
                        g_doors.clear();
                        // keep locations (global index still valid)
                        InvalidateRect(hWnd, nullptr, FALSE);
                        TokenList_Invalidate();
                        LocationList_Invalidate();
                        // Clear current scene path (image-only background)
                        App_ClearCurrentScenePath();
                        // Also clear follow index (tokens cleared)
                        g_followTokenIndex = -1;
                        // Ensure panels are bound and FOV cache reset
                        TokenList_BindTokens(&g_tokens);
                        LocationList_BindLocations(&g_locations);
                        g_tokenInFov.clear();
                        // Leave loading state
                        g_isLoadingScene = false; SetTimer(hWnd, TIMER_ID_UPDATE, 16, nullptr);
                    } else {
                        if (img) delete img;
                        MessageBoxW(hWnd, L"Failed to load background image for location.", L"TokenBoard", MB_OK | MB_ICONERROR);
                        // Leave loading state even on failure
                        g_isLoadingScene = false; SetTimer(hWnd, TIMER_ID_UPDATE, 16, nullptr);
                    }
                } else {
                    MessageBoxW(hWnd, L"Failed to load scene for location.", L"TokenBoard", MB_OK | MB_ICONERROR);
                    // Leave loading state on error
                    g_isLoadingScene = false; SetTimer(hWnd, TIMER_ID_UPDATE, 16, nullptr);
                }
            } else {
                MessageBoxW(hWnd, L"This location has no associated scene file.", L"TokenBoard", MB_OK | MB_ICONINFORMATION);
            }
        }
        return 0; }
    case WM_APP + 10: { // Toggle Grid visibility from UI panel
        g_showGrid = !g_showGrid;
        UiPanel_SetGridHighlight(g_showGrid);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0; }
    case WM_APP + 13: { // Toggle Snap-to-Grid from UI panel (GM view)
        g_snap = !g_snap;
        UiPanel_SetSnapHighlight(g_snap);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0; }
    case WM_APP + 14: { // Toggle Add Location (place marker on click) mode from UI panel
        // wParam: 1=enable, 0=disable; if unspecified, toggle
        if (wParam == 1) g_pickLocationMode = true;
        else if (wParam == 0) g_pickLocationMode = false;
        else g_pickLocationMode = !g_pickLocationMode;
        // Only meaningful in GM View; keep highlight in sync regardless
        UiPanel_SetLocationHighlight(g_pickLocationMode && UiPanel_GetActiveTab() == UiPanelTab::GMView);
        return 0; }
    case WM_APP + 11: { // Save Scene to file (unified)
        App_SaveCurrentScene(hWnd, /*promptIfNoPath*/true, /*showErrors*/true);
        return 0; }
    case WM_APP + 12: { // Load Scene from file
        wchar_t file[1024] = L"";
        OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hWnd;
        ofn.lpstrFilter = L"Scene Files (*.json)\0*.json\0All Files (*.*)\0*.*\0\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = (DWORD)(sizeof(file)/sizeof(file[0]));
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) {
            std::vector<Token> ntokens;
            std::vector<Wall>  nwalls;
            std::vector<Door>  ndoors;
            std::vector<Location> nlocations;
            int   ngrid = g_grid;
            bool  ngridVisible = g_showGrid;
            float nbgScale = g_bgScale;
            int   nOffX = g_bgOffsetX;
            int   nOffY = g_bgOffsetY;
            std::wstring nbgImagePath = g_bgImagePath;

            if (!LoadSceneFromFile(file, ntokens, nwalls, ndoors, nlocations, ngrid, ngridVisible, nbgScale, nOffX, nOffY, nbgImagePath)) {
                MessageBoxW(hWnd, L"Failed to load scene.", L"TokenBoard", MB_OK | MB_ICONERROR);
            } else {
                // Free current images
                if (g_bgImage) { delete g_bgImage; g_bgImage = nullptr; }
                for (auto& t : g_tokens) { if (t.img) { delete t.img; t.img = nullptr; } }

                // Commit new state
                g_tokens = std::move(ntokens);
                g_walls  = std::move(nwalls);
                g_doors  = std::move(ndoors);
                g_locations = std::move(nlocations);
                g_grid = ngrid;
                g_showGrid = ngridVisible;
                g_bgScale = nbgScale;
                g_bgOffsetX = nOffX;
                g_bgOffsetY = nOffY;
                g_bgImagePath = std::move(nbgImagePath);

                // Reload background image
                if (!g_bgImagePath.empty()) {
                    Image* img = Image::FromFile(g_bgImagePath.c_str(), FALSE);
                    if (img && img->GetLastStatus() == Ok) {
                        g_bgImage = img;
                    } else {
                        if (img) delete img;
                        g_bgImagePath.clear();
                    }
                }

                // Reload token images
                for (auto& t : g_tokens) {
                    t.img = nullptr;
                    if (!t.imgPath.empty()) {
                        Image* im = Image::FromFile(t.imgPath.c_str(), FALSE);
                        if (im && im->GetLastStatus() == Ok) {
                            t.img = im;
                        } else {
                            if (im) delete im;
                        }
                    }
                }

                // Reset UI interaction state
                g_dragIndex = -1;
                g_isDrawingWall = false; g_currWallPts.clear();
                g_isDrawingDoor = false;

                // Sync UI with loaded scene settings
                UiPanel_SetGridHighlight(g_showGrid);
                UiPanel_SetSnapHighlight(g_snap);
                UiPanel_SetBgScalePercent(ClampI((int)std::lround(g_bgScale * 100.0f), 10, 300));
                // Clear hover indices after load to avoid stale references
                g_hoverTokenIndex = -1;
                g_hoverLocationIndex = -1;
                TokenList_SetHoveredIndex(-1);
                LocationList_SetHoveredIndex(-1);
                // Clear follow index (tokens list changed)
                g_followTokenIndex = -1;
                InvalidateRect(hWnd, nullptr, FALSE);
                TokenList_Invalidate();
                LocationList_Invalidate();
                // Track current scene path for future auto-saves
                App_SetCurrentScenePath(file);
            }
        }
        return 0; }
    case WM_SYSKEYDOWN: // system keys
    case WM_KEYDOWN:
        // Quick toggle for Token panel:
        // - In Game View: show read-only list.
        // - In GM/Token tabs: show full editor.
        if (wParam == 'T') {
            bool isGame = UiPanel_IsGameView();
            bool newVis = !TokenList_IsVisible();
            if (newVis) { TokenList_SetReadOnly(isGame); }
            TokenList_Show(newVis);
            UiPanel_SetTokenViewHighlight(newVis);
            return 0;
        }
        if (wParam == VK_TAB) {
            UiPanel_Toggle((HINSTANCE)GetWindowLongPtr(hWnd, GWLP_HINSTANCE), hWnd);
            return 0;
        }
        {
            // Background panning:
            // - Arrow keys: discrete step.
            // - Ctrl+WASD: smooth via update timer (suppress default hotkeys on Ctrl+WASD).
            int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 40 : 10;
            bool handled = false;
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            switch (wParam) {
                case VK_LEFT:                    g_bgOffsetX += step; handled = true; break;
                case VK_RIGHT:                   g_bgOffsetX -= step; handled = true; break;
                case VK_UP:                      g_bgOffsetY += step; handled = true; break;
                case VK_DOWN:                    g_bgOffsetY -= step; handled = true; break;
                case 'A': if (ctrl) { handled = true; } break; // smooth pan handled in timer
                case 'D': if (ctrl) { handled = true; } break;
                case 'W': if (ctrl) { handled = true; } break;
                case 'S': if (ctrl) { handled = true; } break;
            }
            if (handled) { InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        }
        // Hotkeys: grid +/-, FOV toggle and tuning (no A/S bindings)
        if (wParam == VK_OEM_PLUS || wParam == VK_ADD) { g_grid = std::min(200, g_grid + 2); InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        if (wParam == VK_OEM_MINUS || wParam == VK_SUBTRACT) { g_grid = std::max(10, g_grid - 2); InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        if (wParam == 'F') { g_showFOV = !g_showFOV; InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        if (wParam == '1') { g_fovRange = std::max(50.0f, g_fovRange - 50.0f); InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        if (wParam == '2') { g_fovRange = std::min(5000.0f, g_fovRange + 50.0f); InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        if (wParam == '3') { g_fovRays = std::max(16, g_fovRays - 16); InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        if (wParam == '4') { g_fovRays = std::min(1024, g_fovRays + 16); InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        // ESC to cancel pick-location or drawing modes
        if (wParam == VK_ESCAPE && g_pickLocationMode) {
            g_pickLocationMode = false;
            UiPanel_SetLocationHighlight(false);
            return 0;
        }
        // Space: clear Follow Token selection (Game View follow checkbox)
        if (wParam == VK_SPACE) {
            g_followTokenIndex = -1;
            TokenList_SetFollowIndex(-1);
            // reset smoothing state
            g_followCursorValid = false; g_followVelX = g_followVelY = 0.0f; g_lastFollowClientValid = false;
            return 0;
        }
        // ESC to cancel wall drawing
        if (wParam == VK_ESCAPE && g_isDrawingWall) {
            g_currWallPts.clear(); g_isDrawingWall = false; InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        if (wParam == VK_ESCAPE && g_isDrawingDoor) {
            g_isDrawingDoor = false; InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        // Backspace: undo last wall vertex, or cancel door start
        if (wParam == VK_BACK) {
            if (g_isDrawingWall) {
                if (!g_currWallPts.empty()) g_currWallPts.pop_back();
                if (g_currWallPts.empty()) g_isDrawingWall = false;
                InvalidateRect(hWnd, nullptr, FALSE);
            } else if (g_isDrawingDoor) {
                g_isDrawingDoor = false;
                InvalidateRect(hWnd, nullptr, FALSE);
            }
            return 0;
        }
        // Delete to delete token under cursor
        if (wParam == VK_DELETE) {
            int idx = HitTestToken(g_mousePos);
            if (idx >= 0) {
                g_tokens.erase(g_tokens.begin() + idx);
                // Maintain follow index
                if (g_followTokenIndex == idx) g_followTokenIndex = -1;
                else if (g_followTokenIndex > idx) g_followTokenIndex -= 1;
                InvalidateRect(hWnd, nullptr, FALSE);
            }
            return 0; }
        return 0;
    case WM_CHAR:
        // Do not toggle UI on '\t' here to avoid duplicate toggle after WM_KEYDOWN
        if (wParam == '\t') return 0;
        break;
    case WM_MOUSEWHEEL: {
        int z = GET_WHEEL_DELTA_WPARAM(wParam);
        if (z != 0) {
            float steps = (float)z / (float)WHEEL_DELTA; // notches, can be +/−
            float oldScale = g_bgScale;
            float factor = powf(1.1f, steps); // 10% per notch
            float newScale = ClampF(oldScale * factor, 0.1f, 3.0f);
            if (newScale != oldScale) {
                POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
                ScreenToClient(hWnd, &pt);
                {
                    float u = ((float)pt.x - (float)g_bgOffsetX) / oldScale;
                    float v = ((float)pt.y - (float)g_bgOffsetY) / oldScale;
                    int newOffX = (int)std::lround((float)pt.x - u * newScale);
                    int newOffY = (int)std::lround((float)pt.y - v * newScale);
                    g_bgScale = newScale;
                    g_bgOffsetX = newOffX;
                    g_bgOffsetY = newOffY;
                }
                UiPanel_SetBgScalePercent(ClampI((int)std::lround(g_bgScale * 100.0f), 10, 300));
                InvalidateRect(hWnd, nullptr, FALSE);
            }
        }
        return 0;
        break; }
    case WM_SETCURSOR:
        if ((HWND)wParam == hWnd) {
            if (LOWORD(lParam) == HTCLIENT) {
                if (g_isPanning) { SetCursor(LoadCursor(nullptr, IDC_SIZEALL)); return TRUE; }
                if (g_wallMode || g_doorMode || g_pickLocationMode) { SetCursor(LoadCursor(nullptr, IDC_CROSS)); return TRUE; }
            }
        }
        break;
    case WM_TIMER:
        if (wParam == TIMER_ID_STARTUP) {
            KillTimer(hWnd, TIMER_ID_STARTUP);
            static bool onceDiag = false; if (!onceDiag) { onceDiag = true; MessageBoxW(hWnd, L"Startup timer fired. Opening Controls panel...", L"TokenBoard", MB_OK | MB_ICONINFORMATION); }
            UiPanel_Toggle((HINSTANCE)GetWindowLongPtr(hWnd, GWLP_HINSTANCE), hWnd);
            return 0;
        }
        if (wParam == TIMER_ID_UPDATE) {
            if (g_isLoadingScene) return 0; // skip updates while loading
            DWORD now = GetTickCount();
            if (g_lastUpdateTick == 0) { g_lastUpdateTick = now; return 0; }
            float dt = (float)(now - g_lastUpdateTick) / 1000.0f;
            g_lastUpdateTick = now;

            bool shf  = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            bool left = ((GetKeyState('A') & 0x8000) != 0);
            bool right= ((GetKeyState('D') & 0x8000) != 0);
            bool up   = ((GetKeyState('W') & 0x8000) != 0);
            bool down = ((GetKeyState('S') & 0x8000) != 0);

            int ix = 0, iy = 0;
            if (left)  ix += 1;  // match discrete mapping: A => X++
            if (right) ix -= 1;  // D => X--
            if (up)    iy += 1;  // W => Y++
            if (down)  iy -= 1;  // S => Y--

            const float accel     = shf ? 4200.0f : 2200.0f; // px/s^2
            const float maxSpeed  = shf ? 1600.0f : 800.0f;  // px/s
            const float friction  = 3000.0f;                 // px/s^2

            // X axis
            if (ix != 0) {
                g_camVelX += (float)ix * accel * dt;
                if (g_camVelX >  maxSpeed) g_camVelX =  maxSpeed;
                if (g_camVelX < -maxSpeed) g_camVelX = -maxSpeed;
            } else {
                float sgn = (g_camVelX >= 0.0f) ? 1.0f : -1.0f;
                float v   = (float)std::fabs(g_camVelX);
                float dec = friction * dt;
                v = std::max(0.0f, v - dec);
                g_camVelX = v * sgn;
            }

            // Y axis
            if (iy != 0) {
                g_camVelY += (float)iy * accel * dt;
                if (g_camVelY >  maxSpeed) g_camVelY =  maxSpeed;
                if (g_camVelY < -maxSpeed) g_camVelY = -maxSpeed;
            } else {
                float sgn = (g_camVelY >= 0.0f) ? 1.0f : -1.0f;
                float v   = (float)std::fabs(g_camVelY);
                float dec = friction * dt;
                v = std::max(0.0f, v - dec);
                g_camVelY = v * sgn;
            }

            // Integrate to integer offsets with sub-pixel accumulation
            g_camAccumX += (double)g_camVelX * (double)dt;
            g_camAccumY += (double)g_camVelY * (double)dt;
            int moveX = (int)std::lround(g_camAccumX);
            int moveY = (int)std::lround(g_camAccumY);
            if (moveX != 0 || moveY != 0) {
                g_bgOffsetX += moveX;
                g_bgOffsetY += moveY;
                g_camAccumX -= (double)moveX;
                g_camAccumY -= (double)moveY;
                InvalidateRect(hWnd, nullptr, FALSE);
            }

            // Gentle, smoothed mouse attraction toward selected token in Game View when idle
            if (UiPanel_IsGameView() && g_followTokenIndex >= 0 && g_followTokenIndex < (int)g_tokens.size()) {
                // Do not interfere during user interactions
                if (g_dragIndex < 0 && !g_isPanning && !g_isDrawingWall && !g_isDrawingDoor) {
                    DWORD now2 = GetTickCount();
                    if (now2 - g_lastUserMouseTick > 300 && GetForegroundWindow() == hWnd) {
                        const Token& tk = g_tokens[g_followTokenIndex];
                        if (tk.visible) {
                            // Target in screen coords
                            int cx = to_screen_x((int)tk.pos.x);
                            int cy = to_screen_y((int)tk.pos.y);
                            POINT tgtClient{ cx, cy };
                            POINT tgtScreen = tgtClient; ClientToScreen(hWnd, &tgtScreen);

                            if (!g_followCursorValid) {
                                POINT cur{}; GetCursorPos(&cur);
                                g_followCursorX = (double)cur.x; g_followCursorY = (double)cur.y;
                                g_followVelX = g_followVelY = 0.0f;
                                g_followCursorValid = true;
                            }

                            // Critically-damped spring toward target
                            float ex = (float)((double)tgtScreen.x - g_followCursorX);
                            float ey = (float)((double)tgtScreen.y - g_followCursorY);
                            const float kAttract = 10.0f; // spring stiffness
                            const float kDamp    = 14.0f; // damping
                            float ax = kAttract * ex - kDamp * g_followVelX;
                            float ay = kAttract * ey - kDamp * g_followVelY;
                            g_followVelX += ax * dt;
                            g_followVelY += ay * dt;
                            g_followCursorX += (double)g_followVelX * dt;
                            g_followCursorY += (double)g_followVelY * dt;

                            // Snap when close and slow
                            float dist2 = ex*ex + ey*ey;
                            float spd2  = g_followVelX*g_followVelX + g_followVelY*g_followVelY;
                            if (dist2 < 4.0f && spd2 < 4.0f) {
                                g_followCursorX = (double)tgtScreen.x;
                                g_followCursorY = (double)tgtScreen.y;
                                g_followVelX = g_followVelY = 0.0f;
                            }

                            int nx = (int)std::lround(g_followCursorX);
                            int ny = (int)std::lround(g_followCursorY);
                            SetCursorPos(nx, ny);

                            // Record last commanded client pos to filter synthetic WM_MOUSEMOVE
                            POINT sp{ nx, ny }; POINT cp = sp; ScreenToClient(hWnd, &cp);
                            g_lastFollowClientPos = cp; g_lastFollowClientValid = true;
                        }
                    }
                }
            }

            return 0;
        }
        break;
    case WM_DESTROY:
        KillTimer(hWnd, TIMER_ID_UPDATE);
        KillTimer(hWnd, TIMER_ID_STARTUP);
        UiPanel_Destroy();
        TokenList_Destroy();
        LocationList_Destroy();
        if (g_font) { DeleteObject(g_font); g_font = nullptr; }
        if (g_bgImage) { delete g_bgImage; g_bgImage = nullptr; }
        for (auto& t : g_tokens) { if (t.img) { delete t.img; t.img = nullptr; } }
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmd) {
    const wchar_t* kCls = L"TokenBoardWnd";

    WNDCLASSW wc{}; wc.style = CS_DBLCLKS; wc.lpfnWndProc = WndProc; wc.hInstance = hInst; wc.lpszClassName = kCls;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
    RegisterClassW(&wc);

    // Initialize GDI+
    GdiplusStartupInput gdiplusStartupInput;
    if (!g_gdiplusToken) GdiplusStartup(&g_gdiplusToken, &gdiplusStartupInput, nullptr);

    DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc{0,0,1200,800}; AdjustWindowRect(&rc, style, FALSE);
    HWND hWnd = CreateWindowExW(0, kCls, L"TableTop Token Board (C++ Win32)", style,
        CW_USEDEFAULT, CW_USEDEFAULT, rc.right-rc.left, rc.bottom-rc.top,
        nullptr, nullptr, hInst, nullptr);

    ShowWindow(hWnd, nCmd);

    MSG msg; while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }

    if (g_gdiplusToken) { GdiplusShutdown(g_gdiplusToken); g_gdiplusToken = 0; }
    return (int)msg.wParam;
}
