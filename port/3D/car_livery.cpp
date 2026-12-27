// Runtime car livery library: scans a top-down vehicle sprite and turns it into a posterised lacquer plan plus
// the flat ink colours of its detachable details, for the 3D car models.
//
// Turn 970 — the library is a quantiser, not a filter. A GTA2 car sprite is a 40-70 px top-down drawing: a few
// flat inks (the body paint with its shade ramp, a second paint for a two-tone car, white, grey, black, the lamp
// colours) plus the artist's smooth shading (gloss streaks, soft shadows, anti-aliased edges). The old approach
// classified every pixel and folded the noise away rule by rule; this one quantises the sprite into a handful of
// colour families, calls the solid chromatic ones lacquer segments, and paints everything else with the family's
// own flat colour. A detail is drawn only where its ink is thick enough to be a shape (a 3x3 cross of the same
// ink) — a streak, a seam, a glint, an anti-aliased edge has no such core and vanishes into the lacquer. The
// result is a small number of flat colours with hard edges: the sheet's plan tile reads it pixel by pixel, so the
// body is one even lacquer and the details (checkers, stripes, lamps, emblems) are flat-coloured shapes.
#include "car_livery.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace PortCarLivery
{
namespace
{
inline unsigned int ByteOf(unsigned int colour, int channel)
{
    return (colour >> (channel * 8)) & 255u;
}

inline bool IsOpaque(unsigned int colour)
{
    return ((colour >> 24) & 255u) >= 102u;
}

inline float Channel01(unsigned int colour, int channel)
{
    return static_cast<float>(ByteOf(colour, channel)) * (1.0f / 255.0f);
}

inline float Luma(float r, float g, float b)
{
    return 0.299f * r + 0.587f * g + 0.114f * b;
}

inline int ClampI(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

inline unsigned int PackFlat(float r, float g, float b)
{
    const int ri = static_cast<int>(std::min(255.0f, std::max(0.0f, r * 255.0f)) + 0.5f);
    const int gi = static_cast<int>(std::min(255.0f, std::max(0.0f, g * 255.0f)) + 0.5f);
    const int bi = static_cast<int>(std::min(255.0f, std::max(0.0f, b * 255.0f)) + 0.5f);
    return 0xFF000000u | (static_cast<unsigned int>(bi) << 16) | (static_cast<unsigned int>(gi) << 8) |
           static_cast<unsigned int>(ri);
}

// A colour in the quantiser's space: luminance, the HSV saturation as a chroma vector (cx, cy) = sat * (cos hue,
// sin hue), the saturation itself and the plain RGB (for the family's flat colour).
struct Ink
{
    float mR = 0.0f, mG = 0.0f, mB = 0.0f;
    float mLum = 0.0f;
    float mCx = 0.0f, mCy = 0.0f;
    float mSat = 0.0f;
};

Ink MakeInk(float r, float g, float b)
{
    Ink ink;
    ink.mR = r;
    ink.mG = g;
    ink.mB = b;
    ink.mLum = Luma(r, g, b);
    const float hi = std::max(r, std::max(g, b));
    const float lo = std::min(r, std::min(g, b));
    const float d = hi - lo;
    const float sat = hi > 1e-4f ? d / hi : 0.0f;
    float hue = 0.0f;
    if (d > 1e-5f)
    {
        if (hi == r)
        {
            hue = (g - b) / d;
        }
        else if (hi == g)
        {
            hue = 2.0f + (b - r) / d;
        }
        else
        {
            hue = 4.0f + (r - g) / d;
        }
        hue *= 1.0471975512f;
        if (hue < 0.0f)
        {
            hue += 6.283185307f;
        }
    }
    ink.mSat = sat;
    ink.mCx = sat * std::cos(hue);
    ink.mCy = sat * std::sin(hue);
    return ink;
}

// Distance between two inks for the quantiser: the chroma vector difference plus, weighted, the luminance
// difference. A shade ramp of one paint (the body's dark and lit steps) differs only in luminance, and that
// weighs little on a chromatic ink; two neutrals (white against grey against black) carry no chroma and so are
// told apart by luminance.
float InkDistance(const Ink& a, const Ink& b)
{
    const float dcx = a.mCx - b.mCx;
    const float dcy = a.mCy - b.mCy;
    const float dl = a.mLum - b.mLum;
    const float neutral = std::min(a.mSat, b.mSat) < 0.22f ? 1.0f : 0.22f;
    return std::sqrt(dcx * dcx + dcy * dcy) + 1.05f * neutral * std::fabs(dl);
}

void HsvToRgb(float h, float s, float v, float out[3])
{
    const float hh = h * 0.9549296586f;
    const float sector = std::floor(hh);
    const float f = hh - sector;
    const float p = v * (1.0f - s);
    const float q = v * (1.0f - s * f);
    const float t = v * (1.0f - s * (1.0f - f));
    switch (static_cast<int>(sector) % 6)
    {
    case 0: out[0] = v; out[1] = t; out[2] = p; break;
    case 1: out[0] = q; out[1] = v; out[2] = p; break;
    case 2: out[0] = p; out[1] = v; out[2] = t; break;
    case 3: out[0] = p; out[1] = q; out[2] = v; break;
    case 4: out[0] = t; out[1] = p; out[2] = v; break;
    default: out[0] = v; out[1] = p; out[2] = q; break;
    }
}

int MaterialIdOf(unsigned int classTexel)
{
    // B = material class * 36 (models3d_draw.cpp: the class map packs glass R, paint G, class B).
    const int raw = static_cast<int>(ByteOf(classTexel, 2));
    const int id = (raw + 18) / 36;
    return id < 0 ? 0 : (id > 7 ? 7 : id);
}

// The lacquer colour of a set of sprite pixels: circular mean hue, mean saturation and value of the pixels
// between the 25th and 85th luminance percentile, weighted by saturation^2 + 0.01 (the paint's own shade ramp
// averages to its mid colour; a near-neutral pixel carries no hue and barely weighs).
void LacquerColour(const std::vector<size_t>& members, const unsigned int* pixels, float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    if (members.empty())
    {
        return;
    }
    std::vector<float> lums;
    lums.reserve(members.size());
    for (size_t i = 0; i < members.size(); i++)
    {
        const unsigned int p = pixels[members[i]];
        lums.push_back(Luma(Channel01(p, 0), Channel01(p, 1), Channel01(p, 2)));
    }
    std::vector<float> sorted = lums;
    std::sort(sorted.begin(), sorted.end());
    const float lo = sorted[sorted.size() * 25 / 100];
    const float hi = sorted[sorted.size() * 85 / 100];
    float hueX = 0.0f, hueY = 0.0f, satSum = 0.0f, valSum = 0.0f, wSum = 0.0f;
    for (int pass = 0; pass < 2 && wSum <= 0.0f; pass++)
    {
        for (size_t i = 0; i < members.size(); i++)
        {
            const unsigned int p = pixels[members[i]];
            if (pass == 0 && (lums[i] < lo || lums[i] > hi))
            {
                continue;
            }
            const float r = Channel01(p, 0), g = Channel01(p, 1), b = Channel01(p, 2);
            const float mx = std::max(r, std::max(g, b));
            const float mn = std::min(r, std::min(g, b));
            const float sat = mx > 1e-4f ? (mx - mn) / mx : 0.0f;
            float hue = std::atan2(0.0f, 1.0f);
            {
                const float d = mx - mn;
                if (d > 1e-5f)
                {
                    float h;
                    if (mx == r)
                    {
                        h = (g - b) / d;
                    }
                    else if (mx == g)
                    {
                        h = 2.0f + (b - r) / d;
                    }
                    else
                    {
                        h = 4.0f + (r - g) / d;
                    }
                    hue = h * 1.0471975512f;
                    if (hue < 0.0f)
                    {
                        hue += 6.283185307f;
                    }
                }
            }
            const float wgt = sat * sat + 0.01f;
            hueX += std::cos(hue) * wgt;
            hueY += std::sin(hue) * wgt;
            satSum += sat * wgt;
            valSum += mx * wgt;
            wSum += wgt;
        }
    }
    if (wSum <= 0.0f)
    {
        return;
    }
    float hue = std::atan2(hueY, hueX);
    if (hue < 0.0f)
    {
        hue += 6.283185307f;
    }
    HsvToRgb(hue, satSum / wSum, valSum / wSum, out);
}

float BilinearWeight(const std::vector<unsigned char>& map, int w, int h, float x, float y)
{
    if (map.empty() || w <= 0 || h <= 0)
    {
        return 0.0f;
    }
    const float gx = x - 0.5f;
    const float gy = y - 0.5f;
    const int ix = static_cast<int>(std::floor(gx));
    const int iy = static_cast<int>(std::floor(gy));
    const float tx = std::min(1.0f, std::max(0.0f, gx - static_cast<float>(ix)));
    const float ty = std::min(1.0f, std::max(0.0f, gy - static_cast<float>(iy)));
    const int xs[2] = {std::min(std::max(ix, 0), w - 1), std::min(std::max(ix + 1, 0), w - 1)};
    const int ys[2] = {std::min(std::max(iy, 0), h - 1), std::min(std::max(iy + 1, 0), h - 1)};
    const float ws[4] = {(1.0f - tx) * (1.0f - ty), tx * (1.0f - ty), (1.0f - tx) * ty, tx * ty};
    float acc = 0.0f;
    for (int k = 0; k < 4; k++)
    {
        const size_t at = static_cast<size_t>(ys[k >> 1]) * static_cast<size_t>(w) +
                          static_cast<size_t>(xs[k & 1]);
        acc += static_cast<float>(map[at]) * (1.0f / 255.0f) * ws[k];
    }
    return acc;
}
} // namespace

bool Usable(const Analysis& analysis)
{
    return analysis.mCount > 0 && analysis.mWidth > 0 && analysis.mHeight > 0 &&
           analysis.mLabel.size() == static_cast<size_t>(analysis.mWidth) * static_cast<size_t>(analysis.mHeight);
}

bool SegmentColour(const Analysis& analysis, int id, float out[3])
{
    if (id < 0 || id >= analysis.mCount)
    {
        return false;
    }
    out[0] = analysis.mSegments[id].mColour[0];
    out[1] = analysis.mSegments[id].mColour[1];
    out[2] = analysis.mSegments[id].mColour[2];
    return true;
}

int DominantSegmentIn(const Analysis& analysis, int x0, int y0, int x1, int y1)
{
    if (!Usable(analysis))
    {
        return -1;
    }
    x0 = ClampI(x0, 0, analysis.mWidth - 1);
    x1 = ClampI(x1, 0, analysis.mWidth - 1);
    y0 = ClampI(y0, 0, analysis.mHeight - 1);
    y1 = ClampI(y1, 0, analysis.mHeight - 1);
    if (x1 < x0 || y1 < y0)
    {
        return -1;
    }
    int counts[kMaxSegments] = {0, 0, 0, 0};
    for (int y = y0; y <= y1; y++)
    {
        for (int x = x0; x <= x1; x++)
        {
            const unsigned char label =
                analysis.mLabel[static_cast<size_t>(y) * static_cast<size_t>(analysis.mWidth) + static_cast<size_t>(x)];
            if (label < analysis.mCount)
            {
                counts[label]++;
            }
        }
    }
    int best = -1;
    int bestCount = 0;
    for (int i = 0; i < analysis.mCount; i++)
    {
        if (counts[i] > bestCount)
        {
            bestCount = counts[i];
            best = i;
        }
    }
    return best;
}

bool ColourAt(const Analysis& analysis, float x, float y, const float fallback[3], float out[3])
{
    if (!Usable(analysis))
    {
        if (fallback)
        {
            out[0] = fallback[0];
            out[1] = fallback[1];
            out[2] = fallback[2];
        }
        return false;
    }
    const float gx = x - 0.5f;
    const float gy = y - 0.5f;
    const int ix = static_cast<int>(std::floor(gx));
    const int iy = static_cast<int>(std::floor(gy));
    const float tx = std::min(1.0f, std::max(0.0f, gx - static_cast<float>(ix)));
    const float ty = std::min(1.0f, std::max(0.0f, gy - static_cast<float>(iy)));
    const int xs[2] = {ClampI(ix, 0, analysis.mWidth - 1), ClampI(ix + 1, 0, analysis.mWidth - 1)};
    const int ys[2] = {ClampI(iy, 0, analysis.mHeight - 1), ClampI(iy + 1, 0, analysis.mHeight - 1)};
    const float ws[4] = {(1.0f - tx) * (1.0f - ty), tx * (1.0f - ty), (1.0f - tx) * ty, tx * ty};
    int labelOf[4] = {-1, -1, -1, -1};
    float acc[3] = {0.0f, 0.0f, 0.0f};
    float total = 0.0f;
    for (int k = 0; k < 4; k++)
    {
        const size_t at = static_cast<size_t>(ys[k >> 1]) * static_cast<size_t>(analysis.mWidth) +
                          static_cast<size_t>(xs[k & 1]);
        unsigned char label = analysis.mLabel[at];
        if (label >= analysis.mCount && !analysis.mFillLabel.empty())
        {
            label = analysis.mFillLabel[at];
        }
        if (label >= analysis.mCount || ws[k] <= 0.0f)
        {
            continue;
        }
        labelOf[k] = static_cast<int>(label);
        acc[0] += analysis.mSegments[label].mColour[0] * ws[k];
        acc[1] += analysis.mSegments[label].mColour[1] * ws[k];
        acc[2] += analysis.mSegments[label].mColour[2] * ws[k];
        total += ws[k];
    }
    if (total > 1e-4f)
    {
        out[0] = acc[0] / total;
        out[1] = acc[1] / total;
        out[2] = acc[2] / total;
        return true;
    }
    if (fallback)
    {
        out[0] = fallback[0];
        out[1] = fallback[1];
        out[2] = fallback[2];
    }
    return false;
}

bool IsLiveryColour(const Analysis& analysis, float r, float g, float b)
{
    if (!Usable(analysis))
    {
        return false;
    }
    const Ink ink = MakeInk(r, g, b);
    for (int seg = 0; seg < analysis.mCount; seg++)
    {
        const Segment& colour = analysis.mSegments[seg];
        const Ink centre = MakeInk(colour.mRaw[0], colour.mRaw[1], colour.mRaw[2]);
        if (InkDistance(ink, centre) < 0.35f)
        {
            return true;
        }
    }
    return false;
}

float PaintWeightAt(const Analysis& analysis, float x, float y)
{
    if (!Usable(analysis))
    {
        return 0.0f;
    }
    return BilinearWeight(analysis.mPaint, analysis.mWidth, analysis.mHeight, x, y);
}

float DetailWeightAt(const Analysis& analysis, float x, float y)
{
    if (!Usable(analysis))
    {
        return 0.0f;
    }
    return BilinearWeight(analysis.mDetail, analysis.mWidth, analysis.mHeight, x, y);
}

bool Analyze(const unsigned int* pixels, int w, int h, const Options& options, Analysis* pOut)
{
    if (!pOut)
    {
        return false;
    }
    *pOut = Analysis();
    if (!pixels || w <= 0 || h <= 0)
    {
        return false;
    }
    Analysis& out = *pOut;
    out.mWidth = w;
    out.mHeight = h;
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    out.mLabel.assign(count, 255);
    out.mPaint.assign(count, 0);
    out.mDetail.assign(count, 0);
    out.mFillLabel.assign(count, 255);
    out.mFlat.assign(count, 0u);

    // ---- 1. The silhouette: bounds and opaque area (the outline ring is not a detail: it has no ink core).
    int bx0 = w, by0 = h, bx1 = -1, by1 = -1;
    int opaqueCount = 0;
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!IsOpaque(pixels[at]))
            {
                continue;
            }
            opaqueCount++;
            if (x < bx0) bx0 = x;
            if (x > bx1) bx1 = x;
            if (y < by0) by0 = y;
            if (y > by1) by1 = y;
        }
    }
    if (opaqueCount < 32 || bx1 < bx0 || by1 < by0)
    {
        return true;
    }
    const int bodyW = bx1 - bx0 + 1;
    const int bodyH = by1 - by0 + 1;
    const int band = options.mRimColumns > 0 ? options.mRimColumns : std::max(2, bodyW / 8);

    // ---- 2. The sprite's inks: its unique colours (a palette of a few hundred entries at most).
    std::vector<unsigned int> keys;
    keys.reserve(count);
    for (size_t at = 0; at < count; at++)
    {
        if (IsOpaque(pixels[at]))
        {
            keys.push_back(pixels[at] & 0x00FFFFFFu);
        }
    }
    std::sort(keys.begin(), keys.end());
    struct ColourEntry
    {
        unsigned int mRgb;
        int mCount;
        Ink mInk;
    };
    std::vector<ColourEntry> cols;
    cols.reserve(256);
    for (size_t i = 0; i < keys.size();)
    {
        size_t j = i;
        while (j < keys.size() && keys[j] == keys[i])
        {
            j++;
        }
        ColourEntry e;
        e.mRgb = keys[i];
        e.mCount = static_cast<int>(j - i);
        e.mInk = MakeInk(Channel01(keys[i], 0), Channel01(keys[i], 1), Channel01(keys[i], 2));
        cols.push_back(e);
        i = j;
    }

    // ---- 3. k-means over the unique colours (count-weighted), K = 10, deterministic quantile seeding.
    const int kMaxClusters = 10;
    int k = static_cast<int>(cols.size());
    if (k > kMaxClusters)
    {
        k = kMaxClusters;
    }
    std::vector<int> order(cols.size());
    for (size_t i = 0; i < order.size(); i++)
    {
        order[i] = static_cast<int>(i);
    }
    std::sort(order.begin(), order.end(),
              [&cols](int a, int b) { return cols[static_cast<size_t>(a)].mInk.mLum < cols[static_cast<size_t>(b)].mInk.mLum; });
    std::vector<Ink> centres;
    {
        int cum = 0;
        size_t cursor = 0;
        for (int c = 0; c < k; c++)
        {
            const int target = ((2 * c + 1) * opaqueCount) / (2 * k);
            while (cursor + 1 < order.size() && cum + cols[static_cast<size_t>(order[cursor])].mCount < target)
            {
                cum += cols[static_cast<size_t>(order[cursor])].mCount;
                cursor++;
            }
            centres.push_back(cols[static_cast<size_t>(order[cursor])].mInk);
        }
    }
    std::vector<int> assign(cols.size(), 0);
    for (int iteration = 0; iteration < 24; iteration++)
    {
        for (size_t i = 0; i < cols.size(); i++)
        {
            int best = 0;
            float bestDist = 1e9f;
            for (int c = 0; c < k; c++)
            {
                const float d = InkDistance(cols[i].mInk, centres[static_cast<size_t>(c)]);
                if (d < bestDist)
                {
                    bestDist = d;
                    best = c;
                }
            }
            assign[i] = best;
        }
        std::vector<double> sumLum(k, 0.0), sumCx(k, 0.0), sumCy(k, 0.0), sumW(k, 0.0);
        for (size_t i = 0; i < cols.size(); i++)
        {
            const int c = assign[i];
            const double wgt = static_cast<double>(cols[i].mCount);
            sumLum[static_cast<size_t>(c)] += cols[i].mInk.mLum * wgt;
            sumCx[static_cast<size_t>(c)] += cols[i].mInk.mCx * wgt;
            sumCy[static_cast<size_t>(c)] += cols[i].mInk.mCy * wgt;
            sumW[static_cast<size_t>(c)] += wgt;
        }
        for (int c = 0; c < k; c++)
        {
            if (sumW[static_cast<size_t>(c)] <= 0.0)
            {
                continue;
            }
            Ink& centre = centres[static_cast<size_t>(c)];
            centre.mLum = static_cast<float>(sumLum[static_cast<size_t>(c)] / sumW[static_cast<size_t>(c)]);
            centre.mCx = static_cast<float>(sumCx[static_cast<size_t>(c)] / sumW[static_cast<size_t>(c)]);
            centre.mCy = static_cast<float>(sumCy[static_cast<size_t>(c)] / sumW[static_cast<size_t>(c)]);
            centre.mSat = std::sqrt(centre.mCx * centre.mCx + centre.mCy * centre.mCy);
        }
    }

    // ---- 4. Colour families: clusters of one paint hue are one ink (the body's shade ramp), whatever their
    // lightness. Neutrals never merge here — white, grey and black are three inks.
    int parent[64];
    for (int i = 0; i < k; i++)
    {
        parent[i] = i;
    }
    for (int i = 0; i < k; i++)
    {
        for (int j = i + 1; j < k; j++)
        {
            const Ink& a = centres[static_cast<size_t>(i)];
            const Ink& b = centres[static_cast<size_t>(j)];
            if (a.mSat < 0.25f || b.mSat < 0.25f)
            {
                continue;
            }
            float dh = std::fabs(std::atan2(a.mCy, a.mCx) - std::atan2(b.mCy, b.mCx));
            if (dh > 3.14159265f)
            {
                dh = 6.283185307f - dh;
            }
            const float ratio = a.mSat / b.mSat;
            if (dh < 0.28f && ratio > 0.5f && ratio < 2.0f)
            {
                int ra = i, rb = j;
                while (parent[ra] != ra) ra = parent[ra];
                while (parent[rb] != rb) rb = parent[rb];
                if (ra != rb)
                {
                    parent[rb] = ra;
                }
            }
        }
    }
    struct Family
    {
        std::vector<int> mMembers;
        int mCount = 0;
        float mShare = 0.0f;
        float mSat = 0.0f;
        float mR = 0.0f, mG = 0.0f, mB = 0.0f;
        float mGlassRatio = 0.0f;
        float mFixedRatio = 0.0f;
    };
    std::vector<Family> families;
    std::vector<int> clusterFamily(static_cast<size_t>(k), 0);
    {
        std::vector<int> rootFamily(static_cast<size_t>(k), -1);
        for (int c = 0; c < k; c++)
        {
            int r = c;
            while (parent[r] != r) r = parent[r];
            if (rootFamily[static_cast<size_t>(r)] < 0)
            {
                rootFamily[static_cast<size_t>(r)] = static_cast<int>(families.size());
                families.push_back(Family());
            }
            families[static_cast<size_t>(rootFamily[static_cast<size_t>(r)])].mMembers.push_back(c);
        }
        std::vector<double> sumR(families.size(), 0.0), sumG(families.size(), 0.0), sumB(families.size(), 0.0);
        std::vector<double> sumCx(families.size(), 0.0), sumCy(families.size(), 0.0), sumW(families.size(), 0.0);
        for (size_t i = 0; i < cols.size(); i++)
        {
            int r = assign[i];
            while (parent[r] != r) r = parent[r];
            const int fi = rootFamily[static_cast<size_t>(r)];
            const double wgt = static_cast<double>(cols[i].mCount);
            sumR[static_cast<size_t>(fi)] += cols[i].mInk.mR * wgt;
            sumG[static_cast<size_t>(fi)] += cols[i].mInk.mG * wgt;
            sumB[static_cast<size_t>(fi)] += cols[i].mInk.mB * wgt;
            sumCx[static_cast<size_t>(fi)] += cols[i].mInk.mCx * wgt;
            sumCy[static_cast<size_t>(fi)] += cols[i].mInk.mCy * wgt;
            sumW[static_cast<size_t>(fi)] += wgt;
            families[static_cast<size_t>(fi)].mCount += cols[i].mCount;
        }
        for (size_t fi = 0; fi < families.size(); fi++)
        {
            Family& f = families[fi];
            if (sumW[fi] <= 0.0)
            {
                continue;
            }
            f.mR = static_cast<float>(sumR[fi] / sumW[fi]);
            f.mG = static_cast<float>(sumG[fi] / sumW[fi]);
            f.mB = static_cast<float>(sumB[fi] / sumW[fi]);
            const float cx = static_cast<float>(sumCx[fi] / sumW[fi]);
            const float cy = static_cast<float>(sumCy[fi] / sumW[fi]);
            f.mSat = std::sqrt(cx * cx + cy * cy);
            f.mShare = static_cast<float>(f.mCount) / static_cast<float>(opaqueCount);
        }
        // Sort the families by share (the largest is the body's lacquer) and remember where each cluster went.
        std::vector<int> order2(families.size());
        for (size_t i = 0; i < order2.size(); i++)
        {
            order2[i] = static_cast<int>(i);
        }
        std::sort(order2.begin(), order2.end(),
                  [&families](int a, int b) { return families[static_cast<size_t>(a)].mShare > families[static_cast<size_t>(b)].mShare; });
        std::vector<Family> sorted;
        sorted.reserve(families.size());
        for (size_t i = 0; i < order2.size(); i++)
        {
            sorted.push_back(families[static_cast<size_t>(order2[i])]);
        }
        families.swap(sorted);
        for (int c = 0; c < k; c++)
        {
            int r = c;
            while (parent[r] != r) r = parent[r];
            const int oldFamily = rootFamily[static_cast<size_t>(r)];
            for (size_t i = 0; i < order2.size(); i++)
            {
                if (order2[i] == oldFamily)
                {
                    clusterFamily[static_cast<size_t>(c)] = static_cast<int>(i);
                    break;
                }
            }
        }
    }
    std::vector<int> colourFamily(cols.size(), 0);
    for (size_t i = 0; i < cols.size(); i++)
    {
        colourFamily[i] = clusterFamily[static_cast<size_t>(assign[i])];
    }
    std::vector<int> famAt(count, -1);
    {
        // Colour → family lookup by binary search over the sorted unique colours.
        for (size_t at = 0; at < count; at++)
        {
            if (!IsOpaque(pixels[at]))
            {
                continue;
            }
            const unsigned int rgb = pixels[at] & 0x00FFFFFFu;
            size_t lo = 0, hi = cols.size();
            while (lo + 1 < hi)
            {
                const size_t mid = (lo + hi) / 2;
                if (cols[mid].mRgb <= rgb)
                {
                    lo = mid;
                }
                else
                {
                    hi = mid;
                }
            }
            famAt[at] = colourFamily[lo];
        }
    }



    // ---- 5. The class map's glass reading and the shared (never-recoloured) part:
    //   * glass: a pixel the material model calls glass (or glass-heavy) that is a low-saturation grey/blue.
    //   * fixed: Options::mFixedMask (turn 960) — the car's part that keeps its colour in every livery variant.
    const auto isGlassPixel = [&](size_t at) -> bool {
        if (!options.mClassMap)
        {
            return false;
        }
        const unsigned int cls = options.mClassMap[at];
        const int mat = MaterialIdOf(cls);
        const float glassW = static_cast<float>(ByteOf(cls, 0)) * (1.0f / 255.0f);
        if (!(mat == 1 || glassW > 0.5f))
        {
            return false;
        }
        const float r = Channel01(pixels[at], 0), g = Channel01(pixels[at], 1), b = Channel01(pixels[at], 2);
        const float hi = std::max(r, std::max(g, b));
        const float lo = std::min(r, std::min(g, b));
        return (hi > 1e-4f ? (hi - lo) / hi : 0.0f) <= 0.40f;
    };
    const auto isFixedPixel = [&](size_t at) -> bool {
        return options.mFixedMask != nullptr && options.mFixedMask[at] != 0;
    };
    const auto isLampPixel = [&](size_t at) -> bool {
        if (!options.mClassMap)
        {
            return false;
        }
        const int mat = MaterialIdOf(options.mClassMap[at]);
        return mat == 5 || mat == 6 || mat == 7;
    };
    {
        std::vector<int> glassCount(families.size(), 0);
        std::vector<int> fixedCount(families.size(), 0);
        for (size_t at = 0; at < count; at++)
        {
            if (famAt[at] < 0)
            {
                continue;
            }
            if (isGlassPixel(at))
            {
                glassCount[static_cast<size_t>(famAt[at])]++;
            }
            if (isFixedPixel(at))
            {
                fixedCount[static_cast<size_t>(famAt[at])]++;
            }
        }
        for (size_t fi = 0; fi < families.size(); fi++)
        {
            const int n = std::max(1, families[fi].mCount);
            families[fi].mGlassRatio = static_cast<float>(glassCount[fi]) / static_cast<float>(n);
            families[fi].mFixedRatio = static_cast<float>(fixedCount[fi]) / static_cast<float>(n);
        }
    }

    // ---- 6. Segments (lacquer) against feature families (inks).
    // The largest family is the body's lacquer. A second lacquer colour needs to be a solid paint of its own: a
    // sixth of the sprite or more, chromatic, and not glass (the cream windscreen some sprites draw in a paint-like
    // tan is glass, not a second paint). The shared (fixed) part is always a lacquer of its own.
    std::vector<int> segFamilies;
    std::vector<int> featFamilies;
    for (size_t fi = 0; fi < families.size(); fi++)
    {
        bool isSeg = (fi == 0);
        if (!isSeg && families[fi].mShare >= 0.06f && families[fi].mSat >= 0.30f &&
            families[fi].mGlassRatio < 0.5f)
        {
            isSeg = true;
        }
        if (!isSeg && families[fi].mFixedRatio >= 0.5f && families[fi].mShare >= 0.02f)
        {
            isSeg = true;
        }
        if (isSeg && static_cast<int>(segFamilies.size()) < kMaxSegments)
        {
            segFamilies.push_back(static_cast<int>(fi));
        }
        else
        {
            featFamilies.push_back(static_cast<int>(fi));
        }
    }
    std::vector<int> segOfFamily(families.size(), -1);
    std::vector<int> featOfFamily(families.size(), -1);
    for (size_t i = 0; i < segFamilies.size(); i++)
    {
        segOfFamily[static_cast<size_t>(segFamilies[i])] = static_cast<int>(i);
    }
    for (size_t i = 0; i < featFamilies.size(); i++)
    {
        featOfFamily[static_cast<size_t>(featFamilies[i])] = static_cast<int>(i);
    }
    // labelI: segment index (0..) or 100 + feature index; -1 = not assigned (transparent / ignored glass).
    std::vector<int> labelI(count, -1);
    for (size_t at = 0; at < count; at++)
    {
        const int fi = famAt[at];
        if (fi < 0)
        {
            continue;
        }
        labelI[at] = segOfFamily[static_cast<size_t>(fi)] >= 0 ? segOfFamily[static_cast<size_t>(fi)]
                                                               : 100 + featOfFamily[static_cast<size_t>(fi)];
    }
    int segCount = static_cast<int>(segFamilies.size());
    if (segCount < 1)
    {
        return true;
    }

    // ---- 7. Segment colours (the lacquer) and feature colours (the inks).
    std::vector<std::vector<size_t>> segMembers(static_cast<size_t>(segCount));
    for (size_t at = 0; at < count; at++)
    {
        if (labelI[at] >= 0 && labelI[at] < segCount)
        {
            segMembers[static_cast<size_t>(labelI[at])].push_back(at);
        }
    }
    std::vector<std::vector<float>> segRawList;
    for (int s = 0; s < segCount; s++)
    {
        float raw[3] = {0.0f, 0.0f, 0.0f};
        LacquerColour(segMembers[static_cast<size_t>(s)], pixels, raw);
        out.mSegments[s].mRaw[0] = raw[0];
        out.mSegments[s].mRaw[1] = raw[1];
        out.mSegments[s].mRaw[2] = raw[2];
        out.mSegments[s].mColour[0] = std::min(1.0f, raw[0] * options.mShade);
        out.mSegments[s].mColour[1] = std::min(1.0f, raw[1] * options.mShade);
        out.mSegments[s].mColour[2] = std::min(1.0f, raw[2] * options.mShade);
        segRawList.push_back({raw[0], raw[1], raw[2]});
    }
    std::vector<float> featColour(static_cast<size_t>(featFamilies.size()) * 3u, 0.0f);
    for (size_t i = 0; i < featFamilies.size(); i++)
    {
        const Family& f = families[static_cast<size_t>(featFamilies[i])];
        featColour[i * 3u + 0u] = f.mR;
        featColour[i * 3u + 1u] = f.mG;
        featColour[i * 3u + 2u] = f.mB;
    }

    // ---- 8. Windows are the model's own glass panels, not paint and not decals (turn 864). A window is the
    // glass-class component that runs across the body (40 px or more, a row at least 35 % of the body's width).
    // The cabin of a soft top (Beamer, Minx, Morton, Maurice, Arachnid, T-Rex) is a folding roof, not glass: a
    // bright band at least a quarter of the body long becomes a lacquer segment of its own and the roof colour
    // (turn 878/880). Every other window pixel is painted with the panel's lacquer.
    {
        std::vector<unsigned char> glass(count, 0);
        for (size_t at = 0; at < count; at++)
        {
            if (famAt[at] >= 0 && isGlassPixel(at))
            {
                glass[at] = 1;
            }
        }
        std::vector<unsigned char> seen(count, 0);
        std::vector<int> members;
        std::vector<int> rowSpan(static_cast<size_t>(h), 0);
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                const size_t seed = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (!glass[seed] || seen[seed])
                {
                    continue;
                }
                members.clear();
                members.push_back(static_cast<int>(seed));
                seen[seed] = 1;
                for (size_t head = 0; head < members.size(); head++)
                {
                    const int at = members[head];
                    const int ax = at % w;
                    const int ay = at / w;
                    const int nx[4] = {ax - 1, ax + 1, ax, ax};
                    const int ny[4] = {ay, ay, ay - 1, ay + 1};
                    for (int t = 0; t < 4; t++)
                    {
                        if (nx[t] < 0 || nx[t] >= w || ny[t] < 0 || ny[t] >= h)
                        {
                            continue;
                        }
                        const size_t nb = static_cast<size_t>(ny[t]) * static_cast<size_t>(w) +
                                          static_cast<size_t>(nx[t]);
                        if (seen[nb] || !glass[nb])
                        {
                            continue;
                        }
                        seen[nb] = 1;
                        members.push_back(static_cast<int>(nb));
                    }
                }
                if (members.size() < 40)
                {
                    continue;
                }
                int widest = 0;
                int rowMin = h, rowMax = -1;
                for (size_t m = 0; m < members.size(); m++)
                {
                    const int row = members[m] / w;
                    const int run = ++rowSpan[static_cast<size_t>(row)];
                    if (run > widest)
                    {
                        widest = run;
                    }
                    rowMin = std::min(rowMin, row);
                    rowMax = std::max(rowMax, row);
                }
                for (size_t m = 0; m < members.size(); m++)
                {
                    rowSpan[static_cast<size_t>(members[m] / w)] = 0;
                }
                if (widest * 100 < 35 * bodyW)
                {
                    continue;
                }
                std::vector<size_t> bandPixels;
                bandPixels.reserve(members.size());
                float lumSum = 0.0f;
                for (size_t m = 0; m < members.size(); m++)
                {
                    const size_t at = static_cast<size_t>(members[m]);
                    bandPixels.push_back(at);
                    lumSum += Luma(Channel01(pixels[at], 0), Channel01(pixels[at], 1), Channel01(pixels[at], 2));
                }
                const float segLum = std::max(0.05f, Luma(segRawList[0][0], segRawList[0][1], segRawList[0][2]));
                const bool canopy =
                    (rowMax - rowMin + 1) * 4 >= bodyH && lumSum >= 0.70f * segLum * static_cast<float>(members.size());
                if (canopy && segCount < kMaxSegments)
                {
                    float raw[3] = {0.0f, 0.0f, 0.0f};
                    LacquerColour(bandPixels, pixels, raw);
                    out.mSegments[segCount].mRaw[0] = raw[0];
                    out.mSegments[segCount].mRaw[1] = raw[1];
                    out.mSegments[segCount].mRaw[2] = raw[2];
                    out.mSegments[segCount].mColour[0] = std::min(1.0f, raw[0] * options.mShade);
                    out.mSegments[segCount].mColour[1] = std::min(1.0f, raw[1] * options.mShade);
                    out.mSegments[segCount].mColour[2] = std::min(1.0f, raw[2] * options.mShade);
                    segRawList.push_back({raw[0], raw[1], raw[2]});
                    for (size_t m = 0; m < members.size(); m++)
                    {
                        labelI[static_cast<size_t>(members[m])] = segCount;
                    }
                    out.mRoof[0] = out.mSegments[segCount].mColour[0];
                    out.mRoof[1] = out.mSegments[segCount].mColour[1];
                    out.mRoof[2] = out.mSegments[segCount].mColour[2];
                    segCount++;
                }
                else
                {
                    for (size_t m = 0; m < members.size(); m++)
                    {
                        labelI[static_cast<size_t>(members[m])] = -2; // ignored glass: becomes lacquer below
                    }
                }
            }
        }
    }

    // ---- 9. Detail cleanup: an ink is a detail only when it is thick enough to be a shape. A pixel is a "core"
    // when itself and its four orthogonal neighbours are the same kind of ink (any feature); the kept detail is
    // the core grown by one pixel (8-neighbourhood), never past the feature pixels. A 1-2 px streak, seam, glint
    // or anti-aliased edge has no such core and falls back to the lacquer; a checker cell, a lamp, a stripe, a
    // grille has one. A component containing a lamp-class pixel (head / tail lens, the emergency bar) is art at
    // any size.
    std::vector<unsigned char> feature(count, 0);
    for (size_t at = 0; at < count; at++)
    {
        feature[at] = labelI[at] >= 100 ? 1 : 0;
    }
    std::vector<unsigned char> core(count, 0);
    for (int y = 1; y < h - 1; y++)
    {
        for (int x = 1; x < w - 1; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (feature[at] && feature[at - 1] && feature[at + 1] && feature[at - static_cast<size_t>(w)] &&
                feature[at + static_cast<size_t>(w)])
            {
                core[at] = 1;
            }
        }
    }
    std::vector<unsigned char> kept(count, 0);
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!feature[at])
            {
                continue;
            }
            bool hit = false;
            for (int dy = -1; dy <= 1 && !hit; dy++)
            {
                for (int dx = -1; dx <= 1; dx++)
                {
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                    {
                        continue;
                    }
                    if (core[static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx)])
                    {
                        hit = true;
                        break;
                    }
                }
            }
            if (hit)
            {
                kept[at] = 1;
            }
        }
    }
    {
        // Lamps keep their component whatever its size.
        std::vector<unsigned char> seen(count, 0);
        std::vector<size_t> stack;
        std::vector<size_t> members;
        for (size_t start = 0; start < count; start++)
        {
            if (!feature[start] || seen[start])
            {
                continue;
            }
            stack.clear();
            stack.push_back(start);
            seen[start] = 1;
            members.clear();
            bool lamp = false;
            bool anyKept = false;
            while (!stack.empty())
            {
                const size_t at = stack.back();
                stack.pop_back();
                members.push_back(at);
                if (isLampPixel(at))
                {
                    lamp = true;
                }
                if (kept[at])
                {
                    anyKept = true;
                }
                const int x = static_cast<int>(at % static_cast<size_t>(w));
                const int y = static_cast<int>(at / static_cast<size_t>(w));
                for (int dy = -1; dy <= 1; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx = x + dx, ny = y + dy;
                        if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                        {
                            continue;
                        }
                        const size_t nb = static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
                        if (feature[nb] && !seen[nb])
                        {
                            seen[nb] = 1;
                            stack.push_back(nb);
                        }
                    }
                }
            }
            if (lamp && !anyKept)
            {
                for (size_t m = 0; m < members.size(); m++)
                {
                    kept[members[m]] = 1;
                }
            }
        }
    }

    // ---- 10. Fill label: the nearest lacquer segment for every opaque pixel (multi-source BFS), so the outline
    // ring, a dropped detail and the ignored glass wear the colour of the panel they sit on.
    {
        std::vector<int> queue;
        queue.reserve(count);
        for (size_t at = 0; at < count; at++)
        {
            if (labelI[at] >= 0 && labelI[at] < segCount)
            {
                out.mFillLabel[at] = static_cast<unsigned char>(labelI[at]);
                queue.push_back(static_cast<int>(at));
            }
        }
        for (size_t head = 0; head < queue.size(); head++)
        {
            const int at = queue[head];
            const int x = at % w;
            const int y = at / w;
            const unsigned char label = out.mFillLabel[static_cast<size_t>(at)];
            const int nx[4] = {x - 1, x + 1, x, x};
            const int ny[4] = {y, y, y - 1, y + 1};
            for (int t = 0; t < 4; t++)
            {
                if (nx[t] < 0 || nx[t] >= w || ny[t] < 0 || ny[t] >= h)
                {
                    continue;
                }
                const size_t nb = static_cast<size_t>(ny[t]) * static_cast<size_t>(w) + static_cast<size_t>(nx[t]);
                if (!IsOpaque(pixels[nb]) || out.mFillLabel[nb] != 255)
                {
                    continue;
                }
                out.mFillLabel[nb] = label;
                queue.push_back(static_cast<int>(nb));
            }
        }
    }

    // ---- 11. The per-pixel result: lacquer label / paint / detail flags and the flat colour the sheet paints.
    for (size_t at = 0; at < count; at++)
    {
        if (!IsOpaque(pixels[at]))
        {
            continue;
        }
        if (kept[at] && labelI[at] >= 100)
        {
            const int fi = labelI[at] - 100;
            out.mDetail[at] = 255;
            out.mLabel[at] = 255;
            out.mPaint[at] = 0;
            if (fi >= 0 && fi < static_cast<int>(featColour.size() / 3u))
            {
                out.mFlat[at] = PackFlat(featColour[static_cast<size_t>(fi) * 3u + 0u],
                                         featColour[static_cast<size_t>(fi) * 3u + 1u],
                                         featColour[static_cast<size_t>(fi) * 3u + 2u]);
            }
            continue;
        }
        int seg = -1;
        if (labelI[at] >= 0 && labelI[at] < segCount)
        {
            seg = labelI[at];
        }
        else if (out.mFillLabel[at] < segCount)
        {
            seg = out.mFillLabel[at];
        }
        if (seg < 0)
        {
            seg = 0;
        }
        out.mLabel[at] = static_cast<unsigned char>(seg);
        out.mPaint[at] = 255;
        out.mDetail[at] = 0;
        out.mFillLabel[at] = static_cast<unsigned char>(seg);
        out.mFlat[at] = PackFlat(out.mSegments[seg].mColour[0], out.mSegments[seg].mColour[1],
                                 out.mSegments[seg].mColour[2]);
    }
    // Shares: the lacquer pixels of each segment over the sprite's opaque area.
    {
        int counts[kMaxSegments] = {0, 0, 0, 0};
        for (size_t at = 0; at < count; at++)
        {
            if (IsOpaque(pixels[at]) && out.mLabel[at] < segCount)
            {
                counts[out.mLabel[at]]++;
            }
        }
        for (int s = 0; s < segCount; s++)
        {
            out.mSegments[s].mShare = static_cast<float>(counts[s]) / static_cast<float>(std::max(1, opaqueCount));
        }
        out.mCount = segCount;
    }

    auto regionColour = [&](int id, float outRgb[3]) {
        if (id >= 0 && id < segCount)
        {
            outRgb[0] = out.mSegments[id].mColour[0];
            outRgb[1] = out.mSegments[id].mColour[1];
            outRgb[2] = out.mSegments[id].mColour[2];
            return;
        }
        outRgb[0] = out.mSegments[0].mColour[0];
        outRgb[1] = out.mSegments[0].mColour[1];
        outRgb[2] = out.mSegments[0].mColour[2];
    };
    out.mDominantId = 0;
    regionColour(out.mDominantId, out.mDominant);
    // The rim band's segment (the sides): the strip of pixels just inside the left/right silhouette.
    {
        int counts[kMaxSegments] = {0, 0, 0, 0};
        for (int y = by0; y <= by1; y++)
        {
            int xl = w, xr = -1;
            for (int x = bx0; x <= bx1; x++)
            {
                if (IsOpaque(pixels[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)]))
                {
                    if (x < xl) xl = x;
                    if (x > xr) xr = x;
                }
            }
            if (xr < xl || xr - xl < 4)
            {
                continue;
            }
            for (int kk = 0; kk < band; kk++)
            {
                const int xa = ClampI(xl + 1 + kk, xl + 1, xr - 1);
                const int xb = ClampI(xr - 1 - kk, xl + 1, xr - 1);
                const int weight = band - kk;
                for (int side = 0; side < 2; side++)
                {
                    const int x = side == 0 ? xa : xb;
                    const unsigned char label =
                        out.mLabel[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                    if (label < segCount)
                    {
                        counts[label] += weight;
                    }
                }
            }
        }
        int best = -1, bestCount = 0;
        for (int s = 0; s < segCount; s++)
        {
            if (counts[s] > bestCount)
            {
                bestCount = counts[s];
                best = s;
            }
        }
        out.mSideId = best;
        regionColour(out.mSideId, out.mSide);
    }
    const int innerX0 = bx0 + std::min(band, bodyW / 3);
    const int innerX1 = bx1 - std::min(band, bodyW / 3);
    out.mTopId = DominantSegmentIn(out, innerX0, by0 + (bodyH * 15) / 100, innerX1, by0 + (bodyH * 65) / 100);
    if (out.mTopId < 0)
    {
        out.mTopId = out.mDominantId;
    }
    out.mFrontId = DominantSegmentIn(out, innerX0, by1 - (bodyH * 26) / 100, innerX1, std::max(by0, by1 - 1));
    if (out.mFrontId < 0)
    {
        out.mFrontId = out.mDominantId;
    }
    out.mRearId = DominantSegmentIn(out, innerX0, std::min(by1, by0 + 1), innerX1, by0 + (bodyH * 26) / 100);
    if (out.mRearId < 0)
    {
        out.mRearId = out.mDominantId;
    }
    regionColour(out.mTopId, out.mTop);
    regionColour(out.mFrontId, out.mFront);
    regionColour(out.mRearId, out.mRear);
    if (out.mRoof[0] + out.mRoof[1] + out.mRoof[2] <= 1e-4f)
    {
        out.mRoof[0] = out.mTop[0];
        out.mRoof[1] = out.mTop[1];
        out.mRoof[2] = out.mTop[2];
    }
    if (getenv("REG2_3D_CARSEGDBG"))
    {
        fprintf(stderr, "[carseg] segments %d (side #%d top #%d front #%d rear #%d); shares", segCount, out.mSideId,
                out.mTopId, out.mFrontId, out.mRearId);
        for (int s = 0; s < segCount; s++)
        {
            fprintf(stderr, " %.0f%%", out.mSegments[s].mShare * 100.0f);
        }
        fprintf(stderr, "\n");
    }
    return true;
}

void SharpenDetail(std::vector<unsigned int>& pixels, int w, int h, const Analysis& analysis, int scale, float amount,
                   const unsigned int* pSource, int sourceW, int sourceH)
{
    if (amount <= 0.01f || !Usable(analysis) || scale < 1 || w != analysis.mWidth * scale ||
        h != analysis.mHeight * scale || pixels.size() != static_cast<size_t>(w) * static_cast<size_t>(h))
    {
        return;
    }
    const std::vector<unsigned int> src = pixels;
    // Turn 842: the unsharp probes one source pixel away (reach = scale, was scale/2). At 16x a half-pixel reach
    // compared texels of the same source pixel, so the sharpening barely bit; measured on the Taxi sheet the
    // checker's edge ramp narrows 17 -> 15 texels and 18 % of the texels move — the lacquer texels are untouched
    // (the pass runs on detail texels only).
    // Turn 843: the boosted value is capped at the art's own range — the 3x3 source pixels around the texel's own
    // source pixel (opaque ones only, read from `pSource`). Uncapped, the mask's negative lobe drove a 1 px detail
    // line far past the colour that was painted there (measured on the Taxi sheet: the checker's dark square is 129
    // in the sprite, the sheet took it to 92) and left dark rims beside pale detail (the Tanker's hatch ring). The
    // centre texel the Lanczos low-pass leaves at 150 comes back to 129, so the whole steepening stays, but no texel
    // can take a shade the sprite does not have. Without the source (pSource null or another canvas) it falls back
    // to the plain 0..255 clamp.
    const int reach = scale >= 2 ? scale : 1;
    const bool haveSource = pSource != nullptr && sourceW == analysis.mWidth && sourceH == analysis.mHeight;
    std::vector<unsigned char> srcLo, srcHi;
    if (haveSource)
    {
        const size_t sourceCount = static_cast<size_t>(sourceW) * static_cast<size_t>(sourceH);
        srcLo.assign(sourceCount * 3u, 255);
        srcHi.assign(sourceCount * 3u, 0);
        for (int sy2 = 0; sy2 < sourceH; sy2++)
        {
            for (int sx2 = 0; sx2 < sourceW; sx2++)
            {
                unsigned char lo[3] = {255, 255, 255};
                unsigned char hi[3] = {0, 0, 0};
                bool any = false;
                for (int dy = -1; dy <= 1; dy++)
                {
                    const int ny = ClampI(sy2 + dy, 0, sourceH - 1);
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx = ClampI(sx2 + dx, 0, sourceW - 1);
                        const unsigned int p =
                            pSource[static_cast<size_t>(ny) * static_cast<size_t>(sourceW) + static_cast<size_t>(nx)];
                        if (!IsOpaque(p))
                        {
                            continue;
                        }
                        any = true;
                        for (int c = 0; c < 3; c++)
                        {
                            const unsigned int v = ByteOf(p, c);
                            if (v < lo[c]) lo[c] = static_cast<unsigned char>(v);
                            if (v > hi[c]) hi[c] = static_cast<unsigned char>(v);
                        }
                    }
                }
                const size_t at3 = (static_cast<size_t>(sy2) * static_cast<size_t>(sourceW) + static_cast<size_t>(sx2)) * 3u;
                for (int c = 0; c < 3; c++)
                {
                    srcLo[at3 + static_cast<size_t>(c)] = any ? lo[c] : 0;
                    srcHi[at3 + static_cast<size_t>(c)] = any ? hi[c] : 255;
                }
            }
        }
    }
    for (int y = 0; y < h; y++)
    {
        const int sy = ClampI(y / scale, 0, analysis.mHeight - 1);
        for (int x = 0; x < w; x++)
        {
            const int sx = ClampI(x / scale, 0, analysis.mWidth - 1);
            const unsigned char detail =
                analysis.mDetail[static_cast<size_t>(sy) * static_cast<size_t>(analysis.mWidth) +
                                 static_cast<size_t>(sx)];
            if (detail < 8)
            {
                continue;
            }
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const unsigned int centre = src[at];
            if (!IsOpaque(centre))
            {
                continue;
            }
            const int xl = ClampI(x - reach, 0, w - 1);
            const int xr = ClampI(x + reach, 0, w - 1);
            const int yu = ClampI(y - reach, 0, h - 1);
            const int yd = ClampI(y + reach, 0, h - 1);
            const unsigned int n[4] = {
                src[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(xl)],
                src[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(xr)],
                src[static_cast<size_t>(yu) * static_cast<size_t>(w) + static_cast<size_t>(x)],
                src[static_cast<size_t>(yd) * static_cast<size_t>(w) + static_cast<size_t>(x)],
            };
            const float weight = amount * (static_cast<float>(detail) * (1.0f / 255.0f)) * 1.15f;
            const size_t rangeAt =
                (static_cast<size_t>(sy) * static_cast<size_t>(analysis.mWidth) + static_cast<size_t>(sx)) * 3u;
            float rgb[3];
            for (int c = 0; c < 3; c++)
            {
                const float own = static_cast<float>(ByteOf(centre, c));
                const float avg = 0.25f * (static_cast<float>(ByteOf(n[0], c)) + static_cast<float>(ByteOf(n[1], c)) +
                                           static_cast<float>(ByteOf(n[2], c)) + static_cast<float>(ByteOf(n[3], c)));
                float v = own + weight * (own - avg);
                if (haveSource)
                {
                    const float lo = static_cast<float>(srcLo[rangeAt + static_cast<size_t>(c)]);
                    const float hi = static_cast<float>(srcHi[rangeAt + static_cast<size_t>(c)]);
                    v = std::min(hi, std::max(lo, v));
                }
                rgb[c] = std::min(255.0f, std::max(0.0f, v));
            }
            pixels[at] = (centre & 0xFF000000u) | (static_cast<unsigned int>(rgb[2] + 0.5f) << 16) |
                         (static_cast<unsigned int>(rgb[1] + 0.5f) << 8) | static_cast<unsigned int>(rgb[0] + 0.5f);
        }
    }
}
} // namespace PortCarLivery
