#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "location_list.h"
#include <windowsx.h>
#include <string>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>

using namespace Gdiplus;

// Internal state
static HWND      g_llWnd   = nullptr;
static HFONT     g_llFont  = nullptr;
static HINSTANCE g_hInst   = nullptr;
static HWND      g_ownerWnd = nullptr;
static const std::vector<Location>* g_locations = nullptr; // read-only binding

static int  g_scroll = 0;
static int  g_hoverIndex = -1; // optional hover from main
static int  g_mouseWX = 0, g_mouseWY = 0; // world
static int  g_mouseSX = 0, g_mouseSY = 0; // screen

// Layout
static const int LL_ROW_H = 40;
static const int LL_NAME_W = 300;
static const int LL_STATUS_H = 22;

static inline RECT MakeRectI(int x, int y, int w, int h) { RECT r{ x, y, x + w, y + h }; return r; }
static inline bool RectContains(const RECT& r, POINT p) { return (p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom); }
static inline int ClampI(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }

static void DrawPanel(HWND hWnd, HDC hdc) {
    RECT rc; GetClientRect(hWnd, &rc);
    HBRUSH bg = CreateSolidBrush(RGB(25,28,35)); FillRect(hdc, &rc, bg); DeleteObject(bg);
    SetBkMode(hdc, TRANSPARENT);
    if (g_llFont) SelectObject(hdc, g_llFont);

    // Title bar
    RECT titleR{ rc.left, rc.top, rc.right, rc.top + 26 };
    HBRUSH tbg = CreateSolidBrush(RGB(35,39,48)); FillRect(hdc, &titleR, tbg); DeleteObject(tbg);
    const wchar_t* title = L"Locations";
    SetTextColor(hdc, RGB(220,220,220));
    RECT titleText{ titleR.left + 10, titleR.top, titleR.right - 10, titleR.bottom };
    DrawTextW(hdc, title, (int)wcslen(title), &titleText, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (!g_locations) return;

    // List area
    int innerTop = titleR.bottom + 4;
    int innerBottom = rc.bottom - 8 - LL_STATUS_H;
    int y = innerTop - g_scroll;

    for (int i = 0; i < (int)g_locations->size(); ++i) {
        RECT row = MakeRectI(rc.left + 8, y, (rc.right - rc.left) - 16, LL_ROW_H - 4);
        if (row.bottom >= innerTop && row.top <= innerBottom) {
            // Row BG
            COLORREF base = RGB(42,45,54);
            if (g_hoverIndex == i) base = RGB(62,66,88);
            HBRUSH rbg = CreateSolidBrush(base); FillRect(hdc, &row, rbg); DeleteObject(rbg);

            // Checkbox (visibility)
            const int CB_SIZE = 16;
            int cbX = row.left + 8;
            int cbY = row.top + ((LL_ROW_H - 4) - CB_SIZE) / 2;
            RECT cbR = MakeRectI(cbX, cbY, CB_SIZE, CB_SIZE);
            HBRUSH cbBg = CreateSolidBrush(RGB(55,58,70)); FillRect(hdc, &cbR, cbBg); DeleteObject(cbBg);
            FrameRect(hdc, &cbR, (HBRUSH)GetStockObject(BLACK_BRUSH));
            const Location& loc = (*g_locations)[i];
            if (loc.visible) {
                RECT inner = MakeRectI(cbR.left + 3, cbR.top + 3, CB_SIZE - 6, CB_SIZE - 6);
                HBRUSH onB = CreateSolidBrush(RGB(120, 200, 120)); FillRect(hdc, &inner, onB); DeleteObject(onB);
            }

            // Name + coords
            RECT nameR = MakeRectI(row.left + 6 + CB_SIZE + 8, row.top + 6, LL_NAME_W, LL_ROW_H - 12);
            HBRUSH nbg = CreateSolidBrush(RGB(60,60,70)); FillRect(hdc, &nameR, nbg); DeleteObject(nbg);

            int nh = nameR.bottom - nameR.top;
            int midY = nameR.top + nh / 2;
            RECT nameTxt{ nameR.left + 6, nameR.top + 1, nameR.right - 6, midY };
            RECT coordTxt{ nameR.left + 6, midY, nameR.right - 6, nameR.bottom - 1 };

            SetTextColor(hdc, RGB(235,235,235));
            DrawTextW(hdc, loc.name.c_str(), (int)loc.name.size(), &nameTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            int px = (int)std::lround(loc.pos.x);
            int py = (int)std::lround(loc.pos.y);
            wchar_t coordBuf[128];
            if (!loc.mapPath.empty()) {
                _snwprintf_s(coordBuf, _TRUNCATE, L"(%d, %d)  |  %s", px, py, loc.mapPath.c_str());
            } else {
                _snwprintf_s(coordBuf, _TRUNCATE, L"(%d, %d)", px, py);
            }
            SetTextColor(hdc, RGB(185,185,195));
            DrawTextW(hdc, coordBuf, (int)wcslen(coordBuf), &coordTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        y += LL_ROW_H;
    }

    // Status bar: mouse coordinates
    RECT statusR{ rc.left + 8, rc.bottom - LL_STATUS_H - 4, rc.right - 8, rc.bottom - 8 };
    HBRUSH sbg = CreateSolidBrush(RGB(38,41,50)); FillRect(hdc, &statusR, sbg); DeleteObject(sbg);
    wchar_t statusBuf[128];
    _snwprintf_s(statusBuf, _TRUNCATE, L"Mouse: world (%d, %d)  screen (%d, %d)", g_mouseWX, g_mouseWY, g_mouseSX, g_mouseSY);
    SetTextColor(hdc, RGB(210,210,220));
    DrawTextW(hdc, statusBuf, (int)wcslen(statusBuf), &statusR, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static LRESULT CALLBACK LLProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hWnd, &ps);
        DrawPanel(hWnd, hdc);
        EndPaint(hWnd, &ps);
        return 0; }
    case WM_SIZE:
        InvalidateRect(hWnd, nullptr, TRUE); return 0;
    case WM_LBUTTONDOWN: {
        SetFocus(hWnd);
        if (!g_locations || g_locations->empty()) return 0;
        POINT p{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        RECT rc; GetClientRect(hWnd, &rc);
        int innerTop = rc.top + 26 + 4; // title + gap
        int innerBottom = rc.bottom - 8 - LL_STATUS_H;
        if (p.y < innerTop || p.y > innerBottom) return 0;
        int relY = p.y - innerTop + g_scroll;
        int idx = relY / LL_ROW_H;
        if (idx >= 0 && idx < (int)g_locations->size()) {
            // Determine row rects to see if the checkbox was clicked
            int rowY = innerTop - g_scroll + idx * LL_ROW_H;
            RECT row = MakeRectI(rc.left + 8, rowY, (rc.right - rc.left) - 16, LL_ROW_H - 4);
            const int CB_SIZE = 16;
            int cbX = row.left + 8;
            int cbY = row.top + ((LL_ROW_H - 4) - CB_SIZE) / 2;
            RECT cbR = MakeRectI(cbX, cbY, CB_SIZE, CB_SIZE);
            if (RectContains(cbR, p)) {
                // Toggle visibility only
                if (g_ownerWnd && IsWindow(g_ownerWnd)) {
                    PostMessageW(g_ownerWnd, WM_APP + 17, (WPARAM)idx, 0);
                }
                return 0;
            }
            // Otherwise: request main window to load the scene for this location (if any)
            if (g_ownerWnd && IsWindow(g_ownerWnd)) {
                PostMessageW(g_ownerWnd, WM_APP + 16, (WPARAM)idx, 0);
            }
        }
        return 0; }
    case WM_MOUSEWHEEL: {
        int z = GET_WHEEL_DELTA_WPARAM(wParam);
        int deltaRows = (z / WHEEL_DELTA);
        int delta = -deltaRows * 40; // pixels per notch
        RECT rc; GetClientRect(hWnd, &rc);
        int contentH = (int)(g_locations ? g_locations->size() : 0) * LL_ROW_H;
        int viewH = (rc.bottom - rc.top) - 30 - 8 - LL_STATUS_H;
        g_scroll = ClampI(g_scroll + delta, 0, std::max(0, contentH - viewH));
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0; }
    case WM_CLOSE:
        ShowWindow(hWnd, SW_HIDE); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void EnsureClass() {
    static ATOM s_atom = 0; if (s_atom) return;
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = LLProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = L"LocationListPanelWnd";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    s_atom = RegisterClassExW(&wc);
}

void LocationList_Init(HINSTANCE hInst, HWND owner) {
    g_hInst = hInst; g_ownerWnd = owner; EnsureClass();
    if (!g_llWnd) {
        RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        int w = 520, h = 420;
        int x = work.left + 120, y = work.top + 120;
        if (owner && IsWindow(owner)) {
            RECT o{}; GetWindowRect(owner, &o);
            x = o.right + 12; y = o.top + 80; // place near the right of main window
            if (x + w > work.right) x = std::max(work.left, work.right - w);
            if (y + h > work.bottom) y = std::max(work.top, work.bottom - h);
        }
        DWORD ex = WS_EX_TOPMOST;
        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_MINIMIZEBOX | WS_SYSMENU;
        g_llWnd = CreateWindowExW(ex, L"LocationListPanelWnd", L"Locations", style,
            x, y, w, h, nullptr, nullptr, g_hInst, nullptr);
    }
}

void LocationList_Destroy() {
    if (g_llWnd && IsWindow(g_llWnd)) { DestroyWindow(g_llWnd); }
    g_llWnd = nullptr; g_locations = nullptr; g_ownerWnd = nullptr;
}

void LocationList_BindLocations(const std::vector<Location>* locations) {
    g_locations = locations; LocationList_Invalidate();
}

void LocationList_SetFont(HFONT font) {
    g_llFont = font; LocationList_Invalidate();
}

void LocationList_Show(bool show) {
    if (!g_llWnd) return; ShowWindow(g_llWnd, show ? SW_SHOW : SW_HIDE); if (show) UpdateWindow(g_llWnd);
}

bool LocationList_IsVisible() {
    return g_llWnd && IsWindow(g_llWnd) && IsWindowVisible(g_llWnd);
}

void LocationList_Invalidate() {
    if (g_llWnd && IsWindow(g_llWnd)) InvalidateRect(g_llWnd, nullptr, TRUE);
}

void LocationList_SetMouseCoords(int worldX, int worldY, int screenX, int screenY) {
    g_mouseWX = worldX; g_mouseWY = worldY; g_mouseSX = screenX; g_mouseSY = screenY;
    if (g_llWnd && IsWindow(g_llWnd)) InvalidateRect(g_llWnd, nullptr, FALSE);
}

void LocationList_SetHoveredIndex(int index) {
    if (index != g_hoverIndex) {
        g_hoverIndex = index;
        if (g_llWnd && IsWindow(g_llWnd)) InvalidateRect(g_llWnd, nullptr, FALSE);
    }
}
