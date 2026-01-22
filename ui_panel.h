#pragma once
#include <windows.h>

// Lightweight UI/help panel shown on Tab.
// Encapsulated to avoid coupling with main window logic.

// Toggle visibility (create on first show). Owner may be the main window.
void UiPanel_Toggle(HINSTANCE hInst, HWND owner);

// Optionally set a font to be used by the panel (pass null to reset).
void UiPanel_SetFont(HFONT font);

// Sync the Token View button highlight with actual Token List visibility.
void UiPanel_SetTokenViewHighlight(bool on);

// Sync helpers for other UI elements:
// - Grid highlight reflects current grid visibility
// - Snap highlight reflects snap-to-grid state
// - Background scale slider/label percent (10..300)
void UiPanel_SetGridHighlight(bool on);
void UiPanel_SetSnapHighlight(bool on);
void UiPanel_SetBgScalePercent(int pct);
// - Background alpha slider/label percent (0..100)
void UiPanel_SetBgAlphaPercent(int pct);
// GM-only: highlight for Add Location (center-on-click) mode
void UiPanel_SetLocationHighlight(bool on);
// Game View: highlight for Locations list visibility toggle
void UiPanel_SetLocationsViewHighlight(bool on);
// Game View: highlight for Fullscreen toggle button
void UiPanel_SetFullscreenHighlight(bool on);

// Public tab identifier so main can query current view mode.
enum class UiPanelTab { GameView = 0, GMView = 1, Tokens = 2 };

// Returns current active tab.
UiPanelTab UiPanel_GetActiveTab();

// Convenience: true when Game View tab is active.
bool UiPanel_IsGameView();

// Clean up any created resources/windows.
void UiPanel_Destroy();
