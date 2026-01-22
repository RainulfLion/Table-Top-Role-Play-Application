#pragma once
#include <vector>
#include <string>
#include <windows.h>

#ifndef TT_HAS_POINTF
#define TT_HAS_POINTF
struct POINTF { float x; float y; };
#endif

struct Wall {
    std::vector<POINTF> pts;
};

// Simple door represented as a single segment with a toggleable visible state
struct Door {
    POINTF a;      // segment start (world coords)
    POINTF b;      // segment end   (world coords)
    bool   visible; // if false, door is hidden from rendering (still hittable for GM)
};

// Named point of interest on the board (for camera centering)
struct Location {
    std::wstring name;
    POINTF pos; // world coordinates
    std::wstring mapPath; // associated map file path
    bool visible; // if false, marker is hidden from rendering and hit-test
};

// Forward declare GDI+ Image to avoid heavy include in this header
namespace Gdiplus { class Image; }

// Token shared type used by main and save modules
struct Token {
    POINTF pos;              // center (world)
    int r;                   // radius in world px
    COLORREF color;          // fill color when no image
    std::wstring label;      // display label
    Gdiplus::Image* img;     // optional token image (runtime only)
    std::wstring imgPath;    // original image file path (for persistence)
    float losRange;          // per-token LOS range (players)
    bool visible;            // if false, token is hidden from rendering
    bool isEnemy;            // persistent enemy/NPC classification (drives LOS/UI)
};
