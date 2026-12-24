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

inline void Chroma(float r, float g, float b, float* pCr, float* pCb)
{
    const float l = Luma(r, g, b);
    *pCr = (r - l) * 0.85f;
    *pCb = (b - l) * 0.85f;
}

// A colour in the livery feature space: chromaticity (shade invariant), log2 luminance (shade tolerant) and the
// plain RGB (for the segment's representative colour).
struct Sample
{
    float mCr, mCb, mLog;
    float mR, mG, mB;
};

Sample MakeSample(float r, float g, float b)
{
    Sample s;
    Chroma(r, g, b, &s.mCr, &s.mCb);
    s.mLog = std::log2(std::max(Luma(r, g, b), 0.02f));
    s.mR = r;
    s.mG = g;
    s.mB = b;
    return s;
}

float ChromaDistance(const Sample& a, const Sample& b)
{
    const float dcr = a.mCr - b.mCr;
    const float dcb = a.mCb - b.mCb;
    return std::sqrt(dcr * dcr + dcb * dcb);
}

float FeatureDistance(const Sample& a, const Sample& b)
{
    const float dcr = a.mCr - b.mCr;
    const float dcb = a.mCb - b.mCb;
    const float dl = a.mLog - b.mLog;
    return 14.0f * (dcr * dcr + dcb * dcb) + 0.35f * dl * dl;
}

struct Candidate
{
    Sample mSample;
    int mX, mY;
    size_t mAt;
};

struct Cluster
{
    float mCr = 0.0f, mCb = 0.0f, mLog = 0.0f;
    float mSumR = 0.0f, mSumG = 0.0f, mSumB = 0.0f;
    int mCount = 0;
    bool mActive = true;

    Sample Centre() const
    {
        Sample s;
        const float inv = mCount > 0 ? 1.0f / static_cast<float>(mCount) : 0.0f;
        s.mCr = mCr * inv;
        s.mCb = mCb * inv;
        s.mLog = mLog * inv;
        s.mR = mSumR * inv;
        s.mG = mSumG * inv;
        s.mB = mSumB * inv;
        return s;
    }
};

void AddToCluster(Cluster* pCluster, const Sample& s, int count)
{
    pCluster->mCr += s.mCr * static_cast<float>(count);
    pCluster->mCb += s.mCb * static_cast<float>(count);
    pCluster->mLog += s.mLog * static_cast<float>(count);
    pCluster->mSumR += s.mR * static_cast<float>(count);
    pCluster->mSumG += s.mG * static_cast<float>(count);
    pCluster->mSumB += s.mB * static_cast<float>(count);
    pCluster->mCount += count;
}

float MedianOf(std::vector<float>& values)
{
    if (values.empty())
    {
        return 0.0f;
    }
    const size_t mid = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(mid), values.end());
    return values[mid];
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
    // cross on cream, a red side meeting a cream bonnet) fades across one source texel instead of stepping in
    // upscaled blocks.
    const float gx = x - 0.5f;
    const float gy = y - 0.5f;
    const int ix = static_cast<int>(std::floor(gx));
    const int iy = static_cast<int>(std::floor(gy));
    const float tx = std::min(1.0f, std::max(0.0f, gx - static_cast<float>(ix)));
    const float ty = std::min(1.0f, std::max(0.0f, gy - static_cast<float>(iy)));
    const int xs[2] = {ClampI(ix, 0, analysis.mWidth - 1), ClampI(ix + 1, 0, analysis.mWidth - 1)};
    const int ys[2] = {ClampI(iy, 0, analysis.mHeight - 1), ClampI(iy + 1, 0, analysis.mHeight - 1)};
    const float ws[4] = {(1.0f - tx) * (1.0f - ty), tx * (1.0f - ty), (1.0f - tx) * ty, tx * ty};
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
    const Sample s = MakeSample(r, g, b);
    for (int seg = 0; seg < analysis.mCount; seg++)
    {
        const Segment& colour = analysis.mSegments[seg];
        const Sample centre = MakeSample(colour.mRaw[0], colour.mRaw[1], colour.mRaw[2]);
        if (ChromaDistance(s, centre) < 0.09f && std::fabs(s.mLog - centre.mLog) < 1.75f)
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
            if (!IsOpaque(texel) || edge[at])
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

    // Deterministic k-means (kBounded <= 5) seeded at luminance quantiles, the same recipe the sprite scanner uses.
    const int k = candidates.size() >= 200 ? 5 : (candidates.size() >= 64 ? 4 : 3);
    std::vector<size_t> order(candidates.size());
    for (size_t i = 0; i < order.size(); i++)
    {
        order[i] = i;
    }
    std::sort(order.begin(), order.end(),
              [&candidates](size_t a, size_t b) { return candidates[a].mSample.mLog < candidates[b].mSample.mLog; });
    std::vector<Cluster> clusters(static_cast<size_t>(k));
    for (int i = 0; i < k; i++)
    {
        const size_t pick = (order.size() * static_cast<size_t>(2 * i + 1)) / static_cast<size_t>(2 * k);
        const Sample& s = candidates[order[pick < order.size() ? pick : order.size() - 1]].mSample;
        Cluster& c = clusters[static_cast<size_t>(i)];
        c.mCr = s.mCr;
        c.mCb = s.mCb;
        c.mLog = s.mLog;
        c.mSumR = s.mR;
        c.mSumG = s.mG;
        c.mSumB = s.mB;
        c.mCount = 1;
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
                const float d = FeatureDistance(centre, candidates[i].mSample);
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

    // Merge clusters that are the same livery colour under different shading (same chromaticity, within a shade
    // range of ~2.5x). Two truly different paints — the Medicar's red flanks and cream roof — differ in chroma.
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
                const float cd = ChromaDistance(ca, cb);
                const float ld = std::fabs(ca.mLog - cb.mLog);
                if (cd < 0.085f && (ld < 1.45f || cd < 0.04f))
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
    if (static_cast<int>(kept.size()) > kMaxSegments)
    {
        kept.resize(kMaxSegments);
    }
    if (kept.empty())
    {
        return true;
    }

    // Reassign every candidate to the nearest kept segment and take the per-channel median as the segment's
    // representative colour (the sprite's dithering and shading average out, the paint colour remains).
    const int segmentCount = static_cast<int>(kept.size());
    std::vector<std::vector<float>> rr(static_cast<size_t>(segmentCount)), gg(static_cast<size_t>(segmentCount)),
        bb(static_cast<size_t>(segmentCount));
    for (size_t i = 0; i < candidates.size(); i++)
    {
        int best = 0;
        float bestDistance = -1.0f;
        for (int s = 0; s < segmentCount; s++)
        {
            const float d = FeatureDistance(kept[static_cast<size_t>(s)].mCentre, candidates[i].mSample);
            if (bestDistance < 0.0f || d < bestDistance)
            {
                bestDistance = d;
                best = s;
            }
        }
        rr[static_cast<size_t>(best)].push_back(candidates[i].mSample.mR * 255.0f);
        gg[static_cast<size_t>(best)].push_back(candidates[i].mSample.mG * 255.0f);
        bb[static_cast<size_t>(best)].push_back(candidates[i].mSample.mB * 255.0f);
    }
    out.mCount = segmentCount;
    for (int s = 0; s < segmentCount; s++)
    {
        const float r = MedianOf(rr[static_cast<size_t>(s)]) / 255.0f;
        const float g = MedianOf(gg[static_cast<size_t>(s)]) / 255.0f;
        const float b = MedianOf(bb[static_cast<size_t>(s)]) / 255.0f;
        Segment& segment = out.mSegments[s];
        segment.mRaw[0] = r;
        segment.mRaw[1] = g;
        segment.mRaw[2] = b;
        segment.mColour[0] = std::min(1.0f, r * options.mShade);
        segment.mColour[1] = std::min(1.0f, g * options.mShade);
        segment.mColour[2] = std::min(1.0f, b * options.mShade);
        segment.mShare = 0.0f;
    }
    if (getenv("REG2_3D_CARSEGDBG"))
    {
        fprintf(stderr, "[carseg] %dx%d candidates %zu segments %d:", w, h, candidates.size(), segmentCount);
        for (int s = 0; s < segmentCount; s++)
        {
            fprintf(stderr, " #%d raw %.3f %.3f %.3f (%.1f%% cand)", s, out.mSegments[s].mRaw[0],
                    out.mSegments[s].mRaw[1], out.mSegments[s].mRaw[2],
                    100.0f * static_cast<float>(kept[static_cast<size_t>(s)].mCount) /
                        static_cast<float>(candidates.size()));
        }
        fprintf(stderr, "\n");
    }

    // Per-pixel labelling: a pixel is livery paint when it is close to one of the segments (in chroma and one
    // shade step) and the class map does not call it glass, chrome or a lamp; everything else is art detail.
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
            float bestChroma = 0.0f;
            float bestLog = 0.0f;
            for (int seg = 0; seg < segmentCount; seg++)
            {
                const Sample& centre = kept[static_cast<size_t>(seg)].mCentre;
                const float cd = ChromaDistance(s, centre);
                const float ld = std::fabs(s.mLog - centre.mLog);
                bool accept = cd < 0.085f && ld < 1.70f;
                if (accept && options.mClassMap)
                {
                    const unsigned int cls = options.mClassMap[at];
                    const float paintProb = static_cast<float>(ByteOf(cls, 1)) * (1.0f / 255.0f);
                    const float glassProb = static_cast<float>(ByteOf(cls, 0)) * (1.0f / 255.0f);
                    const int material = MaterialIdOf(cls);
                    // A colour that matches a segment very closely is livery paint even when the material model
                    // leaned towards glass/trim (the Cop Car's dark blue flanks were read as glass reflections and
                    // left the pale roof colour as the side); lamps and chrome stay details unless the model itself
                    // calls them paint.
                    const bool strong = cd < 0.042f && ld < 0.85f;
                    const bool hardVeto = material == 2 || material >= 5 || glassProb > 0.72f;
                    const bool softVeto = material == 1 || material == 3 || glassProb > 0.5f;
                    if (hardVeto && paintProb < 0.80f)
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
                if (best < 0 || cd < bestChroma || (cd == bestChroma && ld < bestLog))
                {
                    best = seg;
                    bestChroma = cd;
                    bestLog = ld;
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
    return true;
}

void SharpenDetail(std::vector<unsigned int>& pixels, int w, int h, const Analysis& analysis, int scale, float amount)
{
    if (amount <= 0.01f || !Usable(analysis) || scale < 1 || w != analysis.mWidth * scale ||
        h != analysis.mHeight * scale || pixels.size() != static_cast<size_t>(w) * static_cast<size_t>(h))
    {
        return;
    }
    const std::vector<unsigned int> src = pixels;
    const int reach = scale >= 4 ? scale / 2 : 1;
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
            float rgb[3];
            for (int c = 0; c < 3; c++)
            {
                const float own = static_cast<float>(ByteOf(centre, c));
                const float avg = 0.25f * (static_cast<float>(ByteOf(n[0], c)) + static_cast<float>(ByteOf(n[1], c)) +
                                           static_cast<float>(ByteOf(n[2], c)) + static_cast<float>(ByteOf(n[3], c)));
                rgb[c] = std::min(255.0f, std::max(0.0f, own + weight * (own - avg)));
            }
            pixels[at] = (centre & 0xFF000000u) | (static_cast<unsigned int>(rgb[2] + 0.5f) << 16) |
                         (static_cast<unsigned int>(rgb[1] + 0.5f) << 8) | static_cast<unsigned int>(rgb[0] + 0.5f);
        }
    }
}
} // namespace PortCarLivery
