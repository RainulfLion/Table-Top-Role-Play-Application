#pragma once
#include <windows.h>
#include <vector>
#include <string>
#include "board_types.h"

// Lightweight read-only Locations list panel. Similar style to TokenList but simpler.
// The panel lists all bound locations with name and coordinates.

void LocationList_Init(HINSTANCE hInst, HWND owner);
void LocationList_Destroy();

void LocationList_BindLocations(const std::vector<Location>* locations);
void LocationList_SetFont(HFONT font);

void LocationList_Show(bool show);
bool LocationList_IsVisible();
void LocationList_Invalidate();

// Optional: feed mouse coords if needed for future interactions
void LocationList_SetMouseCoords(int wx, int wy, int sx, int sy);
void LocationList_SetHoveredIndex(int index);
