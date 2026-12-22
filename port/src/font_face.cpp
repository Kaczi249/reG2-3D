// reG2-3D (turn 520): writes a style font as a TrueType face — see font_face.hpp.
//
// The tables are written by hand (cmap format 4, glyf/loca long, head, hhea, hmtx, maxp, name, OS/2 v0, post v3):
// a face the renderer's stb_truetype reads (port/renderer/gbh_api.cpp) and fontTools can parse.
#include "font_face.hpp"
#include <algorithm>
#include <math.h>
#include <string.h>

namespace PortFontFace
{
namespace
{
const s32 kUnits = 64;        // font units to an art pixel (unitsPerEm = ascent * 64)
// Turn 544: the corner radius and the stair-step tolerance about doubled (0.42 / 0.6 before) — the letters read as
// a smooth face rather than the pixel grid (sty_to_ttf.py's defaults are the same).
const f64 kCornerArt = 0.9;   // corner rounding radius, art pixels (sty_to_ttf.py --corners)
const f64 kSimplifyArt = 1.1; // Douglas-Peucker tolerance, art pixels (sty_to_ttf.py --simplify)
const f64 kMinCornerSin = 0.02;

struct V2
{
    f64 x, y;
};

bool Ink(const u8* pRows, s32 w, s32 h, s32 x, s32 y)
{
    return x >= 0 && x < w && y >= 0 && y < h && pRows[(size_t)y * 256 + x] != 0;
}

// ---------------------------------------------------------------------------------------------------------------
// The ink's exact pixel boundary, one loop per connected region (diagonal contacts merged by a counter-clockwise
// turn at the shared corner), counters as loops of their own: lattice points (x, y), y down, ink on the right.

struct Edge
{
    s32 ax, ay, bx, by;
    bool used;
};

void BoundaryLoops(const u8* pRows, s32 w, s32 h, std::vector<std::vector<std::pair<s32, s32>>>& loops)
{
    std::vector<Edge> edges;
    for (s32 y = 0; y < h; y++)
    {
        for (s32 x = 0; x < w; x++)
        {
            if (!Ink(pRows, w, h, x, y))
            {
                continue;
            }
            if (!Ink(pRows, w, h, x, y - 1))
            {
                edges.push_back({x, y, x + 1, y, false});
            }
            if (!Ink(pRows, w, h, x + 1, y))
            {
                edges.push_back({x + 1, y, x + 1, y + 1, false});
            }
            if (!Ink(pRows, w, h, x, y + 1))
            {
                edges.push_back({x + 1, y + 1, x, y + 1, false});
            }
            if (!Ink(pRows, w, h, x - 1, y))
            {
                edges.push_back({x, y + 1, x, y, false});
            }
        }
    }
    for (size_t e = 0; e < edges.size(); e++)
    {
        if (edges[e].used)
        {
            continue;
        }
        std::vector<std::pair<s32, s32>> loop;
        const s32 startX = edges[e].ax, startY = edges[e].ay;
        loop.push_back({startX, startY});
        size_t cur = e;
        while (true)
        {
            edges[cur].used = true;
            const s32 cx = edges[cur].bx, cy = edges[cur].by;
            if (cx == startX && cy == startY)
            {
                break;
            }
            loop.push_back({cx, cy});
            const s32 dx = edges[cur].bx - edges[cur].ax, dy = edges[cur].by - edges[cur].ay;
            // the next outgoing edge from (cx, cy): a counter-clockwise turn first, then straight, then clockwise
            const s32 stepX[4] = {dy, dx, -dy, -dx};
            const s32 stepY[4] = {-dx, dy, dx, -dy};
            s32 best = -1;
            s32 bestRank = 9;
            for (size_t f = 0; f < edges.size(); f++)
            {
                if (edges[f].used || edges[f].ax != cx || edges[f].ay != cy)
                {
                    continue;
                }
                const s32 sx = edges[f].bx - edges[f].ax, sy = edges[f].by - edges[f].ay;
                s32 rank = 5;
                for (s32 k = 0; k < 4; k++)
                {
                    if (stepX[k] == sx && stepY[k] == sy)
                    {
                        rank = k;
                        break;
                    }
                }
                if (rank < bestRank)
                {
                    bestRank = rank;
                    best = static_cast<s32>(f);
                }
            }
            if (best < 0)
            {
                break;
            }
            cur = static_cast<size_t>(best);
        }
        if (loop.size() >= 3)
        {
            loops.push_back(loop);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Douglas-Peucker: the stair steps become straight lines.

f64 SegDist(const V2& a, const V2& b, const V2& p)
{
    const f64 dx = b.x - a.x, dy = b.y - a.y;
    const f64 len2 = dx * dx + dy * dy;
    if (len2 < 1e-18)
    {
        return sqrt((p.x - a.x) * (p.x - a.x) + (p.y - a.y) * (p.y - a.y));
    }
    const f64 len = sqrt(len2);
    return fabs(dx * (p.y - a.y) - dy * (p.x - a.x)) / len;
}

std::vector<V2> DpChain(const std::vector<V2>& chain, f64 eps)
{
    const s32 n = static_cast<s32>(chain.size());
    std::vector<bool> keep(n, false);
    keep[0] = keep[n - 1] = true;
    std::vector<std::pair<s32, s32>> stack;
    stack.push_back({0, n - 1});
    while (!stack.empty())
    {
        const std::pair<s32, s32> range = stack.back();
        stack.pop_back();
        if (range.second - range.first < 2)
        {
            continue;
        }
        f64 best = 0.0;
        s32 bestIndex = -1;
        for (s32 i = range.first + 1; i < range.second; i++)
        {
            const f64 d = SegDist(chain[range.first], chain[range.second], chain[i]);
            if (d > best)
            {
                best = d;
                bestIndex = i;
            }
        }
        if (best > eps)
        {
            keep[bestIndex] = true;
            stack.push_back({range.first, bestIndex});
            stack.push_back({bestIndex, range.second});
        }
    }
    std::vector<V2> out;
    for (s32 i = 0; i < n; i++)
    {
        if (keep[i])
        {
            out.push_back(chain[i]);
        }
    }
    return out;
}

std::vector<V2> SimplifyClosed(const std::vector<V2>& pts, f64 eps)
{
    const s32 n = static_cast<s32>(pts.size());
    if (n < 4 || eps <= 0.0)
    {
        return pts;
    }
    f64 cx = 0.0, cy = 0.0;
    for (s32 i = 0; i < n; i++)
    {
        cx += pts[i].x;
        cy += pts[i].y;
    }
    cx /= n;
    cy /= n;
    s32 si = 0;
    f64 best = -1.0;
    for (s32 i = 0; i < n; i++)
    {
        const f64 d = (pts[i].x - cx) * (pts[i].x - cx) + (pts[i].y - cy) * (pts[i].y - cy);
        if (d > best)
        {
            best = d;
            si = i;
        }
    }
    s32 ei = 0;
    best = -1.0;
    for (s32 i = 0; i < n; i++)
    {
        const f64 d = (pts[i].x - pts[si].x) * (pts[i].x - pts[si].x) + (pts[i].y - pts[si].y) * (pts[i].y - pts[si].y);
        if (d > best)
        {
            best = d;
            ei = i;
        }
    }
    if (si == ei)
    {
        return pts;
    }
    std::vector<V2> arc1, arc2;
    for (s32 i = si;; i = (i + 1) % n)
    {
        arc1.push_back(pts[i]);
        if (i == ei)
        {
            break;
        }
    }
    for (s32 i = ei;; i = (i + 1) % n)
    {
        arc2.push_back(pts[i]);
        if (i == si)
        {
            break;
        }
    }
    std::vector<V2> a = DpChain(arc1, eps);
    std::vector<V2> b = DpChain(arc2, eps);
    a.pop_back();
    b.pop_back();
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

// ---------------------------------------------------------------------------------------------------------------
// Winding and nesting.

f64 Area(const std::vector<V2>& poly)
{
    f64 s = 0.0;
    const s32 n = static_cast<s32>(poly.size());
    for (s32 i = 0; i < n; i++)
    {
        const V2& p = poly[i];
        const V2& q = poly[(i + 1) % n];
        s += p.x * q.y - q.x * p.y;
    }
    return s * 0.5;
}

bool Inside(const V2& pt, const std::vector<V2>& poly)
{
    bool inside = false;
    const s32 n = static_cast<s32>(poly.size());
    for (s32 i = 0; i < n; i++)
    {
        const V2& p = poly[i];
        const V2& q = poly[(i + 1) % n];
        if ((p.y > pt.y) != (q.y > pt.y))
        {
            if (p.x + (pt.y - p.y) * (q.x - p.x) / (q.y - p.y) > pt.x)
            {
                inside = !inside;
            }
        }
    }
    return inside;
}

// A point a hair inside the polygon: the longest edge's midpoint off to the side its winding says.
V2 TestPoint(const std::vector<V2>& poly)
{
    const s32 n = static_cast<s32>(poly.size());
    f64 best = -1.0;
    s32 k = 0;
    for (s32 i = 0; i < n; i++)
    {
        const V2& p = poly[i];
        const V2& q = poly[(i + 1) % n];
        const f64 d = (q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y);
        if (d > best)
        {
            best = d;
            k = i;
        }
    }
    const V2& p = poly[k];
    const V2& q = poly[(k + 1) % n];
    const f64 len = best > 0.0 ? sqrt(best) : 1.0;
    const f64 side = Area(poly) > 0.0 ? 1.0 : -1.0;
    V2 out;
    out.x = (p.x + q.x) * 0.5 - side * (q.y - p.y) / len * 0.02;
    out.y = (p.y + q.y) * 0.5 + side * (q.x - p.x) / len * 0.02;
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// A glyph's outline as TrueType contours: outer clockwise, counters counter-clockwise, corners rounded.

struct GPoint
{
    s32 x, y;
    bool on;
};

struct Contour
{
    std::vector<GPoint> mPoints;
};

s32 RoundUnits(f64 v)
{
    return static_cast<s32>(floor(v + 0.5));
}

struct Corner
{
    bool mRound;
    V2 mPa, mP, mPb;
};

void RoundContour(const std::vector<V2>& poly, f64 radius, Contour& out)
{
    const s32 n = static_cast<s32>(poly.size());
    std::vector<Corner> corners;
    corners.resize(n);
    s32 firstRound = -1;
    for (s32 k = 0; k < n; k++)
    {
        const V2& p = poly[k];
        const V2& a = poly[(k + n - 1) % n];
        const V2& b = poly[(k + 1) % n];
        const f64 ax = a.x - p.x, ay = a.y - p.y;
        const f64 bx = b.x - p.x, by = b.y - p.y;
        const f64 la = sqrt(ax * ax + ay * ay);
        const f64 lb = sqrt(bx * bx + by * by);
        Corner& c = corners[k];
        c.mP = p;
        c.mRound = la > 1e-6 && lb > 1e-6 && fabs(ax * by - ay * bx) > kMinCornerSin * la * lb;
        if (c.mRound)
        {
            f64 r = radius;
            if (r > 0.45 * la)
            {
                r = 0.45 * la;
            }
            if (r > 0.45 * lb)
            {
                r = 0.45 * lb;
            }
            c.mPa.x = p.x + ax / la * r;
            c.mPa.y = p.y + ay / la * r;
            c.mPb.x = p.x + bx / lb * r;
            c.mPb.y = p.y + by / lb * r;
            if (firstRound < 0)
            {
                firstRound = k;
            }
        }
    }
    out.mPoints.clear();
    if (firstRound < 0)
    {
        for (s32 k = 0; k < n; k++)
        {
            out.mPoints.push_back({RoundUnits(poly[k].x), RoundUnits(poly[k].y), true});
        }
        return;
    }
    for (s32 step = 0; step < n; step++)
    {
        const Corner& c = corners[(firstRound + step) % n];
        if (c.mRound)
        {
            out.mPoints.push_back({RoundUnits(c.mPa.x), RoundUnits(c.mPa.y), true});
            out.mPoints.push_back({RoundUnits(c.mP.x), RoundUnits(c.mP.y), false});
            out.mPoints.push_back({RoundUnits(c.mPb.x), RoundUnits(c.mPb.y), true});
        }
        else
        {
            out.mPoints.push_back({RoundUnits(c.mP.x), RoundUnits(c.mP.y), true});
        }
    }
    // Drop points that rounded onto their predecessor (the contour's last and first too).
    std::vector<GPoint> clean;
    for (size_t i = 0; i < out.mPoints.size(); i++)
    {
        const GPoint& p = out.mPoints[i];
        if (!clean.empty() && clean.back().x == p.x && clean.back().y == p.y && clean.back().on == p.on)
        {
            continue;
        }
        clean.push_back(p);
    }
    while (clean.size() > 1 && clean.back().x == clean.front().x && clean.back().y == clean.front().y &&
           clean.back().on == clean.front().on)
    {
        clean.pop_back();
    }
    // The first point has to be on-curve.
    size_t firstOn = clean.size();
    for (size_t i = 0; i < clean.size(); i++)
    {
        if (clean[i].on)
        {
            firstOn = i;
            break;
        }
    }
    if (firstOn == clean.size())
    {
        clean.clear();
    }
    else if (firstOn > 0)
    {
        std::rotate(clean.begin(), clean.begin() + static_cast<long>(firstOn), clean.end());
    }
    out.mPoints.swap(clean);
}

bool BuildGlyphContours(const u8* pRows, s32 w, s32 h, s32 ascent, std::vector<Contour>& contours)
{
    contours.clear();
    std::vector<std::vector<std::pair<s32, s32>>> loops;
    BoundaryLoops(pRows, w, h, loops);
    if (loops.empty())
    {
        return false;
    }
    const f64 top = static_cast<f64>(ascent) * kUnits;
    std::vector<std::vector<V2>> polys;
    for (size_t l = 0; l < loops.size(); l++)
    {
        std::vector<V2> lattice;
        lattice.reserve(loops[l].size());
        for (size_t i = 0; i < loops[l].size(); i++)
        {
            lattice.push_back({static_cast<f64>(loops[l][i].first), static_cast<f64>(loops[l][i].second)});
        }
        std::vector<V2> simple = SimplifyClosed(lattice, kSimplifyArt);
        if (simple.size() < 4)
        {
            simple = lattice;
        }
        std::vector<V2> poly;
        for (size_t i = 0; i < simple.size(); i++)
        {
            const V2 p = {simple[i].x * kUnits, top - simple[i].y * kUnits};
            if (poly.empty() || fabs(p.x - poly.back().x) > 1e-6 || fabs(p.y - poly.back().y) > 1e-6)
            {
                poly.push_back(p);
            }
        }
        if (poly.size() >= 3)
        {
            polys.push_back(poly);
        }
    }
    if (polys.empty())
    {
        return false;
    }
    std::vector<s32> depth(polys.size(), 0);
    for (size_t i = 0; i < polys.size(); i++)
    {
        const V2 probe = TestPoint(polys[i]);
        s32 d = 0;
        for (size_t j = 0; j < polys.size(); j++)
        {
            if (i != j && Inside(probe, polys[j]))
            {
                d++;
            }
        }
        depth[i] = d;
    }
    const f64 radius = kCornerArt * kUnits;
    for (size_t i = 0; i < polys.size(); i++)
    {
        std::vector<V2> poly = polys[i];
        const bool outer = depth[i] % 2 == 0;
        // TrueType: outer clockwise (area < 0 in y-up), counters counter-clockwise
        const f64 a = Area(poly);
        if ((outer && a > 0.0) || (!outer && a < 0.0))
        {
            std::reverse(poly.begin(), poly.end());
        }
        Contour contour;
        RoundContour(poly, radius, contour);
        if (contour.mPoints.size() >= 3)
        {
            contours.push_back(contour);
        }
    }
    return !contours.empty();
}

// ---------------------------------------------------------------------------------------------------------------
// Glyf encoding.

struct GlyphBox
{
    s32 xMin, yMin, xMax, yMax;
    bool mAny;
};

// Appends one glyph's glyf record (its loca entry goes on); pBox gets the glyph's bounding box.
void AppendGlyph(const std::vector<Contour>& contours, std::vector<u8>& glyf, std::vector<u32>& loca, s32* pMaxPoints,
                 s32* pMaxContours, GlyphBox* pBox)
{
    loca.push_back(static_cast<u32>(glyf.size()));
    s32 totalPoints = 0;
    s32 xMin = 0, yMin = 0, xMax = 0, yMax = 0;
    bool any = false;
    for (size_t c = 0; c < contours.size(); c++)
    {
        for (size_t i = 0; i < contours[c].mPoints.size(); i++)
        {
            const GPoint& p = contours[c].mPoints[i];
            if (!any)
            {
                xMin = xMax = p.x;
                yMin = yMax = p.y;
                any = true;
            }
            else
            {
                xMin = p.x < xMin ? p.x : xMin;
                xMax = p.x > xMax ? p.x : xMax;
                yMin = p.y < yMin ? p.y : yMin;
                yMax = p.y > yMax ? p.y : yMax;
            }
        }
    }
    pBox->xMin = xMin;
    pBox->yMin = yMin;
    pBox->xMax = xMax;
    pBox->yMax = yMax;
    pBox->mAny = any;
    if (!any)
    {
        return;
    }
    for (size_t c = 0; c < contours.size(); c++)
    {
        totalPoints += static_cast<s32>(contours[c].mPoints.size());
    }
    if (totalPoints > *pMaxPoints)
    {
        *pMaxPoints = totalPoints;
    }
    if (static_cast<s32>(contours.size()) > *pMaxContours)
    {
        *pMaxContours = static_cast<s32>(contours.size());
    }

    std::vector<u8> data;
    std::vector<u8> flags;
    std::vector<u8> xs, ys;
    auto put16 = [&data](s32 v) {
        data.push_back(static_cast<u8>((v >> 8) & 0xFF));
        data.push_back(static_cast<u8>(v & 0xFF));
    };
    put16(static_cast<s32>(contours.size()));
    put16(xMin);
    put16(yMin);
    put16(xMax);
    put16(yMax);
    s32 end = -1;
    for (size_t c = 0; c < contours.size(); c++)
    {
        end += static_cast<s32>(contours[c].mPoints.size());
        put16(end);
    }
    put16(0); // instructionLength: no hinting program
    s32 lastX = 0, lastY = 0;
    for (size_t c = 0; c < contours.size(); c++)
    {
        for (size_t i = 0; i < contours[c].mPoints.size(); i++)
        {
            const GPoint& p = contours[c].mPoints[i];
            const s32 dx = p.x - lastX;
            const s32 dy = p.y - lastY;
            lastX = p.x;
            lastY = p.y;
            u8 flag = p.on ? 0x01 : 0x00;
            if (dx == 0)
            {
                flag |= 0x10;
            }
            else if (dx >= -255 && dx <= 255)
            {
                flag |= 0x02;
                if (dx > 0)
                {
                    flag |= 0x10;
                }
                xs.push_back(static_cast<u8>(dx > 0 ? dx : -dx));
            }
            else
            {
                xs.push_back(static_cast<u8>((dx >> 8) & 0xFF));
                xs.push_back(static_cast<u8>(dx & 0xFF));
            }
            if (dy == 0)
            {
                flag |= 0x20;
            }
            else if (dy >= -255 && dy <= 255)
            {
                flag |= 0x04;
                if (dy > 0)
                {
                    flag |= 0x20;
                }
                ys.push_back(static_cast<u8>(dy > 0 ? dy : -dy));
            }
            else
            {
                ys.push_back(static_cast<u8>((dy >> 8) & 0xFF));
                ys.push_back(static_cast<u8>(dy & 0xFF));
            }
            flags.push_back(flag);
        }
    }
    data.insert(data.end(), flags.begin(), flags.end());
    data.insert(data.end(), xs.begin(), xs.end());
    data.insert(data.end(), ys.begin(), ys.end());
    while (data.size() % 4)
    {
        data.push_back(0);
    }
    glyf.insert(glyf.end(), data.begin(), data.end());
}

// ---------------------------------------------------------------------------------------------------------------
// Big-endian table writing.

struct Writer
{
    std::vector<u8> mData;

    void U8(s32 v) { mData.push_back(static_cast<u8>(v & 0xFF)); }
    void U16(s32 v)
    {
        mData.push_back(static_cast<u8>((v >> 8) & 0xFF));
        mData.push_back(static_cast<u8>(v & 0xFF));
    }
    void U32(u32 v)
    {
        mData.push_back(static_cast<u8>((v >> 24) & 0xFF));
        mData.push_back(static_cast<u8>((v >> 16) & 0xFF));
        mData.push_back(static_cast<u8>((v >> 8) & 0xFF));
        mData.push_back(static_cast<u8>(v & 0xFF));
    }
    void Tag(const char* p) { mData.insert(mData.end(), p, p + 4); }
    void Bytes(const void* p, size_t n)
    {
        const u8* b = static_cast<const u8*>(p);
        mData.insert(mData.end(), b, b + n);
    }
    void Pad4()
    {
        while (mData.size() % 4)
        {
            mData.push_back(0);
        }
    }
};

struct Table
{
    char mTag[5];
    std::vector<u8> mData;
    u32 mChecksum;
    u32 mOffset;
};

u32 Checksum(const u8* pData, size_t length)
{
    u32 sum = 0;
    for (size_t i = 0; i < length; i += 4)
    {
        u32 word = 0;
        for (size_t k = 0; k < 4; k++)
        {
            word = (word << 8) | (i + k < length ? pData[i + k] : 0);
        }
        sum += word;
    }
    return sum;
}

void Utf16Be(Writer& w, const char* pText)
{
    for (const char* p = pText; *p; p++)
    {
        w.U16(static_cast<unsigned char>(*p));
    }
}

} // namespace

bool Build(const Glyph* pGlyphs, s32 count, s32 ascent, s32 spaceWidth, const char* pName, std::vector<u8>& out)
{
    if (ascent <= 0 || ascent > 200 || count < 0 || count > 4096)
    {
        return false;
    }
    const s32 upem = ascent * kUnits;
    // The glyphs sorted by code point (gids follow the codes, which keeps the cmap's segments few).
    std::vector<Glyph> glyphs;
    glyphs.reserve(static_cast<size_t>(count) + 1);
    for (s32 i = 0; i < count; i++)
    {
        const Glyph& g = pGlyphs[i];
        if (g.mCode == 0 || g.mCode > 0xFFFF || g.mCode == 0x20 || g.mWidth <= 0 || g.mHeight <= 0 || g.mHeight > 255 || !g.mpRows)
        {
            continue;
        }
        bool ink = false;
        for (s32 y = 0; y < g.mHeight && !ink; y++)
        {
            for (s32 x = 0; x < g.mWidth; x++)
            {
                if (g.mpRows[(size_t)y * 256 + x] != 0)
                {
                    ink = true;
                    break;
                }
            }
        }
        if (ink)
        {
            glyphs.push_back(g);
        }
    }
    std::sort(glyphs.begin(), glyphs.end(), [](const Glyph& a, const Glyph& b) { return a.mCode < b.mCode; });

    // gid 0: .notdef, gid 1: space, then the glyphs in code order (a repeated code point keeps the first).
    std::vector<std::vector<Contour>> contourPool;
    std::vector<s32> entry; // per glyph: index into contourPool, or -1 for an empty glyph
    entry.reserve(glyphs.size() + 2);
    entry.push_back(-1); // .notdef
    entry.push_back(-1); // space
    std::vector<u32> codes;
    codes.push_back(0);    // .notdef, unmapped
    codes.push_back(0x20); // space
    std::vector<s32> advances;
    advances.push_back(upem / 2);
    advances.push_back(spaceWidth > 0 ? spaceWidth * kUnits : upem / 4);
    for (size_t i = 0; i < glyphs.size(); i++)
    {
        if (codes.back() == glyphs[i].mCode && codes.size() > 2)
        {
            continue; // a repeated code point
        }
        std::vector<Contour> contours;
        if (BuildGlyphContours(glyphs[i].mpRows, glyphs[i].mWidth, glyphs[i].mHeight, ascent, contours))
        {
            entry.push_back(static_cast<s32>(contourPool.size()));
            contourPool.push_back(contours);
        }
        else
        {
            entry.push_back(-1);
        }
        codes.push_back(glyphs[i].mCode);
        advances.push_back(glyphs[i].mWidth * kUnits);
    }
    const s32 numGlyphs = static_cast<s32>(entry.size());

    // glyf and loca
    std::vector<u8> glyf;
    std::vector<u32> loca;
    loca.reserve(static_cast<size_t>(numGlyphs) + 1);
    s32 maxPoints = 0, maxContours = 0;
    s32 bbox[4] = {0x7FFF, 0x7FFF, -32768, -32768};
    std::vector<GlyphBox> boxes(static_cast<size_t>(numGlyphs));
    for (s32 g = 0; g < numGlyphs; g++)
    {
        boxes[static_cast<size_t>(g)] = {0, 0, 0, false};
        if (entry[g] >= 0)
        {
            AppendGlyph(contourPool[static_cast<size_t>(entry[g])], glyf, loca, &maxPoints, &maxContours, &boxes[static_cast<size_t>(g)]);
            const GlyphBox& b = boxes[static_cast<size_t>(g)];
            if (b.mAny)
            {
                bbox[0] = b.xMin < bbox[0] ? b.xMin : bbox[0];
                bbox[1] = b.yMin < bbox[1] ? b.yMin : bbox[1];
                bbox[2] = b.xMax > bbox[2] ? b.xMax : bbox[2];
                bbox[3] = b.yMax > bbox[3] ? b.yMax : bbox[3];
            }
        }
        else
        {
            loca.push_back(static_cast<u32>(glyf.size())); // an empty glyph: no bytes, the offset is where it would start
        }
    }
    loca.push_back(static_cast<u32>(glyf.size()));

    // hmtx / hhea numbers
    s32 advanceMax = 0;
    s32 minLsb = 0x7FFF, minRsb = 0x7FFF, xMaxExtent = -32768;
    for (s32 g = 0; g < numGlyphs; g++)
    {
        const GlyphBox& b = boxes[static_cast<size_t>(g)];
        const s32 aw = advances[static_cast<size_t>(g)];
        const s32 lsb = b.mAny ? b.xMin : 0;
        const s32 width = b.mAny ? b.xMax - b.xMin : 0;
        advanceMax = aw > advanceMax ? aw : advanceMax;
        minLsb = lsb < minLsb ? lsb : minLsb;
        const s32 rsb = aw - lsb - width;
        minRsb = rsb < minRsb ? rsb : minRsb;
        xMaxExtent = lsb + width > xMaxExtent ? lsb + width : xMaxExtent;
    }
    if (bbox[0] > bbox[2])
    {
        bbox[0] = bbox[1] = bbox[2] = bbox[3] = 0;
    }

    std::vector<Table> tables;

    // head
    {
        Table t;
        strcpy(t.mTag, "head");
        Writer w;
        w.U32(0x00010000); // version
        w.U32(0x00010000); // fontRevision
        w.U32(0);          // checkSumAdjustment, patched below
        w.U32(0x5F0F3CF5); // magicNumber
        w.U16(0x0003);     // flags: baseline at y=0, lsb at x=0
        w.U16(upem);
        w.U32(0); // created
        w.U32(0);
        w.U32(0); // modified
        w.U32(0);
        w.U16(bbox[0]); // xMin
        w.U16(bbox[1]); // yMin
        w.U16(bbox[2]); // xMax
        w.U16(bbox[3]); // yMax
        w.U16(0);       // macStyle
        w.U16(8);       // lowestRecPPEM
        w.U16(2);       // fontDirectionHint
        w.U16(1);       // indexToLocFormat: long loca
        w.U16(0);       // glyphDataFormat
        t.mData = w.mData;
        tables.push_back(t);
    }

    // hhea + hmtx
    {
        Table t;
        strcpy(t.mTag, "hhea");
        Writer w;
        w.U32(0x00010000);
        w.U16(upem); // ascender
        w.U16(0);    // descender
        w.U16(0);    // lineGap
        w.U16(advanceMax);
        w.U16(minLsb);
        w.U16(minRsb);
        w.U16(xMaxExtent);
        w.U16(1); // caretSlopeRise
        w.U16(0); // caretSlopeRun
        w.U16(0); // caretOffset
        w.U16(0);
        w.U16(0);
        w.U16(0);
        w.U16(0);
        w.U16(0); // metricDataFormat
        w.U16(numGlyphs);
        t.mData = w.mData;
        tables.push_back(t);

        Table h;
        strcpy(h.mTag, "hmtx");
        Writer hw;
        for (s32 g = 0; g < numGlyphs; g++)
        {
            hw.U16(advances[static_cast<size_t>(g)]);
            hw.U16(boxes[static_cast<size_t>(g)].mAny ? boxes[static_cast<size_t>(g)].xMin : 0);
        }
        h.mData = hw.mData;
        tables.push_back(h);
    }

    // maxp
    {
        Table t;
        strcpy(t.mTag, "maxp");
        Writer w;
        w.U32(0x00010000);
        w.U16(numGlyphs);
        w.U16(maxPoints);
        w.U16(maxContours);
        w.U16(0); // maxCompositePoints
        w.U16(0); // maxCompositeContours
        w.U16(2); // maxZones
        w.U16(0);
        w.U16(0);
        w.U16(0);
        w.U16(0);
        w.U16(0);
        w.U16(0);
        w.U16(0);
        w.U16(0);
        t.mData = w.mData;
        tables.push_back(t);
    }

    // OS/2 (version 0)
    {
        Table t;
        strcpy(t.mTag, "OS/2");
        Writer w;
        s32 sumAdvance = 0;
        for (s32 g = 0; g < numGlyphs; g++)
        {
            sumAdvance += advances[static_cast<size_t>(g)];
        }
        const s32 xAvg = numGlyphs > 0 ? sumAdvance / numGlyphs : upem;
        w.U16(0);          // version
        w.U16(xAvg > 0xFFFF ? 0xFFFF : xAvg); // xAvgCharWidth
        w.U16(400);        // usWeightClass
        w.U16(5);          // usWidthClass
        w.U16(0);          // fsType
        w.U16(upem * 65 / 100); // ySubscriptXSize
        w.U16(upem * 60 / 100); // ySubscriptYSize
        w.U16(0);               // ySubscriptXOffset
        w.U16(upem * 8 / 100);  // ySubscriptYOffset
        w.U16(upem * 65 / 100); // ySuperscriptXSize
        w.U16(upem * 60 / 100); // ySuperscriptYSize
        w.U16(0);
        w.U16(upem * 35 / 100); // ySuperscriptYOffset
        w.U16(upem * 5 / 100);  // yStrikeoutSize
        w.U16(upem * 26 / 100); // yStrikeoutPosition
        w.U16(0);               // sFamilyClass
        for (s32 i = 0; i < 10; i++)
        {
            w.U8(0); // panose
        }
        w.U32(0x00000003); // ulUnicodeRange1: Basic Latin, Latin-1 Supplement
        w.U32(0x10000000); // ulUnicodeRange2: Private Use Area (run-time built letters)
        w.U32(0);
        w.U32(0);
        w.Tag("GTA2"); // achVendID
        w.U16(0x40);   // fsSelection: REGULAR
        u32 first = codes.size() > 2 ? codes[2] : 0x20;
        u32 last = codes.size() > 2 ? codes[codes.size() - 1] : 0x20;
        w.U16(first > 0xFFFF ? 0xFFFF : first);
        w.U16(last > 0xFFFF ? 0xFFFF : last);
        w.U16(upem); // sTypoAscender
        w.U16(0);    // sTypoDescender
        w.U16(0);    // sTypoLineGap
        w.U16(upem); // usWinAscent
        w.U16(0);    // usWinDescent
        t.mData = w.mData;
        tables.push_back(t);
    }

    // post (version 3, no glyph names)
    {
        Table t;
        strcpy(t.mTag, "post");
        Writer w;
        w.U32(0x00030000);
        w.U32(0);
        w.U16(0xFE70); // underlinePosition
        w.U16(0x0032); // underlineThickness
        w.U32(0);      // isFixedPitch
        w.U32(0);
        w.U32(0);
        w.U32(0);
        w.U32(0);
        t.mData = w.mData;
        tables.push_back(t);
    }

    // cmap format 4
    {
        struct Seg
        {
            u32 start, end;
            s32 delta;
        };
        std::vector<Seg> segs;
        for (u32 g = 1; g < codes.size(); g++)
        {
            const s32 delta = static_cast<s32>(g) - static_cast<s32>(codes[g]);
            if (!segs.empty() && segs.back().end + 1 == codes[g] && segs.back().delta == delta)
            {
                segs.back().end = codes[g];
            }
            else
            {
                segs.push_back({codes[g], codes[g], delta});
            }
        }
        segs.push_back({0xFFFF, 0xFFFF, 1});
        const s32 segCount = static_cast<s32>(segs.size());
        s32 entrySelector = 0;
        while ((1 << (entrySelector + 1)) <= segCount)
        {
            entrySelector++;
        }
        const s32 searchRange = (1 << entrySelector) * 2;
        const s32 rangeShift = segCount * 2 - searchRange;
        Writer sub;
        sub.U16(4);
        sub.U16(16 + 8 * segCount);
        sub.U16(0); // language
        sub.U16(segCount * 2);
        sub.U16(searchRange);
        sub.U16(entrySelector);
        sub.U16(rangeShift);
        for (s32 i = 0; i < segCount; i++)
        {
            sub.U16(static_cast<s32>(segs[i].end));
        }
        sub.U16(0); // reservedPad
        for (s32 i = 0; i < segCount; i++)
        {
            sub.U16(static_cast<s32>(segs[i].start));
        }
        for (s32 i = 0; i < segCount; i++)
        {
            sub.U16(segs[i].delta & 0xFFFF);
        }
        for (s32 i = 0; i < segCount; i++)
        {
            sub.U16(0); // idRangeOffset
        }
        Table t;
        strcpy(t.mTag, "cmap");
        Writer w;
        w.U16(0); // version
        w.U16(2); // numTables
        w.U16(0); // platform 0 (Unicode), encoding 3 (BMP)
        w.U16(3);
        w.U32(20);
        w.U16(3); // platform 3 (Windows), encoding 1 (BMP)
        w.U16(1);
        w.U32(20);
        w.mData.insert(w.mData.end(), sub.mData.begin(), sub.mData.end());
        t.mData = w.mData;
        tables.push_back(t);
    }

    // name (family, subfamily, full, PostScript)
    {
        const char* names[4] = {pName ? pName : "GTA2 font", "Regular", pName ? pName : "GTA2 font", "GTA2Font-Regular"};
        std::vector<u8> strings;
        struct Rec
        {
            s32 id;
            s32 length;
            s32 offset;
        };
        std::vector<Rec> recs;
        for (s32 i = 0; i < 4; i++)
        {
            const s32 id = i == 0 ? 1 : (i == 1 ? 2 : (i == 2 ? 4 : 6));
            Writer sw;
            Utf16Be(sw, names[i]);
            Rec r = {id, static_cast<s32>(sw.mData.size()), static_cast<s32>(strings.size())};
            recs.push_back(r);
            strings.insert(strings.end(), sw.mData.begin(), sw.mData.end());
        }
        Writer w;
        w.U16(0); // format
        w.U16(static_cast<s32>(recs.size()));
        w.U16(6 + 12 * static_cast<s32>(recs.size())); // stringOffset
        for (size_t i = 0; i < recs.size(); i++)
        {
            w.U16(3);    // platformID: Windows
            w.U16(1);    // encodingID: Unicode BMP
            w.U16(0x409); // languageID: English (US)
            w.U16(recs[i].id);
            w.U16(recs[i].length);
            w.U16(recs[i].offset);
        }
        w.mData.insert(w.mData.end(), strings.begin(), strings.end());
        Table t;
        strcpy(t.mTag, "name");
        t.mData = w.mData;
        tables.push_back(t);
    }

    // glyf, loca
    {
        Table t;
        strcpy(t.mTag, "glyf");
        t.mData = glyf;
        tables.push_back(t);
        Table l;
        strcpy(l.mTag, "loca");
        Writer w;
        for (size_t i = 0; i < loca.size(); i++)
        {
            w.U32(loca[i]);
        }
        l.mData = w.mData;
        tables.push_back(l);
    }

    std::sort(tables.begin(), tables.end(), [](const Table& a, const Table& b) { return strcmp(a.mTag, b.mTag) < 0; });
    const s32 numTables = static_cast<s32>(tables.size());
    s32 headerSelector = 0;
    while ((1 << (headerSelector + 1)) <= numTables)
    {
        headerSelector++;
    }
    const s32 headerRange = (1 << headerSelector) * 16;
    u32 offset = 12 + 16 * numTables;
    for (s32 i = 0; i < numTables; i++)
    {
        tables[static_cast<size_t>(i)].mChecksum = Checksum(&tables[static_cast<size_t>(i)].mData[0], tables[static_cast<size_t>(i)].mData.size());
        tables[static_cast<size_t>(i)].mOffset = offset;
        offset += static_cast<u32>((tables[static_cast<size_t>(i)].mData.size() + 3) & ~3u);
    }
    Writer font;
    font.U32(0x00010000);
    font.U16(numTables);
    font.U16(headerRange);
    font.U16(headerSelector);
    font.U16(numTables * 16 - headerRange);
    for (s32 i = 0; i < numTables; i++)
    {
        font.Tag(tables[static_cast<size_t>(i)].mTag);
        font.U32(tables[static_cast<size_t>(i)].mChecksum);
        font.U32(tables[static_cast<size_t>(i)].mOffset);
        font.U32(static_cast<u32>(tables[static_cast<size_t>(i)].mData.size()));
    }
    u32 headOffset = 0;
    for (s32 i = 0; i < numTables; i++)
    {
        if (strcmp(tables[static_cast<size_t>(i)].mTag, "head") == 0)
        {
            headOffset = tables[static_cast<size_t>(i)].mOffset;
        }
        font.mData.insert(font.mData.end(), tables[static_cast<size_t>(i)].mData.begin(), tables[static_cast<size_t>(i)].mData.end());
        font.Pad4();
    }
    const u32 total = Checksum(&font.mData[0], font.mData.size());
    const u32 adjustment = 0xB1B0AFBAu - total;
    font.mData[headOffset + 8] = static_cast<u8>((adjustment >> 24) & 0xFF);
    font.mData[headOffset + 9] = static_cast<u8>((adjustment >> 16) & 0xFF);
    font.mData[headOffset + 10] = static_cast<u8>((adjustment >> 8) & 0xFF);
    font.mData[headOffset + 11] = static_cast<u8>(adjustment & 0xFF);
    out.swap(font.mData);
    return true;
}
} // namespace PortFontFace
