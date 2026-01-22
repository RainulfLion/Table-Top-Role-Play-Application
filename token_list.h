#pragma once
#include <windows.h>
#include <vector>
#include "board_types.h"

// Token List Panel API
// Initialize the token list panel window (modeless). Does not show by default.
void TokenList_Init(HINSTANCE hInst, HWND owner);

// Destroy the token list panel if it exists.
void TokenList_Destroy();

// Bind the token data vector so the panel can display and edit tokens.
void TokenList_BindTokens(std::vector<Token>* tokens);

// Set the UI font used for drawing text in the panel.
void TokenList_SetFont(HFONT font);

// Set read-only mode (true for Game View token list; false for Token Editor)
void TokenList_SetReadOnly(bool readOnly);

// Show or hide the token list panel.
void TokenList_Show(bool show);

// Returns true if the token list panel is visible.
bool TokenList_IsVisible();

// Invalidate/redraw the panel (safe to call even if hidden/not created).
void TokenList_Invalidate();

// Update the panel with current mouse coordinates (world and screen) for status display.
void TokenList_SetMouseCoords(int worldX, int worldY, int screenX, int screenY);

// Update which token (by index) is currently hovered in the main view for row highlight.
void TokenList_SetHoveredIndex(int index);

// In Game View, set which token index is "followed" (single checkbox at left). Use -1 for none.
void TokenList_SetFollowIndex(int index);
