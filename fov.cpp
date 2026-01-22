#include "fov.h"
#include <algorithm>
#include <cmath>

using namespace Gdiplus;

struct Segment { POINTF a; POINTF b; };

// Forward declaration used by helpers defined above their definition
static void build_wall_segments(const std::vector<Wall>& walls, std::vector<Segment>& segs);

static inline bool intersect_ray_seg(const POINTF& o, const POINTF& dir, const Segment& s, float& outT) {
    float sx = s.b.x - s.a.x;
    float sy = s.b.y - s.a.y;
    float denom = dir.x * sy - dir.y * sx;
    if (std::fabs(denom) < 1e-6f) return false; // parallel
    // Use vector from ray origin to segment start as (s.a - o)
    float ox = s.a.x - o.x;
    float oy = s.a.y - o.y;
    float t = (ox * sy - oy * sx) / denom;           // along the ray
    float u = (ox * dir.y - oy * dir.x) / denom;     // along the segment [0,1]
    const float eps = 1e-5f;
    if (t >= 0.0f - eps && u >= 0.0f - eps && u <= 1.0f + eps) { outT = t; return true; }
    return false;
}

static void build_segments_with_viewbbox(const RECT& rcView, int bgOffsetX, int bgOffsetY, float scale,
                                         const std::vector<Wall>& walls, std::vector<Segment>& segs) {
    segs.clear(); segs.reserve(walls.size() * 4 + 4);
    build_wall_segments(walls, segs);
    // Convert screen-space client rect edges to world-space using inverse camera transform
    float inv = (scale != 0.0f) ? (1.0f / scale) : 1.0f;
    POINTF tl{ (float)(rcView.left  - bgOffsetX) * inv, (float)(rcView.top    - bgOffsetY) * inv };
    POINTF br{ (float)(rcView.right - bgOffsetX) * inv, (float)(rcView.bottom - bgOffsetY) * inv };
    POINTF tr{ br.x, tl.y }, bl{ tl.x, br.y };
    segs.push_back(Segment{ tl, tr });
    segs.push_back(Segment{ tr, br });
    segs.push_back(Segment{ br, bl });
    segs.push_back(Segment{ bl, tl });
}

static void build_visibility_polygon_screen(const POINTF& o,
                                            const std::vector<Segment>& segs,
                                            int bgOffsetX,
                                            int bgOffsetY,
                                            float scale,
                                            float maxRange,
                                            int rayCount,
                                            std::vector<PointF>& outScreenPts) {
    outScreenPts.clear();
    const float TWO_PI = 6.283185307179586f;
    if (rayCount < 16) rayCount = 16;
    if (maxRange <= 0) maxRange = 10000.0f;
    outScreenPts.reserve((size_t)rayCount);
    for (int i = 0; i < rayCount; ++i) {
        float ang = (TWO_PI * i) / (float)rayCount;
        POINTF dir{ std::cos(ang), std::sin(ang) };
        float bestT = maxRange;
        for (const auto& seg : segs) {
            float t; if (intersect_ray_seg(o, dir, seg, t)) { if (t >= 0.0f && t < bestT) bestT = t; }
        }
        POINTF hit{ o.x + dir.x * bestT, o.y + dir.y * bestT };
        outScreenPts.emplace_back((REAL)(hit.x * scale + bgOffsetX), (REAL)(hit.y * scale + bgOffsetY));
    }
}

void Fov_BuildVisibilityRegion(Region& outRegion,
                               const RECT& rcView,
                               const std::vector<POINTF>& origins,
                               const std::vector<Wall>& walls,
                               int bgOffsetX,
                               int bgOffsetY,
                               float scale,
                               float maxRange,
                               int rayCount) {
    std::vector<Segment> segs; build_segments_with_viewbbox(rcView, bgOffsetX, bgOffsetY, scale, walls, segs);
    outRegion.MakeEmpty();
    std::vector<PointF> spts; spts.reserve((size_t)rayCount);
    for (const auto& o : origins) {
        build_visibility_polygon_screen(o, segs, bgOffsetX, bgOffsetY, scale, maxRange, rayCount, spts);
        if (!spts.empty()) {
            GraphicsPath path(FillModeWinding);
            path.AddPolygon(spts.data(), (INT)spts.size());
            outRegion.Union(&path);
        }
    }
}

HRGN Fov_BuildVisibilityHRGN(const RECT& rcView,
                             const std::vector<POINTF>& origins,
                             const std::vector<Wall>& walls,
                             int bgOffsetX,
                             int bgOffsetY,
                             float scale,
                             float maxRange,
                             int rayCount) {
    std::vector<Segment> segs; build_segments_with_viewbbox(rcView, bgOffsetX, bgOffsetY, scale, walls, segs);
    HRGN hUnion = CreateRectRgn(0,0,0,0); // start empty
    std::vector<PointF> spts;
    std::vector<POINT> ipts;
    for (const auto& o : origins) {
        spts.clear(); ipts.clear();
        build_visibility_polygon_screen(o, segs, bgOffsetX, bgOffsetY, scale, maxRange, rayCount, spts);
        if (spts.size() < 3) continue;
        ipts.reserve(spts.size());
        for (const auto& p : spts) ipts.push_back(POINT{ (int)std::lround(p.X), (int)std::lround(p.Y) });
        HRGN hPoly = CreatePolygonRgn(ipts.data(), (int)ipts.size(), WINDING);
        if (!hPoly) continue;
        HRGN hNew = CreateRectRgn(0,0,0,0);
        CombineRgn(hNew, hUnion, hPoly, RGN_OR);
        DeleteObject(hUnion); DeleteObject(hPoly);
        hUnion = hNew;
    }
    return hUnion;
}

HRGN Fov_BuildVisibilityHRGN_Varying(const RECT& rcView,
                                     const std::vector<POINTF>& origins,
                                     const std::vector<Wall>& walls,
                                     int bgOffsetX,
                                     int bgOffsetY,
                                     float scale,
                                     const std::vector<float>& perRange,
                                     int rayCount) {
    std::vector<Segment> segs; build_segments_with_viewbbox(rcView, bgOffsetX, bgOffsetY, scale, walls, segs);
    HRGN hUnion = CreateRectRgn(0,0,0,0); // start empty
    std::vector<PointF> spts;
    std::vector<POINT> ipts;
    const float fallbackRange = 10000.0f;
    for (size_t i = 0; i < origins.size(); ++i) {
        spts.clear(); ipts.clear();
        float useRange = (i < perRange.size() ? perRange[i] : fallbackRange);
        if (useRange <= 0) useRange = fallbackRange;
        build_visibility_polygon_screen(origins[i], segs, bgOffsetX, bgOffsetY, scale, useRange, rayCount, spts);
        if (spts.size() < 3) continue;
        ipts.reserve(spts.size());
        for (const auto& p : spts) ipts.push_back(POINT{ (int)std::lround(p.X), (int)std::lround(p.Y) });
        HRGN hPoly = CreatePolygonRgn(ipts.data(), (int)ipts.size(), WINDING);
        if (!hPoly) continue;
        HRGN hNew = CreateRectRgn(0,0,0,0);
        CombineRgn(hNew, hUnion, hPoly, RGN_OR);
        DeleteObject(hUnion); DeleteObject(hPoly);
        hUnion = hNew;
    }
    return hUnion;
}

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
                             int rayCount) {
    if (!show) return;

    Graphics gfx(hdc);
    gfx.SetSmoothingMode(SmoothingModeAntiAlias);

    // Prepare a region that starts as the full screen rect
    Rect full(rcView.left, rcView.top, rcView.right - rcView.left, rcView.bottom - rcView.top);
    Region darkRegion(full);

    // Build segments once, including the view bounds converted to world space
    std::vector<Segment> segs; build_segments_with_viewbbox(rcView, bgOffsetX, bgOffsetY, scale, walls, segs);

    // Subtract each token's visibility polygon using its own range
    const float fallbackRange = 10000.0f;
    for (size_t i = 0; i < origins.size(); ++i) {
        float useRange = (i < perRange.size() ? perRange[i] : fallbackRange);
        if (useRange <= 0) useRange = fallbackRange;
        std::vector<PointF> spts; spts.reserve((size_t)rayCount);
        build_visibility_polygon_screen(origins[i], segs, bgOffsetX, bgOffsetY, scale, useRange, rayCount, spts);
        if (!spts.empty()) {
            GraphicsPath path(FillModeWinding);
            path.AddPolygon(spts.data(), (INT)spts.size());
            darkRegion.Exclude(&path);
        }
    }

    // Fill remaining area (outside FOV) with dark color using requested alpha
    int a = (int)std::lround(std::clamp(shadeAlpha, 0.0f, 1.0f) * 255.0f);
    SolidBrush shade(Color(a, 0, 0, 0));
    gfx.FillRegion(&shade, &darkRegion);
}

static void build_wall_segments(const std::vector<Wall>& walls, std::vector<Segment>& segs) {
    for (const auto& w : walls) {
        if (w.pts.size() < 2) continue;
        for (size_t i = 1; i < w.pts.size(); ++i) {
            segs.push_back(Segment{ w.pts[i-1], w.pts[i] });
        }
    }
}

static std::vector<POINTF> build_visibility_polygon(const POINTF& origin,
                                                    const RECT& rcView,
                                                    int bgOffsetX,
                                                    int bgOffsetY,
                                                    const std::vector<Wall>& walls) {
    std::vector<Segment> segs; segs.reserve(walls.size() * 4 + 4);
    build_wall_segments(walls, segs);
    // Add bounding box segments from current view converted to world (screen - offset)
    POINTF tl{ (float)(rcView.left  - bgOffsetX), (float)(rcView.top    - bgOffsetY) };
    POINTF br{ (float)(rcView.right - bgOffsetX), (float)(rcView.bottom - bgOffsetY) };
    POINTF tr{ br.x, tl.y }, bl{ tl.x, br.y };
    segs.push_back(Segment{ tl, tr });
    segs.push_back(Segment{ tr, br });
    segs.push_back(Segment{ br, bl });
    segs.push_back(Segment{ bl, tl });

    std::vector<float> angles; angles.reserve(segs.size() * 6);
    auto add_angles = [&](const POINTF& p){
        float a = std::atan2(p.y - origin.y, p.x - origin.x);
        const float eps = 0.0008f;
        angles.push_back(a - eps);
        angles.push_back(a);
        angles.push_back(a + eps);
    };
    for (const auto& s : segs) { add_angles(s.a); add_angles(s.b); }

    struct CastHit { float ang; POINTF pt; };
    std::vector<CastHit> hits; hits.reserve(angles.size());
    for (float ang : angles) {
        POINTF dir{ std::cos(ang), std::sin(ang) };
        float bestT = 1e9f; bool found = false;
        for (const auto& seg : segs) {
            float t;
            if (intersect_ray_seg(origin, dir, seg, t)) {
                if (t < bestT) { bestT = t; found = true; }
            }
        }
        POINTF hit = found ? POINTF{ origin.x + dir.x * bestT, origin.y + dir.y * bestT }
                           : POINTF{ origin.x + dir.x * 5000.0f, origin.y + dir.y * 5000.0f };
        hits.push_back(CastHit{ ang, hit });
    }
    std::sort(hits.begin(), hits.end(), [](const CastHit& a, const CastHit& b){ return a.ang < b.ang; });

    std::vector<POINTF> poly; poly.reserve(hits.size());
    for (const auto& h : hits) poly.push_back(h.pt);
    return poly;
}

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
                     int rayCount) {
    if (!show) return;

    Graphics gfx(hdc);
    gfx.SetSmoothingMode(SmoothingModeAntiAlias);

    // Prepare a region that starts as the full screen rect
    Rect full(rcView.left, rcView.top, rcView.right - rcView.left, rcView.bottom - rcView.top);
    Region darkRegion(full);

    // Build wall segment list once
    std::vector<Segment> segs; segs.reserve(walls.size() * 4 + 4);
    build_wall_segments(walls, segs);
    // Add bounding box of current view in world coords to cap rays (inverse camera transform)
    float inv = (scale != 0.0f) ? (1.0f / scale) : 1.0f;
    POINTF tl{ (float)(rcView.left  - bgOffsetX) * inv, (float)(rcView.top    - bgOffsetY) * inv };
    POINTF br{ (float)(rcView.right - bgOffsetX) * inv, (float)(rcView.bottom - bgOffsetY) * inv };
    POINTF tr{ br.x, tl.y }, bl{ tl.x, br.y };
    segs.push_back(Segment{ tl, tr });
    segs.push_back(Segment{ tr, br });
    segs.push_back(Segment{ br, bl });
    segs.push_back(Segment{ bl, tl });

    const float TWO_PI = 6.283185307179586f;
    if (rayCount < 16) rayCount = 16;
    if (maxRange <= 0) maxRange = 10000.0f;

    // Subtract each token's visibility polygon (converted to screen space)
    for (const auto& o : origins) {
        std::vector<PointF> spts; spts.reserve((size_t)rayCount);
        for (int i = 0; i < rayCount; ++i) {
            float ang = (TWO_PI * i) / (float)rayCount;
            POINTF dir{ std::cos(ang), std::sin(ang) };
            float bestT = maxRange; bool found = false;
            for (const auto& seg : segs) {
                float t;
                if (intersect_ray_seg(o, dir, seg, t)) {
                    if (t >= 0.0f && t < bestT) { bestT = t; found = true; }
                }
            }
            POINTF hit{ o.x + dir.x * bestT, o.y + dir.y * bestT };
            REAL sx = (REAL)(hit.x * scale + bgOffsetX);
            REAL sy = (REAL)(hit.y * scale + bgOffsetY);
            spts.emplace_back(sx, sy);
        }
        GraphicsPath path(FillModeWinding);
        if (!spts.empty()) path.AddPolygon(spts.data(), (INT)spts.size());
        darkRegion.Exclude(&path);
    }

    // Fill remaining area (outside FOV) with dark color using requested alpha
    int a = (int)std::lround(std::clamp(shadeAlpha, 0.0f, 1.0f) * 255.0f);
    SolidBrush shade(Color(a, 0, 0, 0));
    gfx.FillRegion(&shade, &darkRegion);
}
