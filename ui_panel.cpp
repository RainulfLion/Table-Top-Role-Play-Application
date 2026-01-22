#include "ui_panel.h"
#include <string>
#include <vector>
#include <windowsx.h>
#include <algorithm>

static HWND g_uiWnd = nullptr;
static HFONT g_font = nullptr;
static const wchar_t* kUiClass = L"TokenBoardUIWnd";
static DWORD g_uiShownAt = 0; // tick when panel was last shown
static HWND g_ownerWnd = nullptr; // main window to notify

enum BtnId { BTN_NONE=0, BTN_PLACE_PLAYER=1001, BTN_PLACE_ENEMY=1002, BTN_DELETE_OBJECTS=1003, BTN_ADD_WALLS=1004, BTN_TOKEN_VIEW=1005, BTN_ADD_DOORS=1006, BTN_TOGGLE_GRID=1007, BTN_TOGGLE_SNAP=1008, BTN_PICK_LOCATION=1009, BTN_LOCATIONS_VIEW=1010, BTN_FULLSCREEN=1011 };
struct Btn { RECT rc; std::wstring label; int style; int id; /*0=normal,1=primary,2=accent,3=disabled*/ };

static std::vector<Btn> g_btns;
static bool g_deleteModeUi = false; // local visual state for delete mode toggle
static bool g_wallModeUi = false;   // local visual state for add walls toggle
static bool g_tokenViewUi = false;  // local visual state for token list visibility
static bool g_doorModeUi = false;   // local visual state for add doors toggle
static bool g_gridVisibleUi = true; // local visual state for grid visibility
static bool g_snapUi = true;        // local visual state for snap-to-grid
static bool g_centerPickUi = false; // local visual state for pick-location mode
static bool g_locationsViewUi = false; // local visual state for Locations list visibility
static bool g_fullscreenUi = false;    // local visual state for fullscreen toggle

static RECT g_bgSliderRc{0,0,0,0};
static bool g_bgSliderDragging = false;
static int g_bgScaleUiPercent = 100; // 10..300
static RECT g_bgAlphaSliderRc{0,0,0,0};
static bool g_bgAlphaSliderDragging = false;
static int g_bgAlphaUiPercent = 100; // 0..100

// Top tabs
enum class Tab { GameView=0, GMView=1, Tokens=2 };
static Tab g_activeTab = Tab::GMView;
static RECT g_tabRects[3]{};

static void DrawTabs(HDC hdc, const RECT& rcClient) {
    int x = 16;
    int y = 12;
    int wTotal = (rcClient.right - rcClient.left) - 32;
    int gap = 8;
    int tabW = (wTotal - gap*2) / 3;
    int tabH = 36;

    const wchar_t* labels[3] = { L"Game View", L"GM View", L"Token Editor" };
    for (int i=0;i<3;++i) {
        RECT r{ x + i*(tabW+gap), y, x + i*(tabW+gap) + tabW, y + tabH };
        g_tabRects[i] = r;
        bool active = ((int)g_activeTab == i);
        COLORREF fill = active ? RGB(80,120,200) : RGB(55,65,85);
        HBRUSH br = CreateSolidBrush(fill);
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(180,200,240));
        HGDIOBJ oldB = SelectObject(hdc, br);
        HGDIOBJ oldP = SelectObject(hdc, pen);
        Rectangle(hdc, r.left, r.top, r.right, r.bottom);
        SelectObject(hdc, oldP); DeleteObject(pen);
        SelectObject(hdc, oldB); DeleteObject(br);

        RECT tr = r; tr.left += 10; tr.top += 8;
        SetTextColor(hdc, RGB(240,240,240));
        DrawTextW(hdc, labels[i], (int)wcslen(labels[i]), &tr, DT_LEFT|DT_TOP|DT_SINGLELINE|DT_NOPREFIX);
    }
}

static void LayoutButtons(HWND hWnd) {
    g_btns.clear();
    RECT rc{}; GetClientRect(hWnd, &rc);
    int x = 16;
    // Place action buttons below the top tabs
    int y = 12 + 36 + 16; // tabs top + height + margin
    int w = (rc.right - rc.left) - 32;
    int h = 34;

    int curY = y;

    // Background controls appear only in GM View
    if (g_activeTab == Tab::GMView) {
        RECT rBg{ x, curY, x + w, curY + h };
        g_btns.push_back({ rBg, L"Load Background Image", 0, 1100 });
        curY += h + 8;

        // Background scale slider (GM View only) — push down so label has room above
        int slidY = rBg.bottom + 36;
        int slidH = 24;
        g_bgSliderRc = { x, slidY, x + w, slidY + slidH };
        // Background alpha slider just below scale
        int slidY2 = g_bgSliderRc.bottom + 36; // extra space so label fits between sliders
        g_bgAlphaSliderRc = { x, slidY2, x + w, slidY2 + slidH };
        curY = g_bgAlphaSliderRc.bottom + 20; // keep some room before next controls
    } else {
        g_bgSliderRc = RECT{0,0,0,0};
        g_bgAlphaSliderRc = RECT{0,0,0,0};
    }

    // Game View: provide buttons to open Token List (read-only), Locations list, and Fullscreen toggle
    if (g_activeTab == Tab::GameView) {
        RECT rTok{ x, curY, x + w, curY + h }; curY += h + 8;
        const wchar_t* tokLabel = g_tokenViewUi ? L"Hide Token List" : L"Show Token List";
        g_btns.push_back({ rTok, std::wstring(tokLabel), 0, BTN_TOKEN_VIEW });
        RECT rLocs{ x, curY, x + w, curY + h }; curY += h + 8;
        const wchar_t* locsLabel = g_locationsViewUi ? L"Hide Locations" : L"Show Locations";
        g_btns.push_back({ rLocs, std::wstring(locsLabel), 0, BTN_LOCATIONS_VIEW });
        RECT rFs{ x, curY, x + w, curY + h }; curY += h + 8;
        const wchar_t* fsLabel = g_fullscreenUi ? L"Exit Fullscreen" : L"Enter Fullscreen";
        g_btns.push_back({ rFs, std::wstring(fsLabel), 0, BTN_FULLSCREEN });
    }

    // Show core action buttons in non-Game View (GM or Token)
    if (g_activeTab != Tab::GameView) {
        // In non-Game View (GM or Token), show core action buttons
        RECT r1{ x, curY, x + w, curY + h }; curY += h + 8;
        RECT r2{ x, curY, x + w, curY + h }; curY += h + 8;
        RECT r3{ x, curY, x + w, curY + h }; curY += h + 8;
        RECT r4{ x, curY, x + w, curY + h }; curY += h + 8;
        RECT r5{ x, curY, x + w, curY + h }; curY += h + 8;
        g_btns.push_back({ r1, L"Place Player", 1, BTN_PLACE_PLAYER });
        g_btns.push_back({ r2, L"Place Enemy/NPC", 0, BTN_PLACE_ENEMY });
        g_btns.push_back({ r3, L"Delete Objects (Right-click)", 0, BTN_DELETE_OBJECTS });
        g_btns.push_back({ r4, L"Add Walls", 0, BTN_ADD_WALLS });
        g_btns.push_back({ r5, L"Add Doors", 0, BTN_ADD_DOORS });
    }

    // GM view extras: below core buttons (slider is already placed under Load button)
    if (g_activeTab == Tab::GMView) {
        // Add Location mode to center view on next click
        RECT rLoc{ x, curY, x + w, curY + h }; curY = rLoc.bottom + 8;
        g_btns.push_back({ rLoc, L"Add Location", 0, BTN_PICK_LOCATION });
        // Two-per-line rows for: [Toggle Grid | Snap To Grid] and [Save Scene | Load Scene]
        int gapX = 8;
        int halfW = (w - gapX) / 2;

        // Row: Toggle Grid | Snap To Grid
        RECT rGrid{ x, curY, x + halfW, curY + h };
        RECT rSnap{ x + halfW + gapX, curY, x + w, curY + h };
        g_btns.push_back({ rGrid, L"Toggle Grid", 0, BTN_TOGGLE_GRID });
        g_btns.push_back({ rSnap, L"Snap To Grid", 0, BTN_TOGGLE_SNAP });
        curY += h + 8;

        // Row: Save Scene | Load Scene
        RECT rSave{ x, curY, x + halfW, curY + h };
        RECT rLoadScene{ x + halfW + gapX, curY, x + w, curY + h };
        g_btns.push_back({ rSave, L"Save Scene", 0, 1101 });
        g_btns.push_back({ rLoadScene, L"Load Scene", 0, 1102 });
        curY += h + 8;
    }
    // Hide slider when in Token View
    if (g_activeTab == Tab::Tokens) {
        g_bgSliderRc = RECT{0,0,0,0};
    }
}

static void DrawButtons(HDC hdc) {
    for (const auto& b : g_btns) {
        COLORREF fill = RGB(60, 90, 160);
        if (b.id == BTN_DELETE_OBJECTS && g_deleteModeUi) fill = RGB(170, 60, 60);
        if (b.id == BTN_ADD_WALLS && g_wallModeUi) fill = RGB(170, 60, 60);
        if (b.id == BTN_ADD_DOORS && g_doorModeUi) fill = RGB(170, 60, 60);
        if (b.id == BTN_TOKEN_VIEW && g_tokenViewUi) fill = RGB(80, 160, 100);
        if (b.id == BTN_LOCATIONS_VIEW && g_locationsViewUi) fill = RGB(80, 160, 100);
        if (b.id == BTN_TOGGLE_GRID && g_gridVisibleUi) fill = RGB(80, 160, 100);
        if (b.id == BTN_TOGGLE_SNAP && g_snapUi) fill = RGB(80, 160, 100);
        if (b.id == BTN_PICK_LOCATION && g_centerPickUi) fill = RGB(80, 160, 100);
        if (b.id == BTN_FULLSCREEN && g_fullscreenUi) fill = RGB(80, 160, 100);
        HBRUSH br = CreateSolidBrush(fill);
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(180, 200, 240));
        HGDIOBJ oldBr = SelectObject(hdc, br);
        HGDIOBJ oldPen = SelectObject(hdc, pen);
        Rectangle(hdc, b.rc.left, b.rc.top, b.rc.right, b.rc.bottom);
        SelectObject(hdc, oldPen); DeleteObject(pen);
        SelectObject(hdc, oldBr); DeleteObject(br);

        RECT tr = b.rc; tr.left += 10; tr.top += 8;
        SetTextColor(hdc, RGB(240,240,240));
        DrawTextW(hdc, b.label.c_str(), (int)b.label.size(), &tr, DT_LEFT|DT_TOP|DT_SINGLELINE|DT_NOPREFIX);
    }

    // GM slider drawing
    if (g_activeTab == Tab::GMView && (g_bgSliderRc.right > g_bgSliderRc.left)) {
        // label (fit to current font height to avoid clipping)
        TEXTMETRIC tm{}; GetTextMetrics(hdc, &tm);
        int labelMargin = 8;
        int labelH = max(22, (int)(tm.tmAscent + tm.tmDescent + 6));
        RECT lr = g_bgSliderRc; lr.bottom = lr.top - labelMargin; lr.top = lr.bottom - labelH;
        SetTextColor(hdc, RGB(220,220,220));
        std::wstring lbl = L"Background Scale: " + std::to_wstring(g_bgScaleUiPercent) + L"%";
        DrawTextW(hdc, lbl.c_str(), (int)lbl.size(), &lr, DT_LEFT|DT_TOP|DT_SINGLELINE|DT_NOPREFIX);

        // track
        RECT tr = g_bgSliderRc;
        tr.top += (tr.bottom - tr.top)/2 - 2; tr.bottom = tr.top + 4;
        HBRUSH tbr = CreateSolidBrush(RGB(90, 90, 110));
        FillRect(hdc, &tr, tbr); DeleteObject(tbr);

        // thumb position
        int margin = 10;
        int usable = max(1, (g_bgSliderRc.right - g_bgSliderRc.left) - margin*2);
        int pos = margin + (g_bgScaleUiPercent - 10) * usable / (300 - 10);
        int cx = g_bgSliderRc.left + pos;
        RECT thumb{ cx - 6, g_bgSliderRc.top, cx + 6, g_bgSliderRc.bottom };
        HBRUSH th = CreateSolidBrush(RGB(200, 200, 240));
        FillRect(hdc, &thumb, th); DeleteObject(th);
        FrameRect(hdc, &thumb, (HBRUSH)GetStockObject(GRAY_BRUSH));
    }

    // GM alpha slider drawing
    if (g_activeTab == Tab::GMView && (g_bgAlphaSliderRc.right > g_bgAlphaSliderRc.left)) {
        // label (fit to current font height to avoid clipping)
        TEXTMETRIC tm2{}; GetTextMetrics(hdc, &tm2);
        int labelMargin2 = 8;
        int labelH2 = max(22, (int)(tm2.tmAscent + tm2.tmDescent + 6));
        RECT lr2 = g_bgAlphaSliderRc; lr2.bottom = lr2.top - labelMargin2; lr2.top = lr2.bottom - labelH2;
        SetTextColor(hdc, RGB(220,220,220));
        std::wstring lbl2 = L"FOV Shading: " + std::to_wstring(g_bgAlphaUiPercent) + L"%";
        DrawTextW(hdc, lbl2.c_str(), (int)lbl2.size(), &lr2, DT_LEFT|DT_TOP|DT_SINGLELINE|DT_NOPREFIX);

        // track
        RECT tr2 = g_bgAlphaSliderRc;
        tr2.top += (tr2.bottom - tr2.top)/2 - 2; tr2.bottom = tr2.top + 4;
        HBRUSH tbr2 = CreateSolidBrush(RGB(90, 90, 110));
        FillRect(hdc, &tr2, tbr2); DeleteObject(tbr2);

        // thumb position (0..100)
        int margin2 = 10;
        int usable2 = max(1, (g_bgAlphaSliderRc.right - g_bgAlphaSliderRc.left) - margin2*2);
        int pos2 = margin2 + (g_bgAlphaUiPercent) * usable2 / 100;
        int cx2 = g_bgAlphaSliderRc.left + pos2;
        RECT thumb2{ cx2 - 6, g_bgAlphaSliderRc.top, cx2 + 6, g_bgAlphaSliderRc.bottom };
        HBRUSH th2 = CreateSolidBrush(RGB(200, 200, 240));
        FillRect(hdc, &thumb2, th2); DeleteObject(th2);
        FrameRect(hdc, &thumb2, (HBRUSH)GetStockObject(GRAY_BRUSH));
    }
}

static void PaintUI(HWND hWnd) {
    PAINTSTRUCT ps; HDC hdc = BeginPaint(hWnd, &ps);
    RECT rc; GetClientRect(hWnd, &rc);
    HBRUSH bg = CreateSolidBrush(RGB(20,20,24)); FillRect(hdc, &rc, bg); DeleteObject(bg);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(230,230,230));
    HFONT oldF = nullptr; if (g_font) oldF = (HFONT)SelectObject(hdc, g_font);

    // Draw top tabs
    DrawTabs(hdc, rc);

    // Layout and draw action buttons beneath tabs
    LayoutButtons(hWnd);
    DrawButtons(hdc);

    // Help text at bottom
    SetTextColor(hdc, RGB(200,200,200));
    std::wstring lines =
        L"\u2022 Left Click + Drag: move token\n"
        L"\u2022 Right Click (Delete mode): delete token\n"
        L"\u2022 +/-: grid size | Snap: GM View button\n"
        L"\u2022 F: toggle Field Of View overlay\n"
        L"\u2022 Tab: toggle this window\n";
    int helpH = 100;
    RECT lr{16, rc.bottom - helpH - 12, rc.right - 16, rc.bottom - 12};
    DrawTextW(hdc, lines.c_str(), (int)lines.size(), &lr, DT_LEFT|DT_TOP);

    if (oldF) SelectObject(hdc, oldF);
    EndPaint(hWnd, &ps);
}

static LRESULT CALLBACK UIProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_PAINT: PaintUI(hWnd); return 0;
    case WM_KEYUP:
        // Hide on Tab release, with a short debounce to avoid re-hiding immediately after being shown
        if (wParam == VK_TAB) {
            DWORD now = GetTickCount();
            if (now - g_uiShownAt >= 150) {
                ShowWindow(hWnd, SW_HIDE);
            }
            return 0;
        }
        break;
    case WM_CLOSE: ShowWindow(hWnd, SW_HIDE); return 0; // hide instead of destroy
    case WM_SIZE: InvalidateRect(hWnd, nullptr, TRUE); return 0;
    case WM_LBUTTONDOWN: {
        POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        // Tabs first
        for (int i=0;i<3;++i) {
            if (PtInRect(&g_tabRects[i], pt)) {
                g_activeTab = (Tab)i;
                if (g_ownerWnd && IsWindow(g_ownerWnd)) {
                    if (g_activeTab == Tab::GameView) {
                        // In Game View, hide by default; user can open via button
                        g_tokenViewUi = false;
                        PostMessageW(g_ownerWnd, WM_APP + 8, 0, 0);
                    } else if (g_activeTab == Tab::Tokens) {
                        // Show editable Token Editor on Tokens tab
                        g_tokenViewUi = true;
                        PostMessageW(g_ownerWnd, WM_APP + 8, 1, 0);
                    } else {
                        // GM View: hide token panel by default
                        g_tokenViewUi = false;
                        PostMessageW(g_ownerWnd, WM_APP + 8, 0, 0);
                    }
                }
                InvalidateRect(hWnd, nullptr, TRUE);
                return 0;
            }
        }
        // GM slider interaction
        if (g_activeTab == Tab::GMView && PtInRect(&g_bgSliderRc, pt)) {
            g_bgSliderDragging = true;
            int margin = 10;
            int usable = max(1, (g_bgSliderRc.right - g_bgSliderRc.left) - margin*2);
            int x = std::clamp(pt.x, g_bgSliderRc.left + margin, g_bgSliderRc.right - margin);
            int pct = 10 + (x - (g_bgSliderRc.left + margin)) * (300 - 10) / usable;
            g_bgScaleUiPercent = std::clamp(pct, 10, 300);
            if (g_ownerWnd) PostMessageW(g_ownerWnd, WM_APP + 6, (WPARAM)g_bgScaleUiPercent, 0);
            InvalidateRect(hWnd, nullptr, TRUE);
            return 0;
        }
        // GM alpha slider interaction
        if (g_activeTab == Tab::GMView && PtInRect(&g_bgAlphaSliderRc, pt)) {
            g_bgAlphaSliderDragging = true;
            int margin = 10;
            int usable = max(1, (g_bgAlphaSliderRc.right - g_bgAlphaSliderRc.left) - margin*2);
            int x = std::clamp(pt.x, g_bgAlphaSliderRc.left + margin, g_bgAlphaSliderRc.right - margin);
            int pct = (x - (g_bgAlphaSliderRc.left + margin)) * 100 / usable;
            g_bgAlphaUiPercent = std::clamp(pct, 0, 100);
            if (g_ownerWnd) PostMessageW(g_ownerWnd, WM_APP + 20, (WPARAM)g_bgAlphaUiPercent, 0);
            InvalidateRect(hWnd, nullptr, TRUE);
            return 0;
        }
        // Buttons: send to main window if wired
        for (const auto& b : g_btns) {
            if (PtInRect(&b.rc, pt)) {
                if (g_ownerWnd && IsWindow(g_ownerWnd)) {
                    if (b.id == BTN_PLACE_PLAYER) {
                        PostMessageW(g_ownerWnd, WM_APP + 1, 0, 0); // add player token
                    } else if (b.id == BTN_PLACE_ENEMY) {
                        PostMessageW(g_ownerWnd, WM_APP + 2, 0, 0); // add enemy token
                    } else if (b.id == BTN_DELETE_OBJECTS) {
                        g_deleteModeUi = !g_deleteModeUi; // toggle local highlight
                        // If enabling delete mode, ensure Add Walls is deselected in UI and main
                        if (g_deleteModeUi && g_wallModeUi) {
                            g_wallModeUi = false;
                            PostMessageW(g_ownerWnd, WM_APP + 4, 0, 0); // toggle wall mode off in main
                        }
                        // Also ensure Add Doors is deselected
                        if (g_deleteModeUi && g_doorModeUi) {
                            g_doorModeUi = false;
                            // Main will turn off door mode when enabling delete via WM_APP+3 below
                        }
                        PostMessageW(g_ownerWnd, WM_APP + 3, g_deleteModeUi ? 1 : 0, 0); // toggle delete mode in main
                        InvalidateRect(hWnd, nullptr, TRUE);
                    } else if (b.id == BTN_ADD_WALLS) {
                        g_wallModeUi = !g_wallModeUi; // toggle local highlight
                        if (g_wallModeUi && g_doorModeUi) {
                            g_doorModeUi = false; // walls on -> doors off in UI
                        }
                        PostMessageW(g_ownerWnd, WM_APP + 4, 0, 0); // toggle add walls mode in main
                        InvalidateRect(hWnd, nullptr, TRUE);
                    } else if (b.id == BTN_ADD_DOORS) {
                        g_doorModeUi = !g_doorModeUi; // toggle local highlight
                        if (g_doorModeUi) {
                            // Turning on doors: ensure walls/delete are off
                            if (g_wallModeUi) {
                                g_wallModeUi = false;
                                PostMessageW(g_ownerWnd, WM_APP + 4, 0, 0); // toggle walls off
                            }
                            if (g_deleteModeUi) {
                                g_deleteModeUi = false;
                                PostMessageW(g_ownerWnd, WM_APP + 3, 0, 0); // ensure delete off
                            }
                        }
                        PostMessageW(g_ownerWnd, WM_APP + 9, 0, 0); // toggle add doors mode in main
                        InvalidateRect(hWnd, nullptr, TRUE);
                    } else if (b.id == BTN_TOKEN_VIEW) {
                        // Toggle Token panel via main window
                        PostMessageW(g_ownerWnd, WM_APP + 7, 0, 0);
                        InvalidateRect(hWnd, nullptr, TRUE);
                    } else if (b.id == BTN_LOCATIONS_VIEW) {
                        // Toggle Locations panel via main window
                        PostMessageW(g_ownerWnd, WM_APP + 15, 0, 0);
                        InvalidateRect(hWnd, nullptr, TRUE);
                    } else if (b.id == BTN_FULLSCREEN) {
                        // Toggle fullscreen via main window
                        PostMessageW(g_ownerWnd, WM_APP + 18, 0, 0);
                        InvalidateRect(hWnd, nullptr, TRUE);
                    } else if (b.id == BTN_TOGGLE_GRID) {
                        g_gridVisibleUi = !g_gridVisibleUi;
                        PostMessageW(g_ownerWnd, WM_APP + 10, 0, 0); // toggle grid visibility in main
                        InvalidateRect(hWnd, nullptr, TRUE);
                    } else if (b.id == BTN_TOGGLE_SNAP) {
                        g_snapUi = !g_snapUi;
                        PostMessageW(g_ownerWnd, WM_APP + 13, 0, 0); // toggle snap-to-grid in main
                        InvalidateRect(hWnd, nullptr, TRUE);
                    } else if (b.id == BTN_PICK_LOCATION) {
                        g_centerPickUi = !g_centerPickUi; // toggle local highlight
                        PostMessageW(g_ownerWnd, WM_APP + 14, g_centerPickUi ? 1 : 0, 0); // toggle pick-location mode in main
                        InvalidateRect(hWnd, nullptr, TRUE);
                    } else if (b.id == 1100) { // Load Background
                        PostMessageW(g_ownerWnd, WM_APP + 5, 0, 0);
                    } else if (b.id == 1101) { // Save Scene
                        PostMessageW(g_ownerWnd, WM_APP + 11, 0, 0);
                    } else if (b.id == 1102) { // Load Scene
                        PostMessageW(g_ownerWnd, WM_APP + 12, 0, 0);
                    }
                }
                break;
            }
        }
        return 0; }
    case WM_MOUSEMOVE: {
        if (g_bgSliderDragging) {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            int margin = 10;
            int usable = max(1, (g_bgSliderRc.right - g_bgSliderRc.left) - margin*2);
            int x = std::clamp(pt.x, g_bgSliderRc.left + margin, g_bgSliderRc.right - margin);
            int pct = 10 + (x - (g_bgSliderRc.left + margin)) * (300 - 10) / usable;
            g_bgScaleUiPercent = std::clamp(pct, 10, 300);
            if (g_ownerWnd) PostMessageW(g_ownerWnd, WM_APP + 6, (WPARAM)g_bgScaleUiPercent, 0);
            InvalidateRect(hWnd, nullptr, TRUE);
            return 0;
        }
        if (g_bgAlphaSliderDragging) {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            int margin = 10;
            int usable = max(1, (g_bgAlphaSliderRc.right - g_bgAlphaSliderRc.left) - margin*2);
            int x = std::clamp(pt.x, g_bgAlphaSliderRc.left + margin, g_bgAlphaSliderRc.right - margin);
            int pct = (x - (g_bgAlphaSliderRc.left + margin)) * 100 / usable;
            g_bgAlphaUiPercent = std::clamp(pct, 0, 100);
            if (g_ownerWnd) PostMessageW(g_ownerWnd, WM_APP + 20, (WPARAM)g_bgAlphaUiPercent, 0);
            InvalidateRect(hWnd, nullptr, TRUE);
            return 0;
        }
        break; }
    case WM_LBUTTONUP:
        if (g_bgSliderDragging) { g_bgSliderDragging = false; return 0; }
        if (g_bgAlphaSliderDragging) { g_bgAlphaSliderDragging = false; return 0; }
        break;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void EnsureUIClass(HINSTANCE hInst) {
    static ATOM s_atom = 0; if (s_atom) return;
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = UIProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kUiClass;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    s_atom = RegisterClassExW(&wc);
    if (!s_atom) {
        DWORD err = GetLastError();
        wchar_t buf[256];
        wsprintfW(buf, L"RegisterClassExW failed (err=%lu)", (unsigned long)err);
        MessageBoxW(nullptr, buf, L"TokenBoard", MB_OK | MB_ICONERROR);
    }
}

void UiPanel_Toggle(HINSTANCE /*hInstParam*/, HWND owner) {
    HINSTANCE hInst = (HINSTANCE)GetModuleHandleW(NULL);
    EnsureUIClass(hInst);
    if (owner && IsWindow(owner)) g_ownerWnd = owner;
    if (!g_uiWnd || !IsWindow(g_uiWnd)) {
        // Position near owner if available, else center-ish within work area
        RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        int w = 420, h = 720;
        int x = work.left + 100, y = work.top + 100;
        if (owner && IsWindow(owner)) {
            RECT o{}; GetWindowRect(owner, &o);
            x = o.left + 40; y = o.top + 40;
        }
        // Clamp into work area
        if (x + w > work.right) x = max(work.left, work.right - w);
        if (y + h > work.bottom) y = max(work.top, work.bottom - h);

        DWORD ex = WS_EX_TOPMOST;
        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_MINIMIZEBOX | WS_SYSMENU;
        g_uiWnd = CreateWindowExW(ex, kUiClass, L"Enhanced Controls", style,
            x, y, w, h, nullptr, nullptr, hInst, nullptr);
        if (!g_uiWnd) {
            DWORD err = GetLastError();
            wchar_t buf[256];
            wsprintfW(buf, L"CreateWindowExW failed (err=%lu)", (unsigned long)err);
            MessageBoxW(owner, buf, L"TokenBoard", MB_OK | MB_ICONERROR);
            return;
        }
    }
    if (IsWindowVisible(g_uiWnd)) {
        ShowWindow(g_uiWnd, SW_HIDE);
    } else {
        ShowWindow(g_uiWnd, SW_SHOW);
        g_uiShownAt = GetTickCount();
        SetWindowPos(g_uiWnd, HWND_TOPMOST, 0,0,0,0, SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW);
        SetForegroundWindow(g_uiWnd);
        UpdateWindow(g_uiWnd);
    }
}

void UiPanel_SetFont(HFONT font) {
    g_font = font;
    if (g_uiWnd && IsWindow(g_uiWnd)) InvalidateRect(g_uiWnd, nullptr, TRUE);
}

void UiPanel_SetTokenViewHighlight(bool on) {
    g_tokenViewUi = on;
    if (g_uiWnd && IsWindow(g_uiWnd)) InvalidateRect(g_uiWnd, nullptr, TRUE);
}

void UiPanel_SetGridHighlight(bool on) {
    g_gridVisibleUi = on;
    if (g_uiWnd && IsWindow(g_uiWnd)) InvalidateRect(g_uiWnd, nullptr, TRUE);
}

void UiPanel_SetSnapHighlight(bool on) {
    g_snapUi = on;
    if (g_uiWnd && IsWindow(g_uiWnd)) InvalidateRect(g_uiWnd, nullptr, TRUE);
}

void UiPanel_SetBgScalePercent(int pct) {
    int clamped = std::clamp(pct, 10, 300);
    g_bgScaleUiPercent = clamped;
    if (g_uiWnd && IsWindow(g_uiWnd)) InvalidateRect(g_uiWnd, nullptr, TRUE);
}

void UiPanel_SetBgAlphaPercent(int pct) {
    int clamped = std::clamp(pct, 0, 100);
    g_bgAlphaUiPercent = clamped;
    if (g_uiWnd && IsWindow(g_uiWnd)) InvalidateRect(g_uiWnd, nullptr, TRUE);
}

void UiPanel_SetLocationHighlight(bool on) {
    g_centerPickUi = on;
    if (g_uiWnd && IsWindow(g_uiWnd)) InvalidateRect(g_uiWnd, nullptr, TRUE);
}

void UiPanel_SetLocationsViewHighlight(bool on) {
    g_locationsViewUi = on;
    if (g_uiWnd && IsWindow(g_uiWnd)) InvalidateRect(g_uiWnd, nullptr, TRUE);
}

void UiPanel_SetFullscreenHighlight(bool on) {
    g_fullscreenUi = on;
    if (g_uiWnd && IsWindow(g_uiWnd)) InvalidateRect(g_uiWnd, nullptr, TRUE);
}

UiPanelTab UiPanel_GetActiveTab() {
    switch (g_activeTab) {
        case Tab::GameView: return UiPanelTab::GameView;
        case Tab::GMView:   return UiPanelTab::GMView;
        case Tab::Tokens:   return UiPanelTab::Tokens;
        default:            return UiPanelTab::GMView;
    }
}

bool UiPanel_IsGameView() {
    return g_activeTab == Tab::GameView;
}

void UiPanel_Destroy() {
    if (g_uiWnd && IsWindow(g_uiWnd)) { DestroyWindow(g_uiWnd); }
    g_uiWnd = nullptr;
}
