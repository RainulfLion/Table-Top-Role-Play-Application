#pragma once
#include <vector>
#include <windows.h> // Must be included before gdiplus.h
#include <gdiplus.h>
using namespace Gdiplus;
#include "board_types.h"

// Draws a dark overlay outside the union of visibility polygons from origins.
// - rcView: client rect (screen space)
// - origins: token world positions
// - walls: polyline walls in world space
// - bgOffsetX/Y: camera offset in pixels
// - show: if false, does nothing
void Fov_DrawOverlay(HDC hdc,
                     const RECT& rcView,
                     const std::vector<POINTF>& origins,
                     const std::vector<Wall>& walls,
                     int bgOffsetX,
                     int bgOffsetY,
                     float scale,
                     bool show,
                     float shadeAlpha,
                     float maxRange,
                     int rayCount);

// Build the union of visibility polygons for the given origins as a screen-space Region.
// outRegion will be replaced with the union. Caller may use it for clipping.
void Fov_BuildVisibilityRegion(Region& outRegion,
                               const RECT& rcView,
                               const std::vector<POINTF>& origins,
                               const std::vector<Wall>& walls,
                               int bgOffsetX,
                               int bgOffsetY,
                               float scale,
                               float maxRange,
                               int rayCount);

// Varying per-origin LOS range versions
void Fov_DrawOverlay_Varying(HDC hdc,
                             const RECT& rcView,
                             const std::vector<POINTF>& origins,
                             const std::vector<Wall>& walls,
                             int bgOffsetX,
                             int bgOffsetY,
                             float scale,
                             bool show,
                             float shadeAlpha,
                             const std::vector<float>& perRange,
                             int rayCount);

HRGN Fov_BuildVisibilityHRGN_Varying(const RECT& rcView,
                                     const std::vector<POINTF>& origins,
                                     const std::vector<Wall>& walls,
                                     int bgOffsetX,
                                     int bgOffsetY,
                                     float scale,
                                     const std::vector<float>& perRange,
                                     int rayCount);

// Build a Win32 HRGN representing the union of visibility polygons in screen space.
// Caller owns the returned region and must DeleteObject(HRGN) when done.
HRGN Fov_BuildVisibilityHRGN(const RECT& rcView,
                             const std::vector<POINTF>& origins,
                             const std::vector<Wall>& walls,
                             int bgOffsetX,
                             int bgOffsetY,
                             float scale,
                             float maxRange,
                             int rayCount);
