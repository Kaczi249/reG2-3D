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

// A colour in the livery feature space: hue angle and saturation (HSV, shade tolerant — a palette ramp's darker
// and lighter steps of one paint share them), the value (max channel, used loosely), and the plain RGB (for the
// segment's representative colour).
struct Sample
{
    float mHue, mSat, mVal;
    float mR, mG, mB;
};

Sample MakeSample(float r, float g, float b)
{
    Sample s;
    const float hi = std::max(r, std::max(g, b));
    const float lo = std::min(r, std::min(g, b));
    const float d = hi - lo;
    s.mVal = hi;
    s.mSat = hi > 1e-4f ? d / hi : 0.0f;
    float h = 0.0f;
    if (d > 1e-5f)
    {
        if (hi == r)
        {
            h = (g - b) / d;
        }
        else if (hi == g)
        {
            h = 2.0f + (b - r) / d;
        }
        else
        {
            h = 4.0f + (r - g) / d;
        }
        h *= 1.0471975512f;
        if (h < 0.0f)
        {
            h += 6.283185307f;
        }
    }
    s.mHue = h;
    s.mR = r;
    s.mG = g;
    s.mB = b;
    return s;
}

// HSV back to RGB (the inverse of MakeSample): the lacquer colour is built from the averaged hue, saturation
// and value of the paint pixels (turn 868).
void HsvToRgb(float h, float s, float v, float out[3])
{
    const float hh = h * 0.9549296586f;  // 3 / pi: radians to six sectors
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

// Squared distance in the livery space. Hue is weighted by saturation (a grey has no hue), saturation is compared
// as a ratio (same paint shading keeps it, a white highlight or a pale two-tone partner does not), and the value
// only carries a small weight so the palette's shade ramp stays inside one segment.
float LiveryDistance(const Sample& a, const Sample& b)
{
    float dh = a.mHue - b.mHue;
    while (dh > 3.14159265f)
    {
        dh -= 6.283185307f;
    }
    while (dh < -3.14159265f)
    {
        dh += 6.283185307f;
    }
    const float hueWeight = 0.5f + 0.5f * std::min(a.mSat, b.mSat);
    const float hn = dh * hueWeight / 0.45f;
    const float sn = std::log2(std::max(a.mSat, 0.04f) / std::max(b.mSat, 0.04f)) / 0.62f;
    const float vn = std::log2(std::max(a.mVal, 0.05f) / std::max(b.mVal, 0.05f)) / 2.6f;
    return hn * hn + sn * sn + vn * vn;
}

// Whether `p` is a highlight of the livery paint `seg`: the artist's simulated reflection — the paint lightened
// and desaturated towards white along the line from the paint's colour to white (a gloss patch on a bonnet or
// roof, a lit body side). A pure white or a near-white (the Taxi's checker, a chrome strip) sits far along that
// line (t near 1) or off it, and a second livery colour does not lie on it at all.
bool IsHighlightOf(const Sample& p, const Sample& seg)
{
    const float d[3] = {1.0f - seg.mR, 1.0f - seg.mG, 1.0f - seg.mB};
    const float dn = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    if (dn < 0.02f)
    {
        return false;
    }
    const float v[3] = {p.mR - seg.mR, p.mG - seg.mG, p.mB - seg.mB};
    const float t = (v[0] * d[0] + v[1] * d[1] + v[2] * d[2]) / dn;
    if (t < 0.08f || t > 0.75f)
    {
        return false;
    }
    float res2 = 0.0f;
    for (int c = 0; c < 3; c++)
    {
        const float pred = (c == 0 ? seg.mR : (c == 1 ? seg.mG : seg.mB)) + t * d[c];
        const float own = c == 0 ? p.mR : (c == 1 ? p.mG : p.mB);
        const float e = own - pred;
        res2 += e * e;
    }
    return res2 < 0.10f * 0.10f;
}

// Distance between two colours as points of the chroma plane (saturation times the hue unit vector): a highlight
// step of one paint drifts in hue as it desaturates (the Medicar's cream turns pinkish when lit), but the chroma
// vector stays close; two true livery colours (red against cream, dark blue against a pale top) are far apart.
float ChromaVecDistance(const Sample& a, const Sample& b)
{
    const float ax = a.mSat * std::cos(a.mHue), ay = a.mSat * std::sin(a.mHue);
    const float bx = b.mSat * std::cos(b.mHue), by = b.mSat * std::sin(b.mHue);
    const float dx = ax - bx, dy = ay - by;
    return std::sqrt(dx * dx + dy * dy);
}

struct Candidate
{
    Sample mSample;
    int mX, mY;
    size_t mAt;
};

struct Cluster
{
    float mHueCos = 0.0f, mHueSin = 0.0f, mHueWeight = 0.0f;
    float mSatLog = 0.0f, mValLog = 0.0f;
    float mSumR = 0.0f, mSumG = 0.0f, mSumB = 0.0f;
    int mCount = 0;
    bool mActive = true;

    Sample Centre() const
    {
        Sample s;
        const float inv = mCount > 0 ? 1.0f / static_cast<float>(mCount) : 0.0f;
        float hue = std::atan2(mHueSin, mHueCos);
        if (hue < 0.0f)
        {
            hue += 6.283185307f;
        }
        s.mHue = hue;
        s.mSat = std::exp2(mSatLog * inv);
        s.mVal = std::exp2(mValLog * inv);
        s.mR = mSumR * inv;
        s.mG = mSumG * inv;
        s.mB = mSumB * inv;
        return s;
    }
};

void AddToCluster(Cluster* pCluster, const Sample& s, int count)
{
    const float w = std::max(s.mSat, 0.05f) * static_cast<float>(count);
    pCluster->mHueCos += std::cos(s.mHue) * w;
    pCluster->mHueSin += std::sin(s.mHue) * w;
    pCluster->mHueWeight += w;
    pCluster->mSatLog += std::log2(std::max(s.mSat, 0.04f)) * static_cast<float>(count);
    pCluster->mValLog += std::log2(std::max(s.mVal, 0.05f)) * static_cast<float>(count);
    pCluster->mSumR += s.mR * static_cast<float>(count);
    pCluster->mSumG += s.mG * static_cast<float>(count);
    pCluster->mSumB += s.mB * static_cast<float>(count);
    pCluster->mCount += count;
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

int MaterialIdOf(unsigned int classTexel)
{
    // B = material class * 36 (models3d_draw.cpp: the class map packs glass R, paint G, class B).
    const int raw = static_cast<int>(ByteOf(classTexel, 2));
    const int id = (raw + 18) / 36;
    return id < 0 ? 0 : (id > 7 ? 7 : id);
}

inline int ClampI(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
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
    // Bilinear over the filled segment labels: a lacquer boundary between two livery colours (the Medicar's red
    // cross on cream, a red side meeting a cream bonnet) is a contour of the label grid, not a step in upscaled
    // blocks. Turn 839: the bilinear weights are sharpened (smoothstep 0.45..0.55, the same window as the paint
    // mask) before the colours are blended — the plain linear blend faded the boundary across a whole source texel,
    // which at 16x is a 20-texel blurry band round every segment edge (the Medicar's red/cream edge measured 30
    // texels wide). The 0.5 iso-line of a bilinear field cuts the corners of the pixel grid (a diagonal, smooth
    // contour), so the sharpened edge is an anti-aliased curve about 2 texels wide, at any sheet resolution.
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
        // Sharpen the weights per label: the same label from two samples adds up (a region's interior stays
        // weight 1), a boundary pixel fades over 0.45..0.55 of its bilinear weight — two or three texels.
        float sharpAcc[3] = {0.0f, 0.0f, 0.0f};
        float sharpTotal = 0.0f;
        for (int k = 0; k < 4; k++)
        {
            const int label = labelOf[k];
            if (label < 0)
            {
                continue;
            }
            bool seen = false;
            for (int m = 0; m < k; m++)
            {
                if (labelOf[m] == label)
                {
                    seen = true;
                }
            }
            if (seen)
            {
                continue;
            }
            float w = 0.0f;
            for (int m = 0; m < 4; m++)
            {
                if (labelOf[m] == label)
                {
                    w += ws[m];
                }
            }
            w /= total;
            const float t = std::min(1.0f, std::max(0.0f, (w - 0.45f) / 0.10f));
            const float s = t * t * (3.0f - 2.0f * t);
            sharpAcc[0] += analysis.mSegments[label].mColour[0] * s;
            sharpAcc[1] += analysis.mSegments[label].mColour[1] * s;
            sharpAcc[2] += analysis.mSegments[label].mColour[2] * s;
            sharpTotal += s;
        }
        if (sharpTotal > 1e-4f)
        {
            out[0] = sharpAcc[0] / sharpTotal;
            out[1] = sharpAcc[1] / sharpTotal;
            out[2] = sharpAcc[2] / sharpTotal;
            return true;
        }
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
    const Sample s = MakeSample(r, g, b);
    for (int seg = 0; seg < analysis.mCount; seg++)
    {
        const Segment& colour = analysis.mSegments[seg];
        const Sample centre = MakeSample(colour.mRaw[0], colour.mRaw[1], colour.mRaw[2]);
        if (LiveryDistance(s, centre) < 1.25f || IsHighlightOf(s, centre))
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
    // Whether the sprite pixel is a window: the material model reads glass (R = glass weight, B = material
    // class * 36, 1 = glass) and the colour is glass-like (a low saturation — grey, blue-grey, a dark tint). The
    // model also reads bright warm patches as glass (the Dementia Limousine's cream roof, the SWAT Van's lightbar,
    // the Eddy's yellow patch); those are paint highlights and stay lacquer. Turn 861: the lacquer must never land
    // on a window, so every pass that would turn a detail into paint asks this first.
    // Turn 862: the emergency bar's lens (material 7) is a beacon ("kogut"), not paint — never lacquer it.
    const auto isBeacon = [&](size_t at) -> bool {
        if (!options.mClassMap)
        {
            return false;
        }
        const unsigned int cls = options.mClassMap[at];
        return MaterialIdOf(cls) == 7 && static_cast<float>(ByteOf(cls, 1)) * (1.0f / 255.0f) < 0.5f;
    };
    // Turn 882: a lamp is a lens — the tail lens (5), the headlamp lens (6) or the emergency bar (7). Lamps are the
    // one kind of tiny art that stays: they are the car's own lights, not a speck of shading.
    const auto isLamp = [&](size_t at) -> bool {
        if (!options.mClassMap)
        {
            return false;
        }
        const unsigned int id = MaterialIdOf(options.mClassMap[at]);
        return id == 5 || id == 6 || id == 7;
    };
    // Turn 960: the car's shared part — a pixel whose colour the livery never changes (the palettes of all its
    // variants agree there; Options::mFixedMask). Such a pixel is not livery paint.
    const auto isFixed = [&](size_t at) -> bool {
        return options.mFixedMask != nullptr && options.mFixedMask[at] != 0;
    };
    const auto isClassGlass = [&](size_t at) -> bool {
        if (!options.mClassMap)
        {
            return false;
        }
        const unsigned int cls = options.mClassMap[at];
        if (!(MaterialIdOf(cls) == 1 || ByteOf(cls, 0) > 127u))
        {
            return false;
        }
        const float r = Channel01(pixels[at], 0), g = Channel01(pixels[at], 1), b = Channel01(pixels[at], 2);
        const float hi = std::max(r, std::max(g, b));
        const float lo = std::min(r, std::min(g, b));
        const float sat = hi > 1e-4f ? (hi - lo) / hi : 0.0f;
        return sat <= 0.40f;
    };

    // Silhouette ring: the sprite's outline is a dark art line, not livery paint. Mark it so neither the segment
    // clustering nor the per-pixel labelling swallows it into the body colour.
    std::vector<unsigned char> edge(count, 0);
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
            const bool boundary =
                x == 0 || y == 0 || x == w - 1 || y == h - 1 || !IsOpaque(pixels[at - 1]) ||
                !IsOpaque(pixels[at + 1]) || !IsOpaque(pixels[at - static_cast<size_t>(w)]) ||
                !IsOpaque(pixels[at + static_cast<size_t>(w)]);
            if (boundary)
            {
                edge[at] = 1;
            }
        }
    }
    if (opaqueCount < 32 || bx1 < bx0 || by1 < by0)
    {
        return true;
    }
    const int bodyW = bx1 - bx0 + 1;
    const int bodyH = by1 - by0 + 1;
    const int band = options.mRimColumns > 0 ? options.mRimColumns : std::max(2, bodyW / 8);

    // Body-paint candidates: opaque interior pixels that look like a livery colour rather than glass, a tyre, a
    // lamp or chrome. The class map (paint weight G, glass R, material B) vetoes the non-paint materials when it is
    // there; the colour filter alone handles a sprite without one.
    std::vector<Candidate> candidates;
    candidates.reserve(count / 2);
    for (int y = by0; y <= by1; y++)
    {
        for (int x = bx0; x <= bx1; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const unsigned int texel = pixels[at];
            if (!IsOpaque(texel) || edge[at] || isFixed(at))
            {
                continue;
            }
            const float r = Channel01(texel, 0), g = Channel01(texel, 1), b = Channel01(texel, 2);
            const float lum = Luma(r, g, b);
            if (lum < 0.11f)
            {
                continue;
            }
            {
                const float hi = std::max(r, std::max(g, b));
                const float lo = std::min(r, std::min(g, b));
                const float sat = hi > 1e-4f ? (hi - lo) / hi : 0.0f;
                if (lum < 0.13f && sat < 0.18f)
                {
                    continue;
                }
                if (sat < 0.16f && lum < 0.32f)
                {
                    continue;
                }
            }
            if (options.mClassMap)
            {
                const unsigned int cls = options.mClassMap[at];
                const float paintProb = static_cast<float>(ByteOf(cls, 1)) * (1.0f / 255.0f);
                const float glassProb = static_cast<float>(ByteOf(cls, 0)) * (1.0f / 255.0f);
                const int material = MaterialIdOf(cls);
                const bool veto = glassProb > 0.55f || material == 1 || material == 2 || material == 3 ||
                                  material >= 5;
                if (veto && paintProb < 0.72f)
                {
                    continue;
                }
            }
            Candidate c;
            c.mSample = MakeSample(r, g, b);
            c.mX = x;
            c.mY = y;
            c.mAt = at;
            candidates.push_back(c);
        }
    }
    if (candidates.size() < 24)
    {
        return true;
    }

    // Deterministic k-means (k <= 5) with farthest-point seeding in the livery space: the first seed is the
    // candidate at the median luminance, every next one the candidate farthest from the seeds chosen so far — so
    // the seeds land on the sprite's distinct livery colours (the Medicar's red and cream), not on its shade ramp.
    const int k = candidates.size() >= 200 ? 5 : (candidates.size() >= 64 ? 4 : 3);
    std::vector<size_t> order(candidates.size());
    for (size_t i = 0; i < order.size(); i++)
    {
        order[i] = i;
    }
    std::sort(order.begin(), order.end(),
              [&candidates](size_t a, size_t b) { return candidates[a].mSample.mVal < candidates[b].mSample.mVal; });
    std::vector<Cluster> clusters(static_cast<size_t>(k));
    std::vector<Sample> seeds;
    seeds.reserve(static_cast<size_t>(k));
    seeds.push_back(candidates[order[order.size() / 2]].mSample);
    while (static_cast<int>(seeds.size()) < k)
    {
        size_t pick = 0;
        float best = -1.0f;
        for (size_t i = 0; i < candidates.size(); i++)
        {
            float nearest = -1.0f;
            for (size_t s = 0; s < seeds.size(); s++)
            {
                const float d = LiveryDistance(candidates[i].mSample, seeds[s]);
                if (nearest < 0.0f || d < nearest)
                {
                    nearest = d;
                }
            }
            if (nearest > best)
            {
                best = nearest;
                pick = i;
            }
        }
        if (best <= 1e-6f)
        {
            break;
        }
        seeds.push_back(candidates[pick].mSample);
    }
    for (size_t i = 0; i < seeds.size(); i++)
    {
        AddToCluster(&clusters[i], seeds[i], 1);
    }
    std::vector<int> labels(candidates.size(), 0);
    for (int iteration = 0; iteration < 12; iteration++)
    {
        for (size_t i = 0; i < candidates.size(); i++)
        {
            int best = 0;
            float bestDistance = -1.0f;
            for (int c = 0; c < k; c++)
            {
                if (clusters[static_cast<size_t>(c)].mCount <= 0)
                {
                    continue;
                }
                const Sample centre = clusters[static_cast<size_t>(c)].Centre();
                const float d = LiveryDistance(centre, candidates[i].mSample);
                if (bestDistance < 0.0f || d < bestDistance)
                {
                    bestDistance = d;
                    best = c;
                }
            }
            labels[i] = best;
        }
        // Accumulate exact sums in a second pass.
        std::vector<Cluster> sums(static_cast<size_t>(k));
        for (size_t i = 0; i < candidates.size(); i++)
        {
            AddToCluster(&sums[static_cast<size_t>(labels[i])], candidates[i].mSample, 1);
        }
        for (int c = 0; c < k; c++)
        {
            Cluster& dst = clusters[static_cast<size_t>(c)];
            const Cluster& src = sums[static_cast<size_t>(c)];
            if (src.mCount > 0)
            {
                dst = src;
                dst.mActive = true;
            }
            else
            {
                // An empty cluster must not keep its previous count: its members moved to other clusters, and a
                // stale count would be counted twice in every later iteration and in the segment shares.
                dst.mCount = 0;
                dst.mActive = true;
            }
        }
    }

    // Merge clusters that are the same livery colour under different shading: in the livery space hue and
    // saturation match (the palette ramp's steps of one paint), only the value differs. Two true livery colours —
    // the Medicar's red flanks against its cream roof, the Cop Car's dark blue against its pale top — differ in
    // saturation by more than the threshold (LiveryDistance above 1.3) and stay apart.
    bool merged = true;
    while (merged)
    {
        merged = false;
        for (int i = 0; i < k && !merged; i++)
        {
            if (!clusters[static_cast<size_t>(i)].mActive || clusters[static_cast<size_t>(i)].mCount <= 0)
            {
                continue;
            }
            for (int j = i + 1; j < k; j++)
            {
                Cluster& a = clusters[static_cast<size_t>(i)];
                Cluster& b = clusters[static_cast<size_t>(j)];
                if (!b.mActive || b.mCount <= 0)
                {
                    continue;
                }
                const Sample ca = a.Centre();
                const Sample cb = b.Centre();
                const float valueRatio = std::max(ca.mVal, cb.mVal) / std::max(0.05f, std::min(ca.mVal, cb.mVal));
                float hueDiff = std::fabs(ca.mHue - cb.mHue);
                if (hueDiff > 3.14159265f)
                {
                    hueDiff = 6.283185307f - hueDiff;
                }
                // The chroma-plane merge needs enough colour on both sides: near the neutral axis every grey is
                // close to every other, and a pale blue top must not swallow a white highlight step. Its value
                // band is narrow on purpose: a highlight step of one paint is a shade brighter (the Medicar's
                // cream beside its pink-lit shadow), while two real paints of one family are not (the Fire Truck's
                // dark red body against its cream cab roof, 2.8x brighter).
                const bool chromatic = std::min(ca.mSat, cb.mSat) >= 0.15f;
                if (LiveryDistance(ca, cb) < 1.3f ||
                    (chromatic && ChromaVecDistance(ca, cb) < 0.25f && valueRatio <= 3.0f && hueDiff < 0.9f))
                {
                    // Merge b into a (weighted sums).
                    AddToCluster(&a, cb, b.mCount);
                    b.mActive = false;
                    b.mCount = 0;
                    merged = true;
                    break;
                }
            }
        }
    }

    struct Kept
    {
        Cluster mCluster;
        Sample mCentre;
        int mCount;
        float mRawSat = 0.0f;
        float mRaw[3] = {0.0f, 0.0f, 0.0f};
    };
    std::vector<Kept> kept;
    for (int i = 0; i < k; i++)
    {
        Cluster& c = clusters[static_cast<size_t>(i)];
        if (!c.mActive || c.mCount < 24)
        {
            continue;
        }
        const float share = static_cast<float>(c.mCount) / static_cast<float>(candidates.size());
        const Sample centre = c.Centre();
        const float lum = Luma(centre.mR, centre.mG, centre.mB);
        if (share < 0.05f || lum < 0.10f)
        {
            continue;
        }
        Kept entry;
        entry.mCluster = c;
        entry.mCentre = c.Centre();
        entry.mCount = c.mCount;
        kept.push_back(entry);
    }
    std::sort(kept.begin(), kept.end(), [](const Kept& a, const Kept& b) { return a.mCount > b.mCount; });
    if (kept.empty())
    {
        // Turn 801: no cluster survived the filters (the candidates too few or too split: a sprite with only a
        // handful of paint pixels or every one a different shade) — there is no livery segment to read, the same
        // answer the empty result gets further down. The per-cluster percentile step right below indexes
        // members[best] over kept.size() members, and with none kept that was a null dereference: the crash when
        // such a sprite was first met (the top-down view's crisp card, the vehicle's own sprite, the stack in
        // PortCarLivery::Analyze).
        return true;
    }
    // Each kept cluster's representative colour is the palette step the sprite actually paints it in. The ramp's
    // deepest shadow steps (below the 25th luminance percentile) and its brightest gloss (above the 85th) are
    // trimmed — the sprite's brighter patches are the artist's simulation of reflected light and would pull the
    // lacquer pale; the darkest are shadow. In the trimmed ramp a saturation-weighted luminance histogram finds
    // the peak (the paint's own step: a highlight is desaturated and carries little weight, a shadow step sits at
    // the bottom), and the colour is the saturation-weighted median of the peak step. The saturation of that
    // colour also decides the neutral filter below: a neutral cluster (grey, white, silver) is a livery colour only
    // as the sprite's dominant paint — a white or silver car; smaller neutral clusters are chrome, glass
    // reflections, the Taxi's checker, lamps, and stay details.
    {
        struct Member
        {
            float mR, mG, mB, mLum, mSat;
        };
        std::vector<std::vector<Member>> members(kept.size());
        for (size_t i = 0; i < candidates.size(); i++)
        {
            int best = 0;
            float bestDistance = -1.0f;
            for (size_t k2 = 0; k2 < kept.size(); k2++)
            {
                const float d = LiveryDistance(kept[k2].mCentre, candidates[i].mSample);
                if (bestDistance < 0.0f || d < bestDistance)
                {
                    bestDistance = d;
                    best = static_cast<int>(k2);
                }
            }
            const Sample& sm = candidates[i].mSample;
            members[static_cast<size_t>(best)].push_back(Member{
                sm.mR, sm.mG, sm.mB, 0.299f * sm.mR + 0.587f * sm.mG + 0.114f * sm.mB, sm.mSat});
        }
        std::vector<Kept> coloured;
        for (size_t i = 0; i < kept.size(); i++)
        {
            std::vector<Member>& mem = members[i];
            float out3[3] = {0.0f, 0.0f, 0.0f};
            std::vector<float> sorted;
            sorted.reserve(mem.size());
            for (const Member& m : mem)
            {
                sorted.push_back(m.mLum);
            }
            std::sort(sorted.begin(), sorted.end());
            float trimLo = 0.0f, trimHi = 1.0f;
            if (sorted.size() >= 8)
            {
                trimLo = sorted[sorted.size() * 25 / 100];
                trimHi = sorted[sorted.size() * 85 / 100];
            }
            // Turn 868 (the user's direction: "zbierz dane dominującej barwy, uśredniaj ich odcienie i jasność i
            // na tej podstawie twórz lakier"): the cluster's representative colour is the average of its own
            // pixels — the circular mean of the hue (so a hue straddling the 0/2pi seam does not average to cyan),
            // the mean saturation and the mean value, weighted by squared saturation like the medians before — and
            // the lacquer is built from that hue/saturation/value. The single histogram peak step the old median
            // read could sit on one palette step of the ramp (the lacquer then came out darker or lighter than
            // the paint the sprite actually shows); the average sits in the middle of the paint's own ramp. The
            // extremes stay out as before: the deepest shadow (below the 25th luminance percentile) and the
            // brightest gloss (above the 85th) are the artist's light and shadow, not the paint.
            float hueX = 0.0f, hueY = 0.0f, satSum = 0.0f, valSum = 0.0f, wSum = 0.0f;
            for (int pass = 0; pass < 2 && wSum <= 0.0f; pass++)
            {
                for (const Member& m : mem)
                {
                    if (pass == 0 && (m.mLum < trimLo || m.mLum > trimHi))
                    {
                        continue;
                    }
                    const Sample sm = MakeSample(m.mR, m.mG, m.mB);
                    const float wgt = m.mSat * m.mSat + 0.01f;
                    hueX += std::cos(sm.mHue) * wgt;
                    hueY += std::sin(sm.mHue) * wgt;
                    satSum += sm.mSat * wgt;
                    valSum += sm.mVal * wgt;
                    wSum += wgt;
                }
            }
            float r = 0.0f, g = 0.0f, b = 0.0f;
            if (wSum > 0.0f)
            {
                float hue = std::atan2(hueY, hueX);
                if (hue < 0.0f)
                {
                    hue += 6.283185307f;
                }
                HsvToRgb(hue, satSum / wSum, valSum / wSum, out3);
                r = out3[0];
                g = out3[1];
                b = out3[2];
            }
            const float vhi = std::max(r, std::max(g, b));
            const float vlo = std::min(r, std::min(g, b));
            kept[i].mRaw[0] = r;
            kept[i].mRaw[1] = g;
            kept[i].mRaw[2] = b;
            kept[i].mRawSat = vhi > 1e-4f ? (vhi - vlo) / vhi : 0.0f;
            if (kept[i].mRawSat < 0.12f && i != 0)
            {
                continue;
            }
            coloured.push_back(kept[i]);
        }
        kept.swap(coloured);
    }
    // Fold the gloss and shadow steps of a paint into its main cluster. A smaller cluster that is the same hue (in
    // hue angle or in the chroma plane) and either brighter and paler (a reflection/gloss step: the bright yellow
    // highlights of a yellow sprite) or darker and paler (a shadow step) is not a second livery colour — only a
    // lighter or darker palette step of the bigger paint. A genuine second colour is comparable in size (the Cop
    // Car's pale top is as big as its dark blue) or has another hue. The folded pixels are classified per pixel
    // afterwards: they join the parent as its paint or stay details when they are far from it.
    // Fold the gloss and shadow steps of a paint into its main cluster. A smaller cluster that is the same hue (in
    // hue angle or in the chroma plane) and either brighter and paler (a reflection/gloss step: the bright yellow
    // highlights of a yellow sprite) or darker and paler (a shadow step) is not a second livery colour — only a
    // lighter or darker palette step of the bigger paint. A genuine second colour is comparable in size (the Cop
    // Car's pale top is as big as its dark blue) or has another hue. The folded pixels are classified per pixel
    // afterwards: they join the parent as its paint or stay details when they are far from it.
    if (kept.size() > 1)
    {
        for (size_t i = 0; i < kept.size(); i++)
        {
            if (kept[i].mCount <= 0)
            {
                continue;
            }
            const Sample a = MakeSample(kept[i].mRaw[0], kept[i].mRaw[1], kept[i].mRaw[2]);
            for (size_t j = i + 1; j < kept.size(); j++)
            {
                if (kept[j].mCount <= 0 ||
                    static_cast<float>(kept[j].mCount) >= 0.6f * static_cast<float>(kept[i].mCount))
                {
                    continue;
                }
                const Sample b = MakeSample(kept[j].mRaw[0], kept[j].mRaw[1], kept[j].mRaw[2]);
                float hueDiff = std::fabs(a.mHue - b.mHue);
                if (hueDiff > 3.14159265f)
                {
                    hueDiff = 6.283185307f - hueDiff;
                }
                const bool gloss = b.mVal >= a.mVal * 0.90f && b.mSat <= a.mSat * 0.75f;
                const bool shadow = b.mVal <= a.mVal * 0.85f && b.mSat <= a.mSat * 0.85f;
                const bool sameHue = hueDiff < 0.55f || ChromaVecDistance(a, b) < 0.35f;
                if ((gloss || shadow) && sameHue)
                {
                    kept[i].mCount += kept[j].mCount;
                    kept[j].mCount = 0;
                }
            }
        }
        std::vector<Kept> folded;
        for (const Kept& k : kept)
        {
            if (k.mCount > 0)
            {
                folded.push_back(k);
            }
        }
        kept.swap(folded);
    }
    // A small second colour (below 12 % of the paint candidates) is a tinted reflection or a tiny decoration (the
    // Cop Car's olive glass tint at 7 %), not a livery colour: it is dropped and its pixels stay detail or join the
    // dominant paint per pixel.
    {
        std::vector<Kept> main;
        for (size_t i = 0; i < kept.size(); i++)
        {
            if (i > 0 && static_cast<float>(kept[i].mCount) < 0.12f * static_cast<float>(candidates.size()))
            {
                continue;
            }
            main.push_back(kept[i]);
        }
        kept.swap(main);
    }
    if (static_cast<int>(kept.size()) > kMaxSegments)
    {
        kept.resize(kMaxSegments);
    }
    if (kept.empty())
    {
        return true;
    }

    int segmentCount = static_cast<int>(kept.size());
    out.mCount = segmentCount;
    for (int s = 0; s < segmentCount; s++)
    {
        const float r = kept[static_cast<size_t>(s)].mRaw[0];
        const float g = kept[static_cast<size_t>(s)].mRaw[1];
        const float b = kept[static_cast<size_t>(s)].mRaw[2];
        Segment& segment = out.mSegments[s];
        segment.mRaw[0] = r;
        segment.mRaw[1] = g;
        segment.mRaw[2] = b;
        segment.mColour[0] = std::min(1.0f, r * options.mShade);
        segment.mColour[1] = std::min(1.0f, g * options.mShade);
        segment.mColour[2] = std::min(1.0f, b * options.mShade);
        segment.mShare = 0.0f;
    }
    // Turn 960: the car's shared lacquer. Some sprites have a part the livery never recolours — the G4 Bank Van's
    // grey panels, the Cop Car's white sheets, the SWAT Van's pale bodywork (Options::mFixedMask, measured from
    // the style file's palettes: tools/cars/car_livery_fixed.py). Those pixels are not the livery's paint: they
    // never entered the clustering above, so it is the livery pixels alone that set the body colours, and the
    // fixed part becomes a lacquer segment of its own, flat, in the colour averaged from its own paint pixels —
    // never mixed with the body's lacquer ("części wspólne lakieruj oddzielnie"). A fixed pixel the class map
    // reads as glass, chrome, a lamp or trim is a fitting and stays detail art, like a stripe.
    if (options.mFixedMask && segmentCount < kMaxSegments)
    {
        std::vector<size_t> fixedMembers;
        std::vector<float> fixedLums;
        fixedMembers.reserve(count / 8);
        fixedLums.reserve(count / 8);
        for (size_t at = 0; at < count; at++)
        {
            if (options.mFixedMask[at] == 0 || !IsOpaque(pixels[at]) || edge[at])
            {
                continue;
            }
            if (options.mClassMap && MaterialIdOf(options.mClassMap[at]) != 0)
            {
                continue;
            }
            fixedMembers.push_back(at);
            fixedLums.push_back(
                Luma(Channel01(pixels[at], 0), Channel01(pixels[at], 1), Channel01(pixels[at], 2)));
        }
        if (fixedMembers.size() >= 24)
        {
            std::sort(fixedLums.begin(), fixedLums.end());
            const float trimLo = fixedLums[fixedLums.size() * 25 / 100];
            const float trimHi = fixedLums[fixedLums.size() * 85 / 100];
            float hueX = 0.0f, hueY = 0.0f, satSum = 0.0f, valSum = 0.0f, wSum = 0.0f;
            for (int pass = 0; pass < 2 && wSum <= 0.0f; pass++)
            {
                for (size_t m = 0; m < fixedMembers.size(); m++)
                {
                    const unsigned int p = pixels[fixedMembers[m]];
                    const float lum = Luma(Channel01(p, 0), Channel01(p, 1), Channel01(p, 2));
                    if (pass == 0 && (lum < trimLo || lum > trimHi))
                    {
                        continue;
                    }
                    const Sample sm = MakeSample(Channel01(p, 0), Channel01(p, 1), Channel01(p, 2));
                    const float wgt = sm.mSat * sm.mSat + 0.01f;
                    hueX += std::cos(sm.mHue) * wgt;
                    hueY += std::sin(sm.mHue) * wgt;
                    satSum += sm.mSat * wgt;
                    valSum += sm.mVal * wgt;
                    wSum += wgt;
                }
            }
            if (wSum > 0.0f)
            {
                float hue = std::atan2(hueY, hueX);
                if (hue < 0.0f)
                {
                    hue += 6.283185307f;
                }
                float raw[3] = {0.0f, 0.0f, 0.0f};
                HsvToRgb(hue, satSum / wSum, valSum / wSum, raw);
                Segment& fixed = out.mSegments[segmentCount];
                fixed.mRaw[0] = raw[0];
                fixed.mRaw[1] = raw[1];
                fixed.mRaw[2] = raw[2];
                fixed.mColour[0] = std::min(1.0f, raw[0] * options.mShade);
                fixed.mColour[1] = std::min(1.0f, raw[1] * options.mShade);
                fixed.mColour[2] = std::min(1.0f, raw[2] * options.mShade);
                fixed.mShare = 0.0f;
                segmentCount++;
                out.mCount = segmentCount;
            }
        }
    }
    if (getenv("REG2_3D_CARSEGDBG"))
    {
        fprintf(stderr, "[carseg] %dx%d candidates %zu segments %d:", w, h, candidates.size(), segmentCount);
        for (int s = 0; s < segmentCount; s++)
        {
            const Sample c = MakeSample(out.mSegments[s].mRaw[0], out.mSegments[s].mRaw[1],
                                        out.mSegments[s].mRaw[2]);
            fprintf(stderr, " #%d raw %.3f %.3f %.3f (h %.0f s %.2f v %.2f rs %.2f, %.1f%% cand)", s,
                    out.mSegments[s].mRaw[0], out.mSegments[s].mRaw[1], out.mSegments[s].mRaw[2],
                    c.mHue * 57.29578f, c.mSat, c.mVal, kept[static_cast<size_t>(s)].mRawSat,
                    100.0f * static_cast<float>(kept[static_cast<size_t>(s)].mCount) /
                        static_cast<float>(candidates.size()));
        }
        fprintf(stderr, "\n");
    }

    // Per-pixel labelling: a pixel is livery paint when it lies in one of the segments' hue/saturation neighbourhood
    // (any shade of the paint) and the class map does not call it glass, chrome or a lamp; everything else is art
    // detail. The segment's representative colour is the reference (the same one IsLiveryColour uses).
    std::vector<Sample> segSamples(static_cast<size_t>(segmentCount));
    for (int s = 0; s < segmentCount; s++)
    {
        segSamples[static_cast<size_t>(s)] =
            MakeSample(out.mSegments[s].mRaw[0], out.mSegments[s].mRaw[1], out.mSegments[s].mRaw[2]);
    }
    int labelCounts[kMaxSegments] = {0, 0, 0, 0};
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const unsigned int texel = pixels[at];
            if (!IsOpaque(texel))
            {
                continue;
            }
            if (edge[at])
            {
                continue;
            }
            const float r = Channel01(texel, 0), g = Channel01(texel, 1), b = Channel01(texel, 2);
            const float lum = Luma(r, g, b);
            if (lum < 0.07f)
            {
                out.mDetail[at] = 255;
                continue;
            }
            const Sample s = MakeSample(r, g, b);
            int best = -1;
            float bestDist = 0.0f;
            for (int seg = 0; seg < segmentCount; seg++)
            {
                const Sample& segSample = segSamples[static_cast<size_t>(seg)];
                const float dist = LiveryDistance(s, segSample);
                // Paint of the segment's hue/saturation in any shade, or the artist's gloss on that paint (a
                // brighter, paler step of the same hue: the van's light-blue roof highlights, which the material
                // model reads as glass reflections).
                const bool highlight = IsHighlightOf(s, segSample);
                bool accept = dist < 1.15f || highlight;
                // Turn 861: the gloss step is not paint on a pixel the material model reads as glass. The glare
                // and the bright reflections on a windscreen lie on the paint->white line too, so `highlight` took
                // them into the lacquer and the windows came out body-coloured (853 glass pixels over the fleet,
                // every one of them material 1 glass, paint weight 0). A glass pixel is still paint when its colour
                // is practically the segment's own (the material model leaning to glass on a painted flank) or the
                // model itself reads plenty of paint there.
                bool highlightPaint = highlight;
                if (options.mClassMap)
                {
                    const unsigned int cls = options.mClassMap[at];
                    const float paintProb = static_cast<float>(ByteOf(cls, 1)) * (1.0f / 255.0f);
                    const float glassProb = static_cast<float>(ByteOf(cls, 0)) * (1.0f / 255.0f);
                    const int material = MaterialIdOf(cls);
                    const bool glassClass = isClassGlass(at);
                    highlightPaint = highlight && !glassClass && !isBeacon(at);
                    accept = dist < 1.15f || highlightPaint;
                    // A colour that matches a segment very closely (or a clear gloss step of its hue) is livery
                    // paint even when the material model leaned towards glass/trim (the Cop Car's dark blue flanks
                    // were read as glass reflections and left the pale roof colour as the side); lamps and chrome
                    // stay details unless the model itself calls them paint.
                    const bool strong = dist < 0.40f || highlightPaint;
                    const bool hardVeto = material == 2 || material >= 5 || glassProb > 0.72f;
                    const bool softVeto = glassClass || material == 1 || material == 3 || glassProb > 0.5f;
                    if (hardVeto && paintProb < 0.80f && !highlightPaint)
                    {
                        accept = false;
                    }
                    else if (softVeto && !strong && paintProb < 0.60f)
                    {
                        accept = false;
                    }
                }
                if (!accept)
                {
                    continue;
                }
                const float rank = highlightPaint && dist >= 1.15f ? 1.15f : dist;
                if (best < 0 || rank < bestDist)
                {
                    best = seg;
                    bestDist = rank;
                }
            }
            if (best >= 0)
            {
                out.mLabel[at] = static_cast<unsigned char>(best);
                out.mPaint[at] = 255;
                labelCounts[best]++;
            }
            else
            {
                out.mDetail[at] = 255;
            }
        }
    }
    // Gloss folding (turn 812): the artist's reflected light on a panel is the paint itself lightened — the big
    // pale sheen ovals on the Shark's, the Sports Limousine's and the Aniston's roof and bonnet are the same hue
    // and saturation as the paint, only brighter, with a soft ramp around their rim. The class map reads them as
    // lamps or glass and vetoes them into details (material 6), so the lacquer never covers them and they show on
    // the model as pale blotches. Fold such a patch back into the lacquer: a connected run of detail pixels that
    // is clearly brighter than its segment, keeps its hue (within 0.62 rad) and its saturation (0.62..1.30x — a
    // bright paint's sheen washes out towards white, the Taxi's yellow turning pale, so the paint stays the same
    // colour only lighter), is a patch (at least 24 pixels) and has a soft rim (at least 36 % of the opaque pixels
    // around it are mid-tones between the paint and the patch). Neutral colours — the chrome trim, the white
    // stripes, roundels and panels (saturation under 0.15), which is what the metal ornaments are — never enter;
    // an object of its own colour (the Ice-Cream Van's cone, saturation 1.7x) fails too, and the ridge pass below
    // still promotes any seam inside a folded patch. Turn 822: a patch whose rim is half paint and half glass or
    // outline (the Romero's boot band, the strip between its rear panes) is taken when it is thick and sits on
    // lit paint, and every accepted fold then absorbs the washed-out detail pixels beside it.
    std::vector<unsigned char> glossFold(count, 0);
    std::vector<unsigned char> glossInPatch(count, 0);
    // What was plain paint before any folding started: the wash-out guard below reads this, not the live map, so
    // folding one row does not make the next row look like an edge.
    std::vector<unsigned char> glossFlat(count, 0);
    for (size_t at = 0; at < count; at++)
    {
        glossFlat[at] = (IsOpaque(pixels[at]) && out.mDetail[at] == 0) ? 1 : 0;
    }
    // A fold absorbs the washed-out continuation of the same highlight: detail pixels next to it that lie on the
    // line from the segment's colour to white (the Romero's boot band is a near-white line right beside its warm
    // sheen). `grow` holds the pixels already folded (the seeds, then the absorbed ones); every pixel the BFS
    // takes is written back as lacquer at once so a second call after the ridge pass sees them. Pure white sits
    // at the end of that line (t = 1) and is excluded, so a white stripe or a checker square is not swallowed.
    // `forcedSeg` names the segment for seeds that carry no label yet (a fresh patch); below zero means each
    // seed keeps its own label.
    const auto foldWashOut = [&](std::vector<size_t>& grow, int forcedSeg) -> void
    {
        for (size_t m = 0; m < grow.size(); m++)
        {
            const size_t at = grow[m];
            const int seg = forcedSeg >= 0 ? forcedSeg : static_cast<int>(out.mLabel[at]);
            glossInPatch[at] = 1;
            if (glossFold[at] || seg >= segmentCount)
            {
                continue;
            }
            out.mLabel[at] = static_cast<unsigned char>(seg);
            out.mPaint[at] = 255;
            out.mDetail[at] = 0;
            glossFold[at] = 1;
            labelCounts[seg]++;
        }
        for (size_t head = 0; head < grow.size(); head++)
        {
            const size_t at = grow[head];
            const int seg = static_cast<int>(out.mLabel[at]);
            if (seg >= segmentCount)
            {
                continue;
            }
            const Sample& segSample = segSamples[static_cast<size_t>(seg)];
            const float d[3] = {1.0f - segSample.mR, 1.0f - segSample.mG, 1.0f - segSample.mB};
            const float dn = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            if (dn <= 0.02f)
            {
                continue;
            }
            const int x = static_cast<int>(at % static_cast<size_t>(w));
            const int y = static_cast<int>(at / static_cast<size_t>(w));
            for (int dy = -1; dy <= 1; dy++)
            {
                for (int dx = -1; dx <= 1; dx++)
                {
                    const int nx2 = x + dx, ny2 = y + dy;
                    if (nx2 < 0 || nx2 >= w || ny2 < 0 || ny2 >= h)
                    {
                        continue;
                    }
                    const size_t nb = static_cast<size_t>(ny2) * static_cast<size_t>(w) + static_cast<size_t>(nx2);
                    if (glossInPatch[nb] || out.mLabel[nb] < segmentCount || out.mDetail[nb] == 0 ||
                        !IsOpaque(pixels[nb]) || isClassGlass(nb) || isBeacon(nb))
                    {
                        continue;
                    }
                    // The wash-out is the fringe the sheen fades through, not a band of its own: a pixel a stripe
                    // wide has its two sideways neighbours in the stripe too. Take the edge only — at least two of
                    // the four orthogonal neighbours are already paint (or the fold) — so a white stripe beside a
                    // folded sheen keeps its body (the brown car with lavender stripes, 56x64, lost both roof
                    // stripes before this test).
                    {
                        int flat = 0;
                        const int ox[4] = {1, -1, 0, 0};
                        const int oy[4] = {0, 0, 1, -1};
                        for (int k = 0; k < 4; k++)
                        {
                            const int tx = nx2 + ox[k], ty = ny2 + oy[k];
                            if (tx < 0 || tx >= w || ty < 0 || ty >= h)
                            {
                                continue;
                            }
                            const size_t tn = static_cast<size_t>(ty) * static_cast<size_t>(w) +
                                              static_cast<size_t>(tx);
                            if (glossFlat[tn])
                            {
                                flat++;
                            }
                        }
                        if (flat < 2)
                        {
                            continue;
                        }
                    }
                    const float pr = Channel01(pixels[nb], 0), pg = Channel01(pixels[nb], 1),
                                pb = Channel01(pixels[nb], 2);
                    const float v[3] = {pr - segSample.mR, pg - segSample.mG, pb - segSample.mB};
                    const float t = (v[0] * d[0] + v[1] * d[1] + v[2] * d[2]) / dn;
                    if (t < 0.20f || t > 0.99f)
                    {
                        continue;
                    }
                    const float res2 = (v[0] - t * d[0]) * (v[0] - t * d[0]) +
                                       (v[1] - t * d[1]) * (v[1] - t * d[1]) +
                                       (v[2] - t * d[2]) * (v[2] - t * d[2]);
                    if (res2 > 0.15f * 0.15f)
                    {
                        continue;
                    }
                    glossInPatch[nb] = 1;
                    out.mLabel[nb] = static_cast<unsigned char>(seg);
                    out.mPaint[nb] = 255;
                    out.mDetail[nb] = 0;
                    glossFold[nb] = 1;
                    labelCounts[seg]++;
                    grow.push_back(nb);
                }
            }
        }
    };
    {
        std::vector<unsigned char> gloss(count, 0);
        std::vector<unsigned char> glossSeg(count, 0);
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (out.mLabel[at] < segmentCount || out.mDetail[at] == 0 || !IsOpaque(pixels[at]) || edge[at])
                {
                    continue;
                }
                const Sample s = MakeSample(Channel01(pixels[at], 0), Channel01(pixels[at], 1),
                                            Channel01(pixels[at], 2));
                if (s.mSat < 0.15f || isClassGlass(at) || isBeacon(at))
                {
                    continue;
                }
                int bestSeg = -1;
                float bestDistance = 0.0f;
                for (int seg = 0; seg < segmentCount; seg++)
                {
                    const Sample& segSample = segSamples[static_cast<size_t>(seg)];
                    float dh = std::fabs(s.mHue - segSample.mHue);
                    if (dh > 3.14159265f)
                    {
                        dh = 6.283185307f - dh;
                    }
                    const float satRatio = s.mSat / std::max(0.05f, segSample.mSat);
                    if (dh >= 0.62f || satRatio < 0.62f || satRatio > 1.30f || s.mVal <= segSample.mVal * 1.08f)
                    {
                        continue;
                    }
                    const float d = LiveryDistance(s, segSample);
                    if (bestSeg < 0 || d < bestDistance)
                    {
                        bestSeg = seg;
                        bestDistance = d;
                    }
                }
                if (bestSeg >= 0)
                {
                    gloss[at] = 1;
                    glossSeg[at] = static_cast<unsigned char>(bestSeg);
                }
            }
        }
        constexpr int kGlossMinPixels = 24;
        constexpr float kGlossMinMidRim = 0.36f;
        // Turn 832: two more ways a patch is the artist's sheen rather than an object — a patch of at least 24 px
        // that fades into the paint over a fifth of its rim (kGlossMinFadeRim), and a patch of any size from 4 px
        // that is only a modest lightening of the paint (kGlossModestLight) beside a rim that is not a dark outline.
        // Both are spelled out where they are applied, below.
        constexpr float kGlossMinFadeRim = 0.20f;
        constexpr int kGlossMinModest = 4;
        constexpr double kGlossModestLight = 1.50;
        constexpr float kGlossModestMaxRim = 0.50f;
        std::vector<unsigned char> seen(count, 0);
        std::vector<int> stack;
        for (size_t start = 0; start < count; start++)
        {
            if (!gloss[start] || seen[start])
            {
                continue;
            }
            stack.clear();
            stack.push_back(static_cast<int>(start));
            seen[start] = 1;
            std::vector<size_t> members;
            while (!stack.empty())
            {
                const size_t at = static_cast<size_t>(stack.back());
                stack.pop_back();
                members.push_back(at);
                const int x = static_cast<int>(at % static_cast<size_t>(w));
                const int y = static_cast<int>(at / static_cast<size_t>(w));
                for (int dy = -1; dy <= 1; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx2 = x + dx, ny2 = y + dy;
                        if (nx2 < 0 || nx2 >= w || ny2 < 0 || ny2 >= h)
                        {
                            continue;
                        }
                        const size_t nb =
                            static_cast<size_t>(ny2) * static_cast<size_t>(w) + static_cast<size_t>(nx2);
                        if (gloss[nb] && !seen[nb])
                        {
                            seen[nb] = 1;
                            stack.push_back(static_cast<int>(nb));
                        }
                    }
                }
            }
            if (static_cast<int>(members.size()) < kGlossMinModest)
            {
                continue;
            }
            // Soft rim: the opaque pixels just outside the patch are the paint's own brighter ramp, not the dark
            // paint or an outline.
            double blobLum = 0.0, baseLum = 0.0;
            int baseCount = 0;
            for (size_t m = 0; m < members.size(); m++)
            {
                const size_t at = members[m];
                blobLum += Luma(Channel01(pixels[at], 0), Channel01(pixels[at], 1), Channel01(pixels[at], 2));
                const Sample& segSample = segSamples[glossSeg[at]];
                baseLum += Luma(segSample.mR, segSample.mG, segSample.mB);
                baseCount++;
            }
            blobLum /= static_cast<double>(members.size());
            baseLum /= static_cast<double>(baseCount > 0 ? baseCount : 1);
            const double midLum = baseLum + 0.45 * (blobLum - baseLum);
            int rimCount = 0, rimMid = 0, rimPaint = 0;
            for (size_t m = 0; m < members.size(); m++)
            {
                const size_t at = members[m];
                const int x = static_cast<int>(at % static_cast<size_t>(w));
                const int y = static_cast<int>(at / static_cast<size_t>(w));
                for (int dy = -1; dy <= 1; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx2 = x + dx, ny2 = y + dy;
                        if (nx2 < 0 || nx2 >= w || ny2 < 0 || ny2 >= h)
                        {
                            continue;
                        }
                        const size_t nb =
                            static_cast<size_t>(ny2) * static_cast<size_t>(w) + static_cast<size_t>(nx2);
                        if (gloss[nb] || !IsOpaque(pixels[nb]))
                        {
                            continue;
                        }
                        rimCount++;
                        const float lum =
                            Luma(Channel01(pixels[nb], 0), Channel01(pixels[nb], 1), Channel01(pixels[nb], 2));
                        if (static_cast<double>(lum) > midLum)
                        {
                            rimMid++;
                        }
                        if (out.mLabel[nb] < segmentCount)
                        {
                            rimPaint++;
                        }
                    }
                }
            }
            const float rimShare =
                rimCount > 0 ? static_cast<float>(rimMid) / static_cast<float>(rimCount) : 0.0f;
            const bool big = static_cast<int>(members.size()) >= kGlossMinPixels;
            const bool softRim = big && rimShare >= kGlossMinMidRim;
            // Turn 832: a patch that fades into the paint over a fifth of its rim is the same sheen drawn tighter
            // (the Taxi's bonnet and boot glows, the pale bar along a bonnet's top edge); a drawn object sits on a
            // dark outline instead — the skull emblem 0.00, the crane boom line 0.04, the Hot Dog's mustard 0.14.
            const bool fadeRim = big && rimShare >= kGlossMinFadeRim;
            // Turn 832: a patch that is only a modest lightening of the paint (mean luminance within 1.5x of the
            // segment's, and a rim that is not a dark outline) is shading rather than a colour, whatever its size —
            // the small sheen specks a sprite's corners keep (the Taxi's 22/19/15/11 px).
            const bool modest =
                blobLum <= kGlossModestLight * baseLum && rimShare <= kGlossModestMaxRim;
            // Turn 868: a bright patch the paint surrounds on every side is the artist's sheen drawn inside a
            // panel, not an object sitting on it — the Pickup's bonnet chevrons, the Meteor's bonnet oval, the
            // Beamer's nose marks (14–22 px patches 2.4–2.7× brighter than their paint, rim 100 % paint: no
            // outline, no glass, no other material round them). Those were rejected by the rim tests because
            // the paint around them is the dark side of the shading, and they showed on the flat lacquer as
            // gold blobs ("piksele z dupy na masce"). A lamp, a grille, an emblem sits on its own dark outline
            // or against glass / the silhouette, so its rim is not all paint.
            const bool closedPaint = members.size() <= 32 && rimCount >= 6 && rimPaint >= 0.80 * rimCount &&
                                     blobLum >= 1.45 * baseLum;
            // Black-and-white edge highlights (the Romero's boot band and the strip between its rear panes) are a
            // solid patch painted over already-lit paint: their rim is half paint and half glass or outline, so the
            // soft-rim share falls under the threshold, yet the patch is thick (has interior) and the paint around
            // it is clearly lit — the artist put the sheen on a lit panel. The Hot Dog's mustard squiggle is thick
            // too, but it sits on the plain (dark) bun, so the lit-paint test keeps it an object.
            bool solidOnLitPaint = false;
            float dbgThick = 0.0f;
            float dbgLit = 0.0f;
            if (!softRim && big)
            {
                int thick = 0;
                for (size_t m = 0; m < members.size(); m++)
                {
                    const size_t at = members[m];
                    const int x = static_cast<int>(at % static_cast<size_t>(w));
                    const int y = static_cast<int>(at / static_cast<size_t>(w));
                    bool interior = true;
                    for (int dy = -1; dy <= 1 && interior; dy++)
                    {
                        for (int dx = -1; dx <= 1 && interior; dx++)
                        {
                            if (dx == 0 && dy == 0)
                            {
                                continue;
                            }
                            const int nx2 = x + dx, ny2 = y + dy;
                            const size_t nb = static_cast<size_t>(ny2 < 0 ? 0 : (ny2 >= h ? h - 1 : ny2)) *
                                                  static_cast<size_t>(w) +
                                              static_cast<size_t>(nx2 < 0 ? 0 : (nx2 >= w ? w - 1 : nx2));
                            if (!gloss[nb] || glossSeg[nb] != glossSeg[at])
                            {
                                interior = false;
                            }
                        }
                    }
                    if (interior)
                    {
                        thick++;
                    }
                }
                const float thickFrac = static_cast<float>(thick) / static_cast<float>(members.size());
                dbgThick = thickFrac;
                if (thickFrac >= 0.05f)
                {
                    std::vector<float> near;
                    near.reserve(members.size() * 8);
                    for (size_t m = 0; m < members.size(); m++)
                    {
                        const size_t at = members[m];
                        const int x = static_cast<int>(at % static_cast<size_t>(w));
                        const int y = static_cast<int>(at / static_cast<size_t>(w));
                        for (int dy = -2; dy <= 2; dy++)
                        {
                            for (int dx = -2; dx <= 2; dx++)
                            {
                                const int nx2 = x + dx, ny2 = y + dy;
                                if (nx2 < 0 || nx2 >= w || ny2 < 0 || ny2 >= h)
                                {
                                    continue;
                                }
                                const size_t nb =
                                    static_cast<size_t>(ny2) * static_cast<size_t>(w) + static_cast<size_t>(nx2);
                                if (gloss[nb] || out.mLabel[nb] >= segmentCount || !IsOpaque(pixels[nb]))
                                {
                                    continue;
                                }
                                near.push_back(Luma(Channel01(pixels[nb], 0), Channel01(pixels[nb], 1),
                                                    Channel01(pixels[nb], 2)));
                            }
                        }
                    }
                    if (!near.empty())
                    {
                        std::sort(near.begin(), near.end());
                        const float localPaint = near[near.size() / 2];
                        dbgLit = localPaint / std::max(1e-4f, static_cast<float>(baseLum));
                        if (localPaint >= 1.30f * static_cast<float>(baseLum))
                        {
                            solidOnLitPaint = true;
                        }
                    }
                }
            }
            if (getenv("REG2_3D_CARGLOSSDBG"))
            {
                const size_t at0 = members[0];
                const char* pVerdict = "rejected";
                if (softRim)
                {
                    pVerdict = "soft rim";
                }
                else if (fadeRim)
                {
                    pVerdict = "fade rim";
                }
                else if (solidOnLitPaint)
                {
                    pVerdict = "lit paint";
                }
                else if (modest)
                {
                    pVerdict = "modest";
                }
                fprintf(stderr, "[cargloss] %dx%d %zu px at (%d,%d) seg %d rim %.2f thick %.2f lit %.2f light %.2f -> %s\n",
                        w, h, members.size(), static_cast<int>(at0 % static_cast<size_t>(w)),
                        static_cast<int>(at0 / static_cast<size_t>(w)), static_cast<int>(glossSeg[at0]),
                        static_cast<double>(rimShare), static_cast<double>(dbgThick), static_cast<double>(dbgLit),
                        blobLum / std::max(1e-4, baseLum), pVerdict);
            }
            if (!softRim && !fadeRim && !solidOnLitPaint && !modest && !closedPaint)
            {
                continue;
            }
            foldWashOut(members, glossSeg[members[0]]);
        }
    }
    // Structural detail: the thin lines the artist drew inside a lacquered panel — the Van's roof ribs, the
    // Tanker's hatch rings and the box panel seam, the Container's corrugation, the armoured plates of the
    // Pacifier — are shade steps of the paint itself, so the labelling above reads them as paint and the sheet
    // would lacquer them flat. A ridge test marks them: the pixel differs from the symmetric pair of its
    // neighbours while that pair agrees with itself, and the run of such pixels is at least a few pixels long
    // (shorter runs are the palette's dither, which stays paint so the panel remains even). Only interior paint
    // pixels take part, so the border against glass, trim and the outline does not read as a seam. A second,
    // stricter pass at reach 2 grows the marked lines into bands two or three pixels wide (the Tanker's hatch
    // ring, a thick seam) without turning the whole dithered art of a Container into detail. A pixel the gloss
    // pass just folded is not paint for this test — its bright sheen would otherwise read as a seam ridge and be
    // promoted straight back to detail (the Romero's folded boot band).
    {
        std::vector<unsigned char> ridge(count, 0);
        const auto isRidgePaint = [&](size_t at) -> bool {
            return out.mLabel[at] < segmentCount && !glossFold[at];
        };
        const auto interiorPaint = [&](int x, int y) -> bool {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!isRidgePaint(at))
            {
                return false;
            }
            int paintNeighbours = 0;
            for (int dy = -1; dy <= 1; dy++)
            {
                for (int dx = -1; dx <= 1; dx++)
                {
                    if (dx == 0 && dy == 0)
                    {
                        continue;
                    }
                    const size_t nb =
                        static_cast<size_t>(y + dy) * static_cast<size_t>(w) + static_cast<size_t>(x + dx);
                    if (isRidgePaint(nb))
                    {
                        paintNeighbours++;
                    }
                }
            }
            return paintNeighbours >= 7;
        };
        // Whether the pixel at (x, y) is a ridge across the given reach: a pair of paint pixels `reach` steps away
        // on both sides, agreeing with each other (pairAgree of their difference) and both brighter or both darker
        // than the pixel itself.
        const auto ridgeAcross = [&](int x, int y, int reach, float pairAgree, float relThreshold) -> bool {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const float probe = Luma(Channel01(pixels[at], 0), Channel01(pixels[at], 1), Channel01(pixels[at], 2));
            static const int kAxis[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
            for (int a = 0; a < 4; a++)
            {
                const int dx = kAxis[a][0], dy = kAxis[a][1];
                const size_t atA = static_cast<size_t>(y - dy * reach) * static_cast<size_t>(w) +
                                   static_cast<size_t>(x - dx * reach);
                const size_t atB = static_cast<size_t>(y + dy * reach) * static_cast<size_t>(w) +
                                   static_cast<size_t>(x + dx * reach);
                if (!isRidgePaint(atA) || !isRidgePaint(atB))
                {
                    continue;
                }
                const float la =
                    Luma(Channel01(pixels[atA], 0), Channel01(pixels[atA], 1), Channel01(pixels[atA], 2));
                const float lb =
                    Luma(Channel01(pixels[atB], 0), Channel01(pixels[atB], 1), Channel01(pixels[atB], 2));
                const float mean = 0.5f * (la + lb);
                const float dev = std::fabs(probe - mean);
                if (dev <= std::max(0.05f, relThreshold * mean) || std::fabs(la - lb) > pairAgree * dev)
                {
                    continue;
                }
                if ((la - probe) * (lb - probe) <= 0.0f)
                {
                    continue;
                }
                return true;
            }
            return false;
        };
        for (int y = 1; y < h - 1; y++)
        {
            for (int x = 1; x < w - 1; x++)
            {
                if (interiorPaint(x, y) && ridgeAcross(x, y, 1, 0.7f, 0.12f))
                {
                    ridge[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = 1;
                }
            }
        }
        // Second pass: a band two or three pixels wide (the Tanker's hatch ring, a thick seam). Its two walls agree
        // closely and the band stands out of the panel more strongly than the dither noise of a corrugated
        // Container does, so the threshold is higher here.
        std::vector<unsigned char> thick = ridge;
        for (int y = 2; y < h - 2; y++)
        {
            for (int x = 2; x < w - 2; x++)
            {
                const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (ridge[at])
                {
                    continue;
                }
                if (interiorPaint(x, y) && ridgeAcross(x, y, 2, 0.35f, 0.16f))
                {
                    thick[at] = 1;
                }
            }
        }
        ridge.swap(thick);
        // Connected components over the candidate pixels: a seam is a run, a dither speck is one or two pixels.
        constexpr int kRidgeMinPixels = 5;
        std::vector<int> stack;
        std::vector<unsigned char> seen(count, 0);
        for (size_t start = 0; start < count; start++)
        {
            if (!ridge[start] || seen[start])
            {
                continue;
            }
            stack.clear();
            stack.push_back(static_cast<int>(start));
            seen[start] = 1;
            std::vector<size_t> members;
            while (!stack.empty())
            {
                const size_t at = static_cast<size_t>(stack.back());
                stack.pop_back();
                members.push_back(at);
                const int x = static_cast<int>(at % static_cast<size_t>(w));
                const int y = static_cast<int>(at / static_cast<size_t>(w));
                for (int dy = -1; dy <= 1; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx2 = x + dx, ny2 = y + dy;
                        if (nx2 < 0 || nx2 >= w || ny2 < 0 || ny2 >= h)
                        {
                            continue;
                        }
                        const size_t nb = static_cast<size_t>(ny2) * static_cast<size_t>(w) +
                                          static_cast<size_t>(nx2);
                        if (ridge[nb] && !seen[nb])
                        {
                            seen[nb] = 1;
                            stack.push_back(static_cast<int>(nb));
                        }
                    }
                }
            }
            if (static_cast<int>(members.size()) < kRidgeMinPixels)
            {
                continue;
            }
            for (size_t m = 0; m < members.size(); m++)
            {
                const size_t at = members[m];
                const int label = out.mLabel[at];
                if (label < segmentCount)
                {
                    labelCounts[label]--;
                }
                out.mLabel[at] = 255;
                out.mPaint[at] = 0;
                out.mDetail[at] = 255;
            }
        }
    }
    // The ridge pass can promote the last pale wash-out pixel beside a folded patch (its bright folded neighbour
    // now reads as a seam wall — the Romero's boot band left two such pixels). Absorb those once more, from the
    // folded patches outwards, so no light speck stays on the lacquer.
    {
        std::vector<size_t> refill;
        for (size_t at = 0; at < count; at++)
        {
            if (glossFold[at])
            {
                refill.push_back(at);
            }
        }
        if (!refill.empty())
        {
            foldWashOut(refill, -1);
        }
    }
    // A glint is not a detail. The artist's light on the bodywork — a tiny bright island closed inside a panel
    // ("pojedyncze jasne pixele", below) or a larger bright patch that is still a shade of the panel's own paint
    // ("jasniejsze plamy", (b) below: the Aniston's lit bonnet contour and bumper strip, the G4 Bank Van's white
    // roof patch) — makes a bright blob on the flat lacquer on the 16x sheet. Such islands are folded into the
    // panel's segment; glass, lamps, chrome, stripes of another colour and anything bigger keep their detail.
    {
        std::vector<unsigned char> seen(count, 0);
        std::vector<size_t> stack;
        std::vector<size_t> members;
        for (size_t start = 0; start < count; start++)
        {
            if (out.mDetail[start] == 0 || seen[start] || !IsOpaque(pixels[start]))
            {
                continue;
            }
            stack.clear();
            stack.push_back(start);
            seen[start] = 1;
            members.clear();
            while (!stack.empty())
            {
                const size_t at = stack.back();
                stack.pop_back();
                members.push_back(at);
                const int x = static_cast<int>(at % static_cast<size_t>(w));
                const int y = static_cast<int>(at / static_cast<size_t>(w));
                for (int dy = -1; dy <= 1; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx2 = x + dx, ny2 = y + dy;
                        if (nx2 < 0 || nx2 >= w || ny2 < 0 || ny2 >= h)
                        {
                            continue;
                        }
                        const size_t nb = static_cast<size_t>(ny2) * static_cast<size_t>(w) + static_cast<size_t>(nx2);
                        if (out.mDetail[nb] != 0 && IsOpaque(pixels[nb]) && !seen[nb])
                        {
                            seen[nb] = 1;
                            stack.push_back(nb);
                        }
                    }
                }
            }
            // Turn 861: an island the material model reads as glass is a window glint, not a paint highlight.
            if (members.size() <= 64)
            {
                size_t glassMembers = 0;
                for (size_t m = 0; m < members.size(); m++)
                {
                    if (isClassGlass(members[m]) || isBeacon(members[m]))
                    {
                        glassMembers++;
                    }
                }
                if (glassMembers * 2 > members.size())
                {
                    continue;
                }
            }
            // Count the paint panels the island borders (the silhouette outline, still unlabelled, is not paint) and
            // whether it is closed inside one panel.
            int labCount[kMaxSegments] = {0, 0, 0, 0};
            bool closed = true;
            for (size_t m = 0; m < members.size(); m++)
            {
                const int x = static_cast<int>(members[m] % static_cast<size_t>(w));
                const int y = static_cast<int>(members[m] / static_cast<size_t>(w));
                for (int dy = -1; dy <= 1; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx2 = x + dx, ny2 = y + dy;
                        if (nx2 < 0 || nx2 >= w || ny2 < 0 || ny2 >= h)
                        {
                            closed = false;
                            continue;
                        }
                        const size_t nb = static_cast<size_t>(ny2) * static_cast<size_t>(w) + static_cast<size_t>(nx2);
                        if (!IsOpaque(pixels[nb]))
                        {
                            closed = false;
                            continue;
                        }
                        if (out.mDetail[nb] != 0)
                        {
                            continue;
                        }
                        const int lab = out.mLabel[nb];
                        if (lab >= segmentCount)
                        {
                            closed = false;
                            continue;
                        }
                        labCount[lab]++;
                    }
                }
            }
            int plab = -1;
            for (int s = 0; s < segmentCount; s++)
            {
                if (labCount[s] > 0 && (plab < 0 || labCount[s] > labCount[plab]))
                {
                    plab = s;
                }
            }
            if (plab < 0)
            {
                continue;
            }
            const Sample seg = segSamples[static_cast<size_t>(plab)];
            const float segLum = Luma(seg.mR, seg.mG, seg.mB);
            const float segSat = seg.mSat;
            // (a) Turn 849: a tiny island closed inside one panel, >= 20 % brighter and no more saturated than it.
            bool glint = members.size() <= 3 && closed;
            for (size_t m = 0; m < members.size() && glint; m++)
            {
                const unsigned int p = pixels[members[m]];
                const float r = Channel01(p, 0), g = Channel01(p, 1), b = Channel01(p, 2);
                const float lum = Luma(r, g, b);
                const float hi = std::max(r, std::max(g, b));
                const float lo = std::min(r, std::min(g, b));
                const float sat = hi > 1e-4f ? (hi - lo) / hi : 0.0f;
                if (lum < segLum * 1.20f || sat > std::max(segSat, 0.05f) * 1.05f + 0.05f)
                {
                    glint = false;
                }
            }
            // (b) Turn 850: a larger bright island that is still a shade of the panel's own paint — the artist's
            // lit bodywork (the Aniston's light bonnet contour, the white bumper strip across its front, the
            // G4 Bank Van's white roof patch). "Jasniejsze plamy": the lacquer is the paint at the 0.80 shade, so
            // a detail pixel that is the paint itself (or lighter, or near-white) reads as a bright stain on it.
            // Mean colour of the island: same hue as the panel (within 0.15 rad, hue ignored on near-neutrals),
            // saturation 0.80..1.20x the panel's, luminance 0.95..1.60x the panel's — or every pixel near-white
            // (saturation <= 0.18 and at least 25 % brighter). Up to 64 px; glass, lamps, chrome, stripes of
            // another colour and anything larger keep their detail.
            bool lightPatch = false;
            if (!glint && members.size() <= 64)
            {
                float mr = 0.0f, mg = 0.0f, mb = 0.0f;
                bool everyWhite = true;
                for (size_t m = 0; m < members.size(); m++)
                {
                    const unsigned int p = pixels[members[m]];
                    const float r = Channel01(p, 0), g = Channel01(p, 1), b = Channel01(p, 2);
                    mr += r;
                    mg += g;
                    mb += b;
                    const float hi = std::max(r, std::max(g, b));
                    const float lo = std::min(r, std::min(g, b));
                    const float sat = hi > 1e-4f ? (hi - lo) / hi : 0.0f;
                    if (sat > 0.18f || Luma(r, g, b) < segLum * 1.25f)
                    {
                        everyWhite = false;
                    }
                }
                const float inv = 1.0f / static_cast<float>(members.size());
                mr *= inv;
                mg *= inv;
                mb *= inv;
                const Sample mean = MakeSample(mr, mg, mb);
                float dh = std::fabs(mean.mHue - seg.mHue);
                if (dh > 3.14159265f)
                {
                    dh = 6.283185307f - dh;
                }
                const float satRatio = mean.mSat / std::max(0.05f, segSat);
                const float lumRatio = Luma(mr, mg, mb) / std::max(0.05f, segLum);
                const bool hueOk = std::min(mean.mSat, segSat) < 0.08f || dh <= 0.15f;
                const bool shade = hueOk && satRatio >= 0.80f && satRatio <= 1.20f && lumRatio >= 0.95f &&
                                   lumRatio <= 1.60f;
                lightPatch = shade || everyWhite;
            }
            if (!glint && !lightPatch)
            {
                continue;
            }
            for (size_t m = 0; m < members.size(); m++)
            {
                const size_t at = members[m];
                out.mLabel[at] = static_cast<unsigned char>(plab);
                out.mPaint[at] = 255;
                out.mDetail[at] = 0;
                glossFold[at] = 1;
                labelCounts[plab]++;
            }
        }
    }
    for (int s = 0; s < segmentCount; s++)
    {
        out.mSegments[s].mShare =
            static_cast<float>(labelCounts[s]) / static_cast<float>(std::max(1, opaqueCount));
    }

    // Fill label: nearest livery segment for every opaque pixel (multi-source BFS over the silhouette), so the
    // lacquer beside a detail / under the outline uses the colour that belongs to its own panel.
    std::vector<int> queue;
    queue.reserve(count);
    for (size_t at = 0; at < count; at++)
    {
        if (out.mLabel[at] < segmentCount)
        {
            out.mFillLabel[at] = out.mLabel[at];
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
        for (int k = 0; k < 4; k++)
        {
            if (nx[k] < 0 || nx[k] >= w || ny[k] < 0 || ny[k] >= h)
            {
                continue;
            }
            const size_t nb = static_cast<size_t>(ny[k]) * static_cast<size_t>(w) + static_cast<size_t>(nx[k]);
            if (!IsOpaque(pixels[nb]) || out.mFillLabel[nb] != 255)
            {
                continue;
            }
            out.mFillLabel[nb] = label;
            queue.push_back(static_cast<int>(nb));
        }
    }

    auto regionColour = [&](int id, float outRgb[3])
    {
        if (id >= 0 && id < segmentCount)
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
            for (int k = 0; k < band; k++)
            {
                const int xa = ClampI(xl + 1 + k, xl + 1, xr - 1);
                const int xb = ClampI(xr - 1 - k, xl + 1, xr - 1);
                // The outer columns are the lower body side (the flank); the inner ones reach up onto the roof
                // shoulder (the Medicar's cream there inside its red flank), so the outer columns weigh more.
                const int weight = band - k;
                for (int side = 0; side < 2; side++)
                {
                    const int x = side == 0 ? xa : xb;
                    const unsigned char label =
                        out.mLabel[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                    if (label < segmentCount)
                    {
                        counts[label] += weight;
                    }
                }
            }
        }
        int best = -1, bestCount = 0;
        for (int s = 0; s < segmentCount; s++)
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
    // The plan/top, front and rear regions: the body interior of each zone.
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
    out.mRoof[0] = out.mTop[0];
    out.mRoof[1] = out.mTop[1];
    out.mRoof[2] = out.mTop[2];
    if (getenv("REG2_3D_CARSEGDBG"))
    {
        fprintf(stderr,
                "[carseg] regions side #%d (%.3f %.3f %.3f) top #%d (%.3f %.3f %.3f) front #%d rear #%d; shares",
                out.mSideId, out.mSide[0], out.mSide[1], out.mSide[2], out.mTopId, out.mTop[0], out.mTop[1],
                out.mTop[2], out.mFrontId, out.mRearId);
        for (int s = 0; s < segmentCount; s++)
        {
            fprintf(stderr, " %.0f%%", out.mSegments[s].mShare * 100.0f);
        }
        fprintf(stderr, "\n");
    }
    // The silhouette ring — the dark 1-px outline the art wraps the body in — is neither a colour nor a detail: the
    // labelling leaves it with no label and no detail bit, so the car sheet kept its averaged art pixel and, once
    // the lacquer became one flat colour (turn 832), the ring read round the whole silhouette as a chain of pale
    // specks. Give it the lacquer of the segment beside it (the fill label, resolved above) for the sheet to paint.
    // Last step on purpose: the region picks and the shares above must read the real labels.
    for (size_t at = 0; at < count; at++)
    {
        if (out.mDetail[at] == 0 && out.mLabel[at] >= segmentCount && out.mFillLabel[at] < segmentCount)
        {
            out.mLabel[at] = out.mFillLabel[at];
            out.mPaint[at] = 255;
        }
    }
    // Turn 864: a window is not a decoration. The models wear their own glass panels (models.frag.glsl: only a
    // canopy's dome samples the plan, every other glass face keeps the material's tint), so the sprite's window
    // pixels were sharpened art landing on the bonnet and roof faces beside and beyond the pane — the Pickup's
    // cab, the Tank's, the Beamer's cockpit, the Minx's. Ignore the window: no detail, the panel's own lacquer
    // under the pane (the same fill label the silhouette ring uses). A window is the glass-class connected
    // component that runs across the body (at least 40 pixels, a row at least 35 % of the body's width): the
    // class map also reads small grey fittings as glass (the Fire Truck's hose reel, the vans' grilles), which are
    // art and stay. After the region picks and shares, which must still read the real labels.
    {
        const int bodyW = bx1 - bx0 + 1;
        std::vector<unsigned char> seen(count, 0);
        std::vector<int> members;
        members.reserve(256);
        std::vector<int> span(count, 0);
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                const size_t seed = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (seen[seed] || out.mDetail[seed] == 0 || out.mLabel[seed] < segmentCount ||
                    !isClassGlass(seed))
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
                    for (int k = 0; k < 4; k++)
                    {
                        if (nx[k] < 0 || nx[k] >= w || ny[k] < 0 || ny[k] >= h)
                        {
                            continue;
                        }
                        const size_t nb =
                            static_cast<size_t>(ny[k]) * static_cast<size_t>(w) + static_cast<size_t>(nx[k]);
                        if (seen[nb] || out.mDetail[nb] == 0 || out.mLabel[nb] < segmentCount ||
                            !isClassGlass(nb))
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
                for (size_t m = 0; m < members.size(); m++)
                {
                    const int row = members[m] / w;
                    const int run = ++span[static_cast<size_t>(row)];
                    if (run > widest)
                    {
                        widest = run;
                    }
                }
                for (size_t m = 0; m < members.size(); m++)
                {
                    span[static_cast<size_t>(members[m] / w)] = 0;
                }
                if (widest * 100 < 35 * bodyW)
                {
                    continue;
                }
                // Turn 878: a canopy is the whole greenhouse, not a window to ignore. Six sprites draw the cabin
                // as one glass blob (Beamer, Minx, Morton, Maurice, Arachnid, T-Rex) and their models wear that
                // band as their own roof texture: the glass component runs at least a quarter of the body's
                // length and is glass-bright — the Pickup's cargo bed reads as glass too (0.34 of the body long)
                // but it is dark, 0.60 of the paint's own luminance. A canopy stays detail: its colours are the
                // roof's, never the lacquer's.
                int rowMin = h, rowMax = -1;
                float lumSum = 0.0f, segLumSum = 0.0f;
                for (size_t m = 0; m < members.size(); m++)
                {
                    const size_t at = static_cast<size_t>(members[m]);
                    const int row = static_cast<int>(at / static_cast<size_t>(w));
                    rowMin = std::min(rowMin, row);
                    rowMax = std::max(rowMax, row);
                    lumSum += Luma(Channel01(pixels[at], 0), Channel01(pixels[at], 1), Channel01(pixels[at], 2));
                    const int fill = out.mFillLabel[at] < segmentCount ? out.mFillLabel[at] : 0;
                    segLumSum += Luma(out.mSegments[fill].mRaw[0], out.mSegments[fill].mRaw[1],
                                      out.mSegments[fill].mRaw[2]);
                }
                if ((rowMax - rowMin + 1) * 4 >= (by1 - by0 + 1) && lumSum >= 0.70f * segLumSum)
                {
                    // Turn 880: the band is the car's roof, not glass — the six cars draw their whole cabin as one
                    // folding roof (soft top), so the livery treats it as the roof it is: a livery segment of its
                    // own, lacquered flat in the colour averaged from the band's own pixels (never mixed with the
                    // body colour), and the sheet's roof tile wears the same colour. The band stops being glass
                    // detail: its pixels become that segment's lacquer.
                    std::vector<float> lums;
                    lums.reserve(members.size());
                    for (size_t m = 0; m < members.size(); m++)
                    {
                        const unsigned int p = pixels[static_cast<size_t>(members[m])];
                        lums.push_back(Luma(Channel01(p, 0), Channel01(p, 1), Channel01(p, 2)));
                    }
                    std::sort(lums.begin(), lums.end());
                    const float trimLo = lums[lums.size() * 25 / 100];
                    const float trimHi = lums[lums.size() * 85 / 100];
                    float hueX = 0.0f, hueY = 0.0f, satSum = 0.0f, valSum = 0.0f, wSum = 0.0f;
                    for (int pass = 0; pass < 2 && wSum <= 0.0f; pass++)
                    {
                        for (size_t m = 0; m < members.size(); m++)
                        {
                            const unsigned int p = pixels[static_cast<size_t>(members[m])];
                            const float lum = Luma(Channel01(p, 0), Channel01(p, 1), Channel01(p, 2));
                            if (pass == 0 && (lum < trimLo || lum > trimHi))
                            {
                                continue;
                            }
                            const Sample sm = MakeSample(Channel01(p, 0), Channel01(p, 1), Channel01(p, 2));
                            const float wgt = sm.mSat * sm.mSat + 0.01f;
                            hueX += std::cos(sm.mHue) * wgt;
                            hueY += std::sin(sm.mHue) * wgt;
                            satSum += sm.mSat * wgt;
                            valSum += sm.mVal * wgt;
                            wSum += wgt;
                        }
                    }
                    float raw[3] = {0.0f, 0.0f, 0.0f};
                    if (wSum > 0.0f)
                    {
                        float hue = std::atan2(hueY, hueX);
                        if (hue < 0.0f)
                        {
                            hue += 6.283185307f;
                        }
                        HsvToRgb(hue, satSum / wSum, valSum / wSum, raw);
                    }
                    if (out.mCount < kMaxSegments)
                    {
                        Segment& roof = out.mSegments[out.mCount];
                        roof.mRaw[0] = raw[0];
                        roof.mRaw[1] = raw[1];
                        roof.mRaw[2] = raw[2];
                        roof.mColour[0] = std::min(1.0f, raw[0] * options.mShade);
                        roof.mColour[1] = std::min(1.0f, raw[1] * options.mShade);
                        roof.mColour[2] = std::min(1.0f, raw[2] * options.mShade);
                        roof.mShare = static_cast<float>(members.size()) /
                                      static_cast<float>(std::max(1, opaqueCount));
                        for (size_t m = 0; m < members.size(); m++)
                        {
                            const size_t at = static_cast<size_t>(members[m]);
                            out.mLabel[at] = static_cast<unsigned char>(out.mCount);
                            out.mFillLabel[at] = static_cast<unsigned char>(out.mCount);
                            out.mPaint[at] = 255;
                            out.mDetail[at] = 0;
                        }
                        out.mRoof[0] = roof.mColour[0];
                        out.mRoof[1] = roof.mColour[1];
                        out.mRoof[2] = roof.mColour[2];
                        out.mCount++;
                        // Turn 881: the frame round the canopy is not art either. The sprite draws the soft top as
                        // a glass blob wrapped in a 2-5 px ring — the dark surround, the pale sheen along its top
                        // edge, the glint line across the rear deck — and every one of those pixels stayed detail
                        // art: sharpened, they landed round the flat roof as a chain of pale blobs (the T-Rex
                        // screenshot). Take the ring too, walking out from the band through detail pixels only, so
                        // the body's own art beyond the ring is untouched; the ring wears the body's lacquer (its
                        // fill label), which keeps the roof a clean band instead of a ragged fringe.
                        constexpr int kFrameReach = 6;
                        std::vector<int> frontier(members.begin(), members.end());
                        for (int step = 0; step < kFrameReach && !frontier.empty(); step++)
                        {
                            std::vector<int> next;
                            next.reserve(frontier.size() * 2);
                            for (size_t f = 0; f < frontier.size(); f++)
                            {
                                const int ax = frontier[f] % w;
                                const int ay = frontier[f] / w;
                                for (int dy = -1; dy <= 1; dy++)
                                {
                                    for (int dx = -1; dx <= 1; dx++)
                                    {
                                        const int nx = ax + dx;
                                        const int ny = ay + dy;
                                        if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                                        {
                                            continue;
                                        }
                                        const size_t nb = static_cast<size_t>(ny) * static_cast<size_t>(w) +
                                                          static_cast<size_t>(nx);
                                        if (out.mDetail[nb] == 0 || out.mLabel[nb] < segmentCount ||
                                            out.mFillLabel[nb] >= segmentCount)
                                        {
                                            continue;
                                        }
                                        out.mLabel[nb] = out.mFillLabel[nb];
                                        out.mPaint[nb] = 255;
                                        out.mDetail[nb] = 0;
                                        next.push_back(static_cast<int>(nb));
                                    }
                                }
                            }
                            frontier.swap(next);
                        }
                    }
                    else
                    {
                        out.mRoof[0] = std::min(1.0f, raw[0] * options.mShade);
                        out.mRoof[1] = std::min(1.0f, raw[1] * options.mShade);
                        out.mRoof[2] = std::min(1.0f, raw[2] * options.mShade);
                    }
                    continue;
                }
                for (size_t m = 0; m < members.size(); m++)
                {
                    const size_t at = static_cast<size_t>(members[m]);
                    if (out.mFillLabel[at] < segmentCount)
                    {
                        out.mDetail[at] = 0;
                        out.mLabel[at] = out.mFillLabel[at];
                        out.mPaint[at] = 255;
                    }
                }
                // Turn 962: the frame round the pane goes with it. Turn 881 took the ring off the canopy's glass
                // band; the plain windows kept theirs — the pale rim the art draws round the pane landed beside
                // the model's own glass as a white blob on the roof (the Z-Type 070, the Jagular 082, the Furore
                // 083, the Meteor 048). Walk out from the pane through detail pixels only, up to kRimReach, and
                // take a pixel only when its colour is the panel's own paint (LiveryDistance or the gloss step),
                // so the engine block beside the Meteor's screen, a lamp, a chrome strip stay art.
                {
                    constexpr int kRimReach = 3;
                    std::vector<int> frontier(members.begin(), members.end());
                    for (int step = 0; step < kRimReach && !frontier.empty(); step++)
                    {
                        std::vector<int> next;
                        next.reserve(frontier.size() * 3);
                        for (size_t f = 0; f < frontier.size(); f++)
                        {
                            const int ax = frontier[f] % w;
                            const int ay = frontier[f] / w;
                            for (int dy = -1; dy <= 1; dy++)
                            {
                                for (int dx = -1; dx <= 1; dx++)
                                {
                                    const int nx = ax + dx;
                                    const int ny = ay + dy;
                                    if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                                    {
                                        continue;
                                    }
                                    const size_t nb =
                                        static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
                                    if (out.mDetail[nb] == 0 || out.mLabel[nb] < segmentCount ||
                                        out.mFillLabel[nb] >= segmentCount || isLamp(nb) || isBeacon(nb) ||
                                        isClassGlass(nb))
                                    {
                                        continue;
                                    }
                                    const int fill = out.mFillLabel[nb];
                                    const Sample& segSample = segSamples[static_cast<size_t>(fill)];
                                    const Sample own = MakeSample(Channel01(pixels[nb], 0), Channel01(pixels[nb], 1),
                                                                  Channel01(pixels[nb], 2));
                                    if (LiveryDistance(own, segSample) >= 1.15f && !IsHighlightOf(own, segSample))
                                    {
                                        continue;
                                    }
                                    out.mLabel[nb] = out.mFillLabel[nb];
                                    out.mPaint[nb] = 255;
                                    out.mDetail[nb] = 0;
                                    next.push_back(static_cast<int>(nb));
                                }
                            }
                        }
                        frontier.swap(next);
                    }
                }
            }
        }
    }
    // Turn 903: no specks on the lacquer — a uniform paint. After all the passes above a spider of tiny detail
    // islands is left across the fleet: a sheen dot, the shadow under a handle, a rivet, a glass glint (1 399 of
    // the 1 824 detail components are 1-16 pixels). The sprite's plan is stretched 16x onto the body and the
    // sharpened detail is drawn over the flat lacquer, so every one of them is a stray pixel on the paint ("pixele
    // z dupy" — the user's T-Rex screenshot: the ring round the folding roof). A tiny detail island that the
    // class map reads as **body paint** is not art at all — it is the paint's own noise: fold it into the lacquer
    // of the panel under it (its fill label).
    // Only paint-class islands: a trim / chrome / dark / glass island is a fitting (a handle, a rivet, a grille
    // bit, a glint), a lamp (head / tail lens, the emergency bar) stays at any size, and anything over kSpeckMax
    // pixels is real art. Turn 904: the wider shade fold this block started with (components up to 256 px whose
    // mean colour was still the panel's paint — same hue, saturation 0.55..1.45x, luminance 0.55..1.65x) is
    // reverted: it swallowed real art — the Tank's turret and camo boxes, the Taxi's dark roof, the limousine's
    // stripes ("mieszasz wszystko").
    {
        constexpr int kSpeckMax = 16;
        std::vector<unsigned char> seen(count, 0);
        std::vector<size_t> stack;
        std::vector<size_t> members;
        for (size_t start = 0; start < count; start++)
        {
            if (out.mDetail[start] == 0 || seen[start] || !IsOpaque(pixels[start]))
            {
                continue;
            }
            stack.clear();
            stack.push_back(start);
            seen[start] = 1;
            members.clear();
            while (!stack.empty())
            {
                const size_t at = stack.back();
                stack.pop_back();
                members.push_back(at);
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
                        if (out.mDetail[nb] != 0 && IsOpaque(pixels[nb]) && !seen[nb])
                        {
                            seen[nb] = 1;
                            stack.push_back(nb);
                        }
                    }
                }
            }
            if (members.size() > kSpeckMax)
            {
                continue;
            }
            int paintCount = 0;
            bool lamp = false;
            for (size_t m = 0; m < members.size(); m++)
            {
                const size_t at = members[m];
                if (isLamp(at))
                {
                    lamp = true;
                    break;
                }
                if (options.mClassMap && MaterialIdOf(options.mClassMap[at]) == 0)
                {
                    paintCount++;
                }
            }
            if (lamp || (options.mClassMap && paintCount * 2 <= static_cast<int>(members.size())))
            {
                continue;
            }
            for (size_t m = 0; m < members.size(); m++)
            {
                const size_t at = members[m];
                if (out.mFillLabel[at] < segmentCount)
                {
                    out.mLabel[at] = out.mFillLabel[at];
                    out.mPaint[at] = 255;
                    out.mDetail[at] = 0;
                }
            }
        }
    }
    // Turn 962: the paint's own sheen is not a detail. Reviewed model by model in the viewer, the largest blotches
    // left on the lacquer are the sprite's simulated reflection: a bonnet or roof panel drawn a step lighter (or
    // darker) than the paint the analyser took as the segment — the Train's roof (832 px), the Tanker's hatch
    // (185 px), the Z-Type's and the Jagular's bonnets. They are bigger than kSpeckMax so the speck fold leaves
    // them, and IsHighlightOf rejects them because the palette's shade ramp drifts in hue (brown through orange
    // to cream) and runs out towards white, which that test refuses in order to keep the Taxi's checker. Fold
    // them by their chroma instead: a component whose pixels all carry the fill segment's own chroma vector
    // (saturation times the hue unit vector, so a drift of hue along the ramp and a change of lightness do not
    // count) and is no darker than that paint is the paint itself. A decal is another colour — the checker's
    // white, the Tank's camo boxes, the limousine's stripe sit off the body's chroma — and a fitting is not
    // paint-class. Only a chromatic segment is compared, so a white engine block on a grey body is never folded.
    {
        constexpr float kChromaMatch = 0.16f;
        constexpr float kChromaShare = 0.75f;
        std::vector<unsigned char> seen(count, 0);
        std::vector<size_t> stack;
        std::vector<size_t> members;
        for (size_t start = 0; start < count; start++)
        {
            if (out.mDetail[start] == 0 || seen[start] || !IsOpaque(pixels[start]))
            {
                continue;
            }
            stack.clear();
            stack.push_back(start);
            seen[start] = 1;
            members.clear();
            while (!stack.empty())
            {
                const size_t at = stack.back();
                stack.pop_back();
                members.push_back(at);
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
                        if (out.mDetail[nb] != 0 && IsOpaque(pixels[nb]) && !seen[nb])
                        {
                            seen[nb] = 1;
                            stack.push_back(nb);
                        }
                    }
                }
            }
            if (members.size() <= 16)
            {
                continue;
            }
            int paintCount = 0;
            int matches = 0;
            bool lamp = false;
            for (size_t m = 0; m < members.size(); m++)
            {
                const size_t at = members[m];
                if (isLamp(at))
                {
                    lamp = true;
                    break;
                }
                if (options.mClassMap && MaterialIdOf(options.mClassMap[at]) == 0)
                {
                    paintCount++;
                }
                const int fill = out.mFillLabel[at] < segmentCount ? out.mFillLabel[at] : 0;
                const Segment& seg = out.mSegments[fill];
                const Sample segSample = MakeSample(seg.mRaw[0], seg.mRaw[1], seg.mRaw[2]);
                if (segSample.mSat < 0.10f)
                {
                    continue;
                }
                const float r = Channel01(pixels[at], 0), g = Channel01(pixels[at], 1), b = Channel01(pixels[at], 2);
                const Sample own = MakeSample(r, g, b);
                if (ChromaVecDistance(own, segSample) < kChromaMatch &&
                    Luma(r, g, b) >= 0.95f * Luma(seg.mRaw[0], seg.mRaw[1], seg.mRaw[2]))
                {
                    matches++;
                }
            }
            if (lamp || (options.mClassMap && paintCount * 2 <= static_cast<int>(members.size())))
            {
                continue;
            }
            if (static_cast<float>(matches) < kChromaShare * static_cast<float>(members.size()))
            {
                continue;
            }
            for (size_t m = 0; m < members.size(); m++)
            {
                const size_t at = members[m];
                if (out.mFillLabel[at] < segmentCount)
                {
                    out.mLabel[at] = out.mFillLabel[at];
                    out.mPaint[at] = 255;
                    out.mDetail[at] = 0;
                }
            }
        }
    }
    // Turn 966: a one-pixel line is not a detail either. The sprite draws its panel seams, creases and the pale rim
    // of every screen as a single pixel of paint (a shade off the body, or the violet chrome the art uses for glass
    // reflection); the plan is stretched 16x onto the body, so a 1 px line becomes a 16 px smear of another colour
    // across the lacquer — the "artefakty" of the viewer review (the Z-Type's creases 070, the Stinger's arch 046,
    // the Tanker's deck lines 055). A detail pixel with at most two detail neighbours (of eight) is such a line, not
    // a shape: a grille, a lamp, a plate, a checker square, a camo box all have an interior. Fold it into the
    // lacquer of the panel under it. Lamps (head, tail, the bar) and glass stay at any size, chrome only when thin
    // — a chrome grille has an interior, a chrome line along a flank does not.
    {
        std::vector<unsigned char> thin(count, 0);
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (out.mDetail[at] == 0 || !IsOpaque(pixels[at]) || options.mClassMap == nullptr)
                {
                    continue;
                }
                const int material = MaterialIdOf(options.mClassMap[at]);
                if (material == 1 || material >= 5)
                {
                    continue;
                }
                int neighbours = 0;
                for (int dy = -1; dy <= 1; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx = x + dx, ny = y + dy;
                        if ((dx == 0 && dy == 0) || nx < 0 || nx >= w || ny < 0 || ny >= h)
                        {
                            continue;
                        }
                        if (out.mDetail[static_cast<size_t>(ny) * static_cast<size_t>(w) +
                                       static_cast<size_t>(nx)] != 0)
                        {
                            neighbours++;
                        }
                    }
                }
                if (neighbours <= 2)
                {
                    thin[at] = 1;
                }
            }
        }
        for (size_t at = 0; at < count; at++)
        {
            if (thin[at] == 0 || out.mFillLabel[at] >= segmentCount)
            {
                continue;
            }
            out.mLabel[at] = out.mFillLabel[at];
            out.mPaint[at] = 255;
            out.mDetail[at] = 0;
        }
    }
    // Turn 966: the sheen step is the paint, pixel by pixel. The fold above (turn 962) needs the whole component to
    // be the paint, and a sheen patch the art drew 2-3 px wide sits inside a component that also holds the dark
    // creases, so its share stayed under the threshold and the pale patch stayed on the plan: the Z-Type's cream
    // flanks (sprite 63), the Pacifier's (3), the Transporter's (60). A pixel whose chroma vector is the fill
    // segment's own (a lighter shade of exactly that paint) and that is at least 1.3x its luminance is that sheen
    // and nothing else — a decal is another chroma, a lamp is another class.
    for (size_t at = 0; at < count; at++)
    {
        if (out.mDetail[at] == 0 || !IsOpaque(pixels[at]) || options.mClassMap == nullptr ||
            out.mFillLabel[at] >= segmentCount)
        {
            continue;
        }
        if (MaterialIdOf(options.mClassMap[at]) != 0)
        {
            continue;
        }
        const Segment& seg = out.mSegments[out.mFillLabel[at]];
        const Sample segSample = MakeSample(seg.mRaw[0], seg.mRaw[1], seg.mRaw[2]);
        if (segSample.mSat < 0.10f)
        {
            continue;
        }
        const float r = Channel01(pixels[at], 0), g = Channel01(pixels[at], 1), b = Channel01(pixels[at], 2);
        const Sample own = MakeSample(r, g, b);
        if (ChromaVecDistance(own, segSample) >= 0.16f ||
            Luma(r, g, b) < 1.30f * Luma(seg.mRaw[0], seg.mRaw[1], seg.mRaw[2]))
        {
            continue;
        }
        out.mLabel[at] = out.mFillLabel[at];
        out.mPaint[at] = 255;
        out.mDetail[at] = 0;
    }
    // Turn 967: a hole in the art is not lacquer. The labelling takes a pixel beside a detail as paint when its
    // colour is a gloss step of the segment, so the grey square in the middle of the Taxi Xpress' checker (which
    // the class map reads as a lamp, paint weight 0) came out as an island of lacquer two pixels big: the 16x plan
    // drew a brown dot in the middle of every second checker square — the "checker with eyes" in the user's
    // screenshot. A lacquer island of at most kPinMax pixels that is completely enclosed by detail pixels of a
    // non-paint class (trim, chrome, glass, lamps) is a gap in that detail, not a panel: give the sprite's own
    // colour back, exactly as the art drew it.
    {
        constexpr int kPinMax = 4;
        std::vector<unsigned char> seen(count, 0);
        std::vector<size_t> stack;
        std::vector<size_t> members;
        for (size_t start = 0; start < count; start++)
        {
            if (seen[start] || out.mDetail[start] != 0 || !IsOpaque(pixels[start]))
            {
                continue;
            }
            stack.clear();
            stack.push_back(start);
            seen[start] = 1;
            members.clear();
            while (!stack.empty())
            {
                const size_t at = stack.back();
                stack.pop_back();
                members.push_back(at);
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
                        if (out.mDetail[nb] == 0 && IsOpaque(pixels[nb]) && !seen[nb])
                        {
                            seen[nb] = 1;
                            stack.push_back(nb);
                        }
                    }
                }
            }
            if (static_cast<int>(members.size()) > kPinMax)
            {
                continue;
            }
            bool enclosed = true;
            bool nonPaintRing = true;
            for (size_t m = 0; m < members.size() && enclosed; m++)
            {
                const int x = static_cast<int>(members[m] % static_cast<size_t>(w));
                const int y = static_cast<int>(members[m] / static_cast<size_t>(w));
                for (int dy = -1; dy <= 1 && enclosed; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx = x + dx, ny = y + dy;
                        if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                        {
                            enclosed = false;
                            break;
                        }
                        const size_t nb = static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
                        if (!IsOpaque(pixels[nb]))
                        {
                            enclosed = false;
                            break;
                        }
                        if (out.mDetail[nb] == 0)
                        {
                            continue;
                        }
                        if (options.mClassMap != nullptr && MaterialIdOf(options.mClassMap[nb]) == 0)
                        {
                            nonPaintRing = false;
                        }
                    }
                }
            }
            if (!enclosed || !nonPaintRing)
            {
                continue;
            }
            for (size_t m = 0; m < members.size(); m++)
            {
                const size_t at = members[m];
                out.mDetail[at] = 255;
                out.mLabel[at] = 255;
                out.mPaint[at] = 0;
            }
        }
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
