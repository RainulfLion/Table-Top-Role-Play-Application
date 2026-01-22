#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "token_list.h"
#include "app_visibility.h"
#include <windowsx.h>
#include <string>
#include <gdiplus.h>
#include <commdlg.h>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <cwctype>

using namespace Gdiplus;

// Internal state
static HWND g_tlWnd = nullptr;
static HFONT g_tlFont = nullptr;
static HINSTANCE g_hInst = nullptr;
static HWND g_ownerWnd = nullptr;
static std::vector<Token>* g_tokens = nullptr;

static int  g_scroll = 0;
static int  g_activeNameIndex = -1;
static int  g_dragSizeIndex = -1;
static int  g_dragLOSIndex  = -1;
static bool g_readOnly = false; // true in Game View (Token List), false in editor mode (Token Editor)
// Mouse/status + hover state fed from main window
static int g_mouseWX = 0, g_mouseWY = 0; // world coords
static int g_mouseSX = 0, g_mouseSY = 0; // screen coords
static int g_hoverIndex = -1;            // token index hovered in main view
// Reorder drag state (read-only list)
static int  g_dragReorderIndex = -1;     // index of row being dragged
static int  g_dragReorderMouseY = 0;     // current mouse Y for visual feedback
// Game View: single-follow selection index (-1 = none)
static int  g_followIndex = -1;

// Layout constants (row-based)
static const int TL_ROW_H  = 44;
static const int TL_HEADER_H = 18; // header labels row height (read-only view)
static const int TL_NAME_W = 220;
static const int TL_LOC_W  = 120; // width of location/coords box in read-only list
static const int TL_SIZE_W = 160;
static const int TL_LOS_W  = 180;
static const int TL_BTN_W  = 28;
static const int TL_GAP    = 8;
static const int TL_STATUS_H = 22; // bottom status bar height

static const int   MIN_TOKEN_R = 12;
static const int   MAX_TOKEN_R = 120;
static const float MIN_LOS     = 50.0f;
static const float MAX_LOS     = 2000.0f;

static inline RECT MakeRectI(int x, int y, int w, int h) { RECT r{ x, y, x + w, y + h }; return r; }
static inline bool RectContains(const RECT& r, POINT p) { return (p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom); }
static inline int ClampI(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
static inline float ClampF(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline bool IsEnemy(const Token& t) { return t.isEnemy; }

static void DrawPanel(HWND hWnd, HDC hdc) {
    RECT rc; GetClientRect(hWnd, &rc);
    HBRUSH bg = CreateSolidBrush(RGB(25,28,35)); FillRect(hdc, &rc, bg); DeleteObject(bg);
    SetBkMode(hdc, TRANSPARENT);
    if (g_tlFont) SelectObject(hdc, g_tlFont);

    // Title bar
    RECT titleR{ rc.left, rc.top, rc.right, rc.top + 26 };
    HBRUSH tbg = CreateSolidBrush(RGB(35,39,48)); FillRect(hdc, &titleR, tbg); DeleteObject(tbg);
    const wchar_t* title = g_readOnly ? L"Token List" : L"Token Editor";
    SetTextColor(hdc, RGB(220,220,220));
    RECT titleText{ titleR.left + 10, titleR.top, titleR.right - 10, titleR.bottom };
    DrawTextW(hdc, title, (int)wcslen(title), &titleText, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (!g_tokens) return;

    // List area
    int innerTop = titleR.bottom + 4;
    int innerBottom = rc.bottom - 8 - TL_STATUS_H;

    // Header labels (read-only Token List): Find | Line of Sight | Hide
    int headerH = (g_readOnly ? TL_HEADER_H : 0);
    if (g_readOnly) {
        SetTextColor(hdc, RGB(180,185,195));
        // Emulate row layout to align headers with cells
        RECT rowProbe = MakeRectI(rc.left + 8, innerTop + 0, (rc.right - rc.left) - 16, TL_ROW_H - 4);
        RECT followR  = MakeRectI(rowProbe.left + 6, rowProbe.top + 6, TL_BTN_W, TL_BTN_W);
        // 'Find' above the follow box (give it a bit more width for readability)
        RECT findHdr  = MakeRectI(followR.left, innerTop, TL_BTN_W + 34, headerH);
        DrawTextW(hdc, L"Find", 4, &findHdr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        int nameLeft  = followR.right + TL_GAP;
        RECT locHdr   = MakeRectI(nameLeft + TL_NAME_W + TL_GAP, innerTop, TL_LOC_W, headerH); // probe only, no label
        RECT losHdr   = MakeRectI(locHdr.right + 12, innerTop, TL_LOS_W, headerH);
        DrawTextW(hdc, L"Line of Sight", 13, &losHdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        // Position near visibility checkbox on the right
        int rowRight = rowProbe.right;
        RECT hideHdr = MakeRectI(rowRight - TL_BTN_W - 6 - 48, innerTop, TL_BTN_W + 48, headerH);
        DrawTextW(hdc, L"Hide", 4, &hideHdr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }

    int y = innerTop + headerH - g_scroll;

    for (int i = 0; i < (int)g_tokens->size(); ++i) {
        RECT row = MakeRectI(rc.left + 8, y, (rc.right - rc.left) - 16, TL_ROW_H - 4);
        if (row.bottom >= innerTop && row.top <= innerBottom) {
            // Row BG
            HBRUSH rbg = CreateSolidBrush(RGB(42,45,54)); FillRect(hdc, &row, rbg); DeleteObject(rbg);
            // Follow checkbox (Game View only) drawn at far left
            RECT followR = MakeRectI(row.left + 6, row.top + 6, TL_BTN_W, TL_BTN_W);
            if (g_readOnly) {
                HBRUSH fbg = CreateSolidBrush(RGB(70, 85, 105)); FillRect(hdc, &followR, fbg); DeleteObject(fbg);
                if (i == g_followIndex) {
                    RECT inner{ followR.left + 6, followR.top + 6, followR.right - 6, followR.bottom - 6 };
                    HBRUSH on = CreateSolidBrush(RGB(235,235,235)); FillRect(hdc, &inner, on); DeleteObject(on);
                }
            }

            // Name field with active highlight; hover draws an outline box around the name
            int nameLeft = g_readOnly ? (followR.right + TL_GAP) : (row.left + 6);
            RECT nameR = MakeRectI(nameLeft, row.top + 6, TL_NAME_W, TL_ROW_H - 18);
            COLORREF nameBg = RGB(60,60,70);
            if (g_activeNameIndex == i)      nameBg = RGB(70,70,90);
            HBRUSH nbg = CreateSolidBrush(nameBg); FillRect(hdc, &nameR, nbg); DeleteObject(nbg);
            // Text layout:
            //  - In Game View (read-only), show name in its box, and coords in a separate box to the right.
            //  - In editor mode, show name in its box and coords in a separate box to the right (single-line).
            RECT locR{}; // coords box (read-only only)
            if (g_readOnly) {
                // name text (left)
                RECT nameTxt{ nameR.left + 6, nameR.top + 2, nameR.right - 6, nameR.bottom - 2 };
                SetTextColor(hdc, RGB(235,235,235));
                DrawTextW(hdc, (*g_tokens)[i].label.c_str(), (int)(*g_tokens)[i].label.size(), &nameTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                // coords box to the right
                locR = MakeRectI(nameR.right + TL_GAP, nameR.top, TL_LOC_W, nameR.bottom - nameR.top);
                HBRUSH lbg = CreateSolidBrush(RGB(68,70,88)); FillRect(hdc, &locR, lbg); DeleteObject(lbg);
                int px = (int)std::lround((*g_tokens)[i].pos.x);
                int py = (int)std::lround((*g_tokens)[i].pos.y);
                wchar_t coordBuf[64]; _snwprintf_s(coordBuf, _TRUNCATE, L"(%d, %d)", px, py);
                RECT locTxt{ locR.left + 6, locR.top + 2, locR.right - 6, locR.bottom - 2 };
                SetTextColor(hdc, RGB(205,205,215));
                DrawTextW(hdc, coordBuf, (int)wcslen(coordBuf), &locTxt, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            } else {
                // single-line name + coords box in editor mode
                RECT nameTxt{ nameR.left + 6, nameR.top + 2, nameR.right - 6, nameR.bottom - 2 };
                SetTextColor(hdc, RGB(235,235,235));
                DrawTextW(hdc, (*g_tokens)[i].label.c_str(), (int)(*g_tokens)[i].label.size(), &nameTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                RECT locR_edit = MakeRectI(nameR.right + TL_GAP, nameR.top, TL_LOC_W, nameR.bottom - nameR.top);
                HBRUSH lbg2 = CreateSolidBrush(RGB(68,70,88)); FillRect(hdc, &locR_edit, lbg2); DeleteObject(lbg2);
                int px = (int)std::lround((*g_tokens)[i].pos.x);
                int py = (int)std::lround((*g_tokens)[i].pos.y);
                wchar_t coordBuf[64]; _snwprintf_s(coordBuf, _TRUNCATE, L"(%d, %d)", px, py);
                RECT locTxt2{ locR_edit.left + 6, locR_edit.top + 2, locR_edit.right - 6, locR_edit.bottom - 2 };
                SetTextColor(hdc, RGB(205,205,215));
                DrawTextW(hdc, coordBuf, (int)wcslen(coordBuf), &locTxt2, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }

            // Hover selection box around the name cell
            if (g_hoverIndex == i) {
                HPEN pen = CreatePen(PS_SOLID, 2, RGB(180,200,255));
                HPEN oldP = (HPEN)SelectObject(hdc, pen);
                HBRUSH oldB = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, nameR.left, nameR.top, nameR.right, nameR.bottom);
                SelectObject(hdc, oldP); SelectObject(hdc, oldB); DeleteObject(pen);
            }

            // Size slider (editor only) — move to far right, left of the image button
            int sizeRight = row.right - 6 - TL_BTN_W - TL_GAP;
            RECT sizeBar = MakeRectI(sizeRight - TL_SIZE_W, row.top + 14, TL_SIZE_W, 8);
            if (!g_readOnly) {
                HBRUSH sbar = CreateSolidBrush(RGB(85,85,95)); FillRect(hdc, &sizeBar, sbar); DeleteObject(sbar);
                int sr = ClampI((*g_tokens)[i].r, MIN_TOKEN_R, MAX_TOKEN_R);
                float sn = (float)(sr - MIN_TOKEN_R) / (float)(MAX_TOKEN_R - MIN_TOKEN_R);
                int knobX = sizeBar.left + (int)std::lround(sn * (float)(sizeBar.right - sizeBar.left));
                RECT knob{ knobX - 6, sizeBar.top - 4, knobX + 6, sizeBar.bottom + 4 };
                HBRUSH skn = CreateSolidBrush(RGB(220,220,220)); FillRect(hdc, &knob, skn); DeleteObject(skn);
                // Size text
                wchar_t szBuf[32]; _snwprintf_s(szBuf, _TRUNCATE, L"%d px", sr);
                RECT szR{ sizeBar.left, sizeBar.bottom + 2, sizeBar.right, sizeBar.bottom + 18 };
                SetTextColor(hdc, RGB(200,200,200)); DrawTextW(hdc, szBuf, (int)wcslen(szBuf), &szR, DT_LEFT | DT_SINGLELINE);
            }

            // LOS slider (player tokens only) — shown only in Token List (read-only)
            if (g_readOnly && !IsEnemy((*g_tokens)[i])) {
                RECT losBar = MakeRectI(locR.right + 12, row.top + 14, TL_LOS_W, 8);
                HBRUSH lbar = CreateSolidBrush(RGB(85,85,95)); FillRect(hdc, &losBar, lbar); DeleteObject(lbar);
                float ln = ClampF(((*g_tokens)[i].losRange - MIN_LOS) / (MAX_LOS - MIN_LOS), 0.f, 1.f);
                int lknobX = losBar.left + (int)std::lround(ln * (float)(losBar.right - losBar.left));
                RECT lknob{ lknobX - 6, losBar.top - 4, lknobX + 6, losBar.bottom + 4 };
                HBRUSH lkn = CreateSolidBrush(RGB(180,200,255)); FillRect(hdc, &lknob, lkn); DeleteObject(lkn);
                wchar_t losBuf[48]; _snwprintf_s(losBuf, _TRUNCATE, L"LOS %.0f", (*g_tokens)[i].losRange);
                RECT losTxt{ losBar.left, losBar.bottom + 2, losBar.right, losBar.bottom + 18 };
                SetTextColor(hdc, RGB(200,220,255)); DrawTextW(hdc, losBuf, (int)wcslen(losBuf), &losTxt, DT_LEFT | DT_SINGLELINE);
            }

            // Image button (editor only)
            int rightX = row.right - 6; // anchor from the right edge
            if (!g_readOnly) {
                RECT imgBtn = MakeRectI(rightX - TL_BTN_W, row.top + 6, TL_BTN_W, TL_BTN_W);
                HBRUSH ibg = CreateSolidBrush(RGB(90,120,95)); FillRect(hdc, &imgBtn, ibg); DeleteObject(ibg);
                RECT ibTxt{ imgBtn.left, imgBtn.top, imgBtn.right, imgBtn.bottom };
                const wchar_t* btnTxt = L"..."; SetTextColor(hdc, RGB(10,20,10));
                DrawTextW(hdc, btnTxt, (int)wcslen(btnTxt), &ibTxt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                rightX = imgBtn.left - TL_GAP; // leave a gap before other right-side controls
            }

            // Visibility checkbox — shown only in Token List (read-only)
            if (g_readOnly) {
                RECT visR = MakeRectI(rightX - TL_BTN_W, row.top + 6, TL_BTN_W, TL_BTN_W);
                bool vis = (*g_tokens)[i].visible;
                COLORREF base = vis ? RGB(110,160,110) : RGB(70,70,80);
                base = vis ? RGB(95,130,95) : RGB(60,60,70); // subdued in read-only
                HBRUSH vbg = CreateSolidBrush(base); FillRect(hdc, &visR, vbg); DeleteObject(vbg);
                // Simple indication: filled inner rect when visible
                if (vis) {
                    RECT inner{ visR.left + 6, visR.top + 6, visR.right - 6, visR.bottom - 6 };
                    HBRUSH on = CreateSolidBrush(RGB(235,235,235)); FillRect(hdc, &inner, on); DeleteObject(on);
                }
            }

            // Reorder drag visual: highlight the dragged row
            if (g_readOnly && g_dragReorderIndex == i) {
                HPEN pen = CreatePen(PS_SOLID, 2, RGB(255,220,120));
                HPEN oldP = (HPEN)SelectObject(hdc, pen);
                HBRUSH oldB = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, row.left, row.top, row.right, row.bottom);
                SelectObject(hdc, oldP); SelectObject(hdc, oldB); DeleteObject(pen);
            }
        }
        y += TL_ROW_H;
    }
    // Status bar: mouse coordinates
    RECT statusR{ rc.left + 8, rc.bottom - TL_STATUS_H - 4, rc.right - 8, rc.bottom - 8 };
    HBRUSH sbg = CreateSolidBrush(RGB(38,41,50)); FillRect(hdc, &statusR, sbg); DeleteObject(sbg);
    wchar_t statusBuf[128];
    _snwprintf_s(statusBuf, _TRUNCATE, L"Mouse: world (%d, %d)  screen (%d, %d)", g_mouseWX, g_mouseWY, g_mouseSX, g_mouseSY);
    SetTextColor(hdc, RGB(210,210,220));
    DrawTextW(hdc, statusBuf, (int)wcslen(statusBuf), &statusR, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static LRESULT CALLBACK TLProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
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
        if (!g_tokens) return 0;
        POINT p{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        RECT rc; GetClientRect(hWnd, &rc);
        int innerTop = rc.top + 26 + 4; // title + gap
        int innerBottom = rc.bottom - 8;
        int headerH = (g_readOnly ? TL_HEADER_H : 0);
        int y = innerTop + headerH - g_scroll;
        bool handled = false;
        for (int i = 0; i < (int)g_tokens->size(); ++i) {
            RECT row = MakeRectI(rc.left + 8, y, (rc.right - rc.left) - 16, TL_ROW_H - 4);
            if (row.bottom >= innerTop && row.top <= innerBottom) {
                int nameLeft = row.left + 6;
                if (g_readOnly) {
                    RECT followR = MakeRectI(row.left + 6, row.top + 6, TL_BTN_W, TL_BTN_W);
                    nameLeft = followR.right + TL_GAP;
                }
                RECT nameR = MakeRectI(nameLeft, row.top + 6, TL_NAME_W, TL_ROW_H - 18);
                int sizeRight = row.right - 6 - TL_BTN_W - TL_GAP;
                RECT sizeBar = MakeRectI(sizeRight - TL_SIZE_W, row.top + 14, TL_SIZE_W, 8);

                if (g_readOnly) {
                    // 1) Follow checkbox (single-select)
                    RECT followHit = MakeRectI(row.left + 6, row.top + 6, TL_BTN_W, TL_BTN_W);
                    if (RectContains(followHit, p)) {
                        int newIdx = (g_followIndex == i ? -1 : i);
                        g_followIndex = newIdx;
                        handled = true;
                        if (g_ownerWnd && IsWindow(g_ownerWnd)) {
                            PostMessageW(g_ownerWnd, WM_APP + 21, (WPARAM)newIdx, 0);
                        }
                    } else {
                        // 2) Visibility toggle
                        RECT visR = MakeRectI(row.right - TL_BTN_W - 6, row.top + 6, TL_BTN_W, TL_BTN_W);
                        if (RectContains(visR, p)) {
                            (*g_tokens)[i].visible = !(*g_tokens)[i].visible;
                            handled = true;
                            if (g_ownerWnd && IsWindow(g_ownerWnd)) InvalidateRect(g_ownerWnd, nullptr, FALSE);
                        } else if (!IsEnemy((*g_tokens)[i])) {
                            // 3) LOS slider (players only)
                            RECT locR = MakeRectI(nameR.right + TL_GAP, nameR.top, TL_LOC_W, nameR.bottom - nameR.top);
                            RECT losBar = MakeRectI(locR.right + 12, row.top + 14, TL_LOS_W, 8);
                            if (RectContains(losBar, p)) {
                                float t = (float)(p.x - losBar.left) / (float)(losBar.right - losBar.left);
                                t = ClampF(t, 0.f, 1.f);
                                float los = MIN_LOS + t * (MAX_LOS - MIN_LOS);
                                (*g_tokens)[i].losRange = los;
                                g_dragLOSIndex = i; SetCapture(hWnd); handled = true;
                                if (g_ownerWnd && IsWindow(g_ownerWnd)) InvalidateRect(g_ownerWnd, nullptr, FALSE);
                            }
                        }
                        // 4) Reorder drag via name/coords regions
                        if (!handled) {
                            RECT locR2 = MakeRectI(nameR.right + TL_GAP, nameR.top, TL_LOC_W, nameR.bottom - nameR.top);
                            if (RectContains(nameR, p) || RectContains(locR2, p)) {
                                g_dragReorderIndex = i;
                                g_dragReorderMouseY = p.y;
                                SetCapture(hWnd);
                                handled = true;
                            }
                        }
                    }
                }

                if (!g_readOnly) {
                    // Editor mode: name edit, size drag, image selection
                    if (RectContains(nameR, p)) {
                        g_activeNameIndex = i; handled = true;
                    } else if (RectContains(sizeBar, p)) {
                        float t = (float)(p.x - sizeBar.left) / (float)(sizeBar.right - sizeBar.left);
                        t = ClampF(t, 0.f, 1.f);
                        int r = (int)std::lround(MIN_TOKEN_R + t * (MAX_TOKEN_R - MIN_TOKEN_R));
                        (*g_tokens)[i].r = r; g_dragSizeIndex = i; SetCapture(hWnd); handled = true;
                        if (g_ownerWnd && IsWindow(g_ownerWnd)) InvalidateRect(g_ownerWnd, nullptr, FALSE);
                    } else {
                        RECT imgBtn = MakeRectI(row.right - TL_BTN_W - 6, row.top + 6, TL_BTN_W, TL_BTN_W);
                        if (RectContains(imgBtn, p)) {
                            wchar_t file[1024] = L"";
                            OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof(ofn);
                            ofn.hwndOwner = g_ownerWnd ? g_ownerWnd : hWnd;
                            ofn.lpstrFilter = L"Image Files (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0All Files (*.*)\0*.*\0\0";
                            ofn.lpstrFile = file; ofn.nMaxFile = (DWORD)(sizeof(file)/sizeof(file[0]));
                            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
                            if (GetOpenFileNameW(&ofn)) {
                                if ((*g_tokens)[i].img) { delete (*g_tokens)[i].img; (*g_tokens)[i].img = nullptr; }
                                Image* im = Image::FromFile(file, FALSE);
                                if (im && im->GetLastStatus() == Ok) {
                                    (*g_tokens)[i].img = im; (*g_tokens)[i].imgPath = file;
                                    if (g_ownerWnd && IsWindow(g_ownerWnd)) InvalidateRect(g_ownerWnd, nullptr, FALSE);
                                } else {
                                    if (im) delete im;
                                    MessageBoxW(hWnd, L"Failed to load token image.", L"TokenBoard", MB_OK | MB_ICONERROR);
                                }
                                handled = true;
                            }
                        }
                    }
                }
            }
            y += TL_ROW_H;
            if (handled) break;
        }
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0; }
    case WM_MOUSEMOVE: {
        if (!g_tokens) return 0;
        bool dragging = false;
        RECT rc; GetClientRect(hWnd, &rc);
        int innerTop = rc.top + 26 + 4;
        int headerH = (g_readOnly ? TL_HEADER_H : 0);
        if (g_readOnly) {
            // Reorder drag handling
            if (g_dragReorderIndex >= 0 && g_dragReorderIndex < (int)g_tokens->size()) {
                g_dragReorderMouseY = GET_Y_LPARAM(lParam);
                int relY = g_dragReorderMouseY - (innerTop + headerH - g_scroll);
                int target = ClampI(relY / TL_ROW_H, 0, (int)g_tokens->size() - 1);
                if (target != g_dragReorderIndex) {
                    // move the dragged item to target index by swapping stepwise or using insert/erase
                    int src = g_dragReorderIndex;
                    Token moving = (*g_tokens)[src];
                    (*g_tokens).erase(g_tokens->begin() + src);
                    (*g_tokens).insert(g_tokens->begin() + target, moving);
                    g_dragReorderIndex = target;
                    dragging = true;
                    if (g_ownerWnd && IsWindow(g_ownerWnd)) InvalidateRect(g_ownerWnd, nullptr, FALSE);
                }
            }
            if (g_dragLOSIndex >= 0 && g_dragLOSIndex < (int)g_tokens->size()) {
                int i = g_dragLOSIndex;
                int yRow = innerTop + headerH - g_scroll + i * TL_ROW_H;
                RECT nameR = MakeRectI(rc.left + 8 + 6, yRow + 6, TL_NAME_W, TL_ROW_H - 18);
                RECT locR = MakeRectI(nameR.right + TL_GAP, nameR.top, TL_LOC_W, nameR.bottom - nameR.top);
                RECT losBar = MakeRectI(locR.right + 12, yRow + 14, TL_LOS_W, 8);
                float t = (float)(GET_X_LPARAM(lParam) - losBar.left) / (float)(losBar.right - losBar.left);
                t = ClampF(t, 0.f, 1.f);
                float los = MIN_LOS + t * (MAX_LOS - MIN_LOS);
                (*g_tokens)[i].losRange = los; dragging = true;
                if (g_ownerWnd && IsWindow(g_ownerWnd)) InvalidateRect(g_ownerWnd, nullptr, FALSE);
            }
        } else {
            if (g_dragSizeIndex >= 0 && g_dragSizeIndex < (int)g_tokens->size()) {
                int i = g_dragSizeIndex;
                int yRow = innerTop + headerH - g_scroll + i * TL_ROW_H;
                RECT row = MakeRectI(rc.left + 8, yRow, (rc.right - rc.left) - 16, TL_ROW_H - 4);
                int sizeRight = row.right - 6 - TL_BTN_W - TL_GAP;
                RECT sizeBar = MakeRectI(sizeRight - TL_SIZE_W, yRow + 14, TL_SIZE_W, 8);
                float t = (float)(GET_X_LPARAM(lParam) - sizeBar.left) / (float)(sizeBar.right - sizeBar.left);
                t = ClampF(t, 0.f, 1.f); int r = (int)std::lround(MIN_TOKEN_R + t * (MAX_TOKEN_R - MIN_TOKEN_R));
                (*g_tokens)[i].r = r; dragging = true; if (g_ownerWnd && IsWindow(g_ownerWnd)) InvalidateRect(g_ownerWnd, nullptr, FALSE);
            }
        }
        if (dragging) { InvalidateRect(hWnd, nullptr, FALSE); return 0; }
        break; }
    case WM_LBUTTONUP:
        if (g_dragSizeIndex >= 0 || g_dragLOSIndex >= 0 || g_dragReorderIndex >= 0) {
            g_dragSizeIndex = -1; g_dragLOSIndex = -1; g_dragReorderIndex = -1;
            ReleaseCapture(); InvalidateRect(hWnd, nullptr, FALSE);
            if (g_ownerWnd && IsWindow(g_ownerWnd)) InvalidateRect(g_ownerWnd, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        int z = GET_WHEEL_DELTA_WPARAM(wParam); // +120 or -120 per notch
        int deltaRows = (z / WHEEL_DELTA);
        int delta = -deltaRows * 40; // pixels per notch
        // clamp scroll
        RECT rc; GetClientRect(hWnd, &rc);
        int contentH = (int)(g_tokens ? g_tokens->size() : 0) * TL_ROW_H;
        int headerH = (g_readOnly ? TL_HEADER_H : 0);
        int viewH = (rc.bottom - rc.top) - 30 - headerH - 8 - TL_STATUS_H;
        g_scroll = ClampI(g_scroll + delta, 0, std::max(0, contentH - viewH));
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0; }
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) { if (g_activeNameIndex >= 0) { g_activeNameIndex = -1; InvalidateRect(hWnd, nullptr, FALSE); return 0; } }
        if (wParam == VK_RETURN) { if (g_activeNameIndex >= 0) { g_activeNameIndex = -1; InvalidateRect(hWnd, nullptr, FALSE); return 0; } }
        break;
    case WM_CHAR: {
        if (g_readOnly) return 0;
        if (g_tokens && g_activeNameIndex >= 0 && g_activeNameIndex < (int)g_tokens->size()) {
            wchar_t ch = (wchar_t)wParam;
            if (ch == L'\r') return 0;
            if (ch == L'\b') { if (!(*g_tokens)[g_activeNameIndex].label.empty()) (*g_tokens)[g_activeNameIndex].label.pop_back(); }
            else if (ch >= 32) { (*g_tokens)[g_activeNameIndex].label.push_back(ch); }
            if (g_ownerWnd && IsWindow(g_ownerWnd)) InvalidateRect(g_ownerWnd, nullptr, FALSE);
            InvalidateRect(hWnd, nullptr, FALSE);
            return 0;
        }
        break; }
    case WM_CLOSE:
        ShowWindow(hWnd, SW_HIDE); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void EnsureClass() {
    static ATOM s_atom = 0; if (s_atom) return;
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = TLProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = L"TokenListPanelWnd";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    s_atom = RegisterClassExW(&wc);
}

void TokenList_Init(HINSTANCE hInst, HWND owner) {
    g_hInst = hInst; g_ownerWnd = owner; EnsureClass();
    if (!g_tlWnd) {
        RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        int w = 760, h = 520;
        int x = work.left + 160, y = work.top + 120;
        if (owner && IsWindow(owner)) {
            RECT o{}; GetWindowRect(owner, &o);
            x = o.right + 12; y = o.top + 40; // place near the right of main window
            // Clamp into work area
            if (x + w > work.right) x = std::max(work.left, work.right - w);
            if (y + h > work.bottom) y = std::max(work.top, work.bottom - h);
        }
        DWORD ex = WS_EX_TOPMOST;
        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_MINIMIZEBOX | WS_SYSMENU;
        g_tlWnd = CreateWindowExW(ex, L"TokenListPanelWnd", L"Token List", style,
            x, y, w, h, nullptr, nullptr, g_hInst, nullptr);
        if (g_tlWnd && IsWindow(g_tlWnd)) {
            SetWindowTextW(g_tlWnd, g_readOnly ? L"Token List" : L"Token Editor");
        }
    }
}

void TokenList_Destroy() {
    if (g_tlWnd && IsWindow(g_tlWnd)) { DestroyWindow(g_tlWnd); }
    g_tlWnd = nullptr; g_tokens = nullptr; g_ownerWnd = nullptr;
}

void TokenList_BindTokens(std::vector<Token>* tokens) {
    g_tokens = tokens; TokenList_Invalidate();
}

void TokenList_SetFont(HFONT font) {
    g_tlFont = font; TokenList_Invalidate();
}

void TokenList_SetReadOnly(bool readOnly) {
    g_readOnly = readOnly;
    if (g_tlWnd && IsWindow(g_tlWnd)) {
        SetWindowTextW(g_tlWnd, g_readOnly ? L"Token List" : L"Token Editor");
        if (g_readOnly) {
            // Clear any active edit/drag state when switching to read-only
            g_activeNameIndex = -1;
            g_dragSizeIndex = -1;
            g_dragLOSIndex = -1;
            ReleaseCapture();
        }
        InvalidateRect(g_tlWnd, nullptr, TRUE);
    }
}

void TokenList_Show(bool show) {
    if (!g_tlWnd) return; ShowWindow(g_tlWnd, show ? SW_SHOW : SW_HIDE); if (show) UpdateWindow(g_tlWnd);
}

bool TokenList_IsVisible() {
    return g_tlWnd && IsWindow(g_tlWnd) && IsWindowVisible(g_tlWnd);
}

void TokenList_Invalidate() {
    if (g_tlWnd && IsWindow(g_tlWnd)) InvalidateRect(g_tlWnd, nullptr, TRUE);
}

void TokenList_SetMouseCoords(int worldX, int worldY, int screenX, int screenY) {
    g_mouseWX = worldX; g_mouseWY = worldY; g_mouseSX = screenX; g_mouseSY = screenY;
    if (g_tlWnd && IsWindow(g_tlWnd)) InvalidateRect(g_tlWnd, nullptr, FALSE);
}

void TokenList_SetHoveredIndex(int index) {
    if (index != g_hoverIndex) {
        g_hoverIndex = index;
        if (g_tlWnd && IsWindow(g_tlWnd)) InvalidateRect(g_tlWnd, nullptr, FALSE);
    }
}

void TokenList_SetFollowIndex(int index) {
    if (g_followIndex != index) {
        g_followIndex = index;
        if (g_tlWnd && IsWindow(g_tlWnd)) InvalidateRect(g_tlWnd, nullptr, FALSE);
    }
}
