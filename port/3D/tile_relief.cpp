#include "tile_relief.hpp"
#include "tile_panes.hpp"
#include "tile_height.hpp"
#include "tile_steps.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace PortTileRelief
{
namespace
{
const int kSize = kTileSize;
const int kSides = 4;
const int kPadPx = kPad;
const int kPadSize = kPaddedSize;

struct SideProfile
{
    float mLum[kSize];
    float mRgb[kSize][3];
};

struct Link
{
    int mOther;
    bool mReverse;  // true when the other side's t runs opposite to this side's
    float mWeight;
};

// Where a tile's padding around one side comes from: a matching neighbour's own texels (inner texels, aligned),
// the tile's own opposite side for a repeating tile, or a copy of its own border texel (no match).
struct PadSource
{
    int mTile;
    int mSide;
    bool mReverse;
    bool mReplicate;
};

typedef std::array<float, kSize> Profile;

inline float Clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline unsigned int PackRgba(float r, float g, float b, float a)
{
    const unsigned int ri = static_cast<unsigned int>(lroundf(Clamp01(r) * 255.0f));
    const unsigned int gi = static_cast<unsigned int>(lroundf(Clamp01(g) * 255.0f));
    const unsigned int bi = static_cast<unsigned int>(lroundf(Clamp01(b) * 255.0f));
    const unsigned int ai = static_cast<unsigned int>(lroundf(Clamp01(a) * 255.0f));
    // Little-endian bytes in memory are R, G, B, A: what glTexImage2D(GL_RGBA, GL_UNSIGNED_BYTE) and the Vulkan
    // R8G8B8A8 image read (the same layout the game's palettes use).
    return ri | (gi << 8) | (bi << 16) | (ai << 24);
}

inline unsigned int FlatPixel()
{
    return PackRgba(0.5f, 0.5f, 1.0f, 0.5f);
}

// The pixel index for side `side`, position `t` along it (see the side table in the header).
inline void SidePixel(int side, int t, int* pX, int* pY)
{
    switch (side)
    {
    case kSideLeft:
        *pX = 0;
        *pY = t;
        break;
    case kSideRight:
        *pX = kSize - 1;
        *pY = t;
        break;
    case kSideTop:
        *pX = t;
        *pY = 0;
        break;
    default:
        *pX = t;
        *pY = kSize - 1;
        break;
    }
}

float RgbDiff(const SideProfile& a, const SideProfile& b, bool reverse)
{
    float sum = 0.0f;
    for (int t = 0; t < kSize; t++)
    {
        const int tb = reverse ? (kSize - 1 - t) : t;
        sum += fabsf(a.mRgb[t][0] - b.mRgb[tb][0]);
        sum += fabsf(a.mRgb[t][1] - b.mRgb[tb][1]);
        sum += fabsf(a.mRgb[t][2] - b.mRgb[tb][2]);
    }
    return sum / (static_cast<float>(kSize) * 3.0f);
}

// The source tile's pixel `depth` texels in from `side` at position `t` (depth 0 is the border texel). The
// orientation reverses t when the two sides run opposite along the shared edge.
inline unsigned int SourcePixel(const TileInput& tile, int side, bool reverse, int t, int depth)
{
    if (reverse)
    {
        t = kSize - 1 - t;
    }
    if (t < 0)
    {
        t = 0;
    }
    else if (t >= kSize)
    {
        t = kSize - 1;
    }
    if (depth < 0)
    {
        depth = 0;
    }
    else if (depth >= kSize)
    {
        depth = kSize - 1;
    }
    int x = 0, y = 0;
    switch (side)
    {
    case kSideLeft:
        x = depth;
        y = t;
        break;
    case kSideRight:
        x = kSize - 1 - depth;
        y = t;
        break;
    case kSideTop:
        x = t;
        y = depth;
        break;
    default:
        x = t;
        y = kSize - 1 - depth;
        break;
    }
    return tile.mPixels[y * kSize + x];
}

} // namespace

void Build(const std::vector<TileInput>& tiles, const std::vector<Seam>& seams, const Config& config,
           std::vector<Result>* pOut, Stats* pStats)
{
    const int tileCount = static_cast<int>(tiles.size());
    pOut->assign(static_cast<size_t>(tileCount), Result());
    for (int i = 0; i < tileCount; i++)
    {
        (*pOut)[static_cast<size_t>(i)].mWidth = 0;
        (*pOut)[static_cast<size_t>(i)].mHeight = 0;
    }
    Stats stats = {};
    stats.mTiles = tileCount;

    std::vector<unsigned char> artValid(static_cast<size_t>(tileCount), 0);
    std::vector<unsigned char> reliefValid(static_cast<size_t>(tileCount), 0);
    // Turn 624: a road tile whose relief is switched off stays reliefValid (so its seams, its border profile and
    // its height are still built for the neighbours' padding) but outputs the padded albedo only.
    std::vector<unsigned char> roadFlat(static_cast<size_t>(tileCount), 0);
    for (int i = 0; i < tileCount; i++)
    {
        const TileInput& tile = tiles[static_cast<size_t>(i)];
        if (tile.mWater || tile.mWidth != kSize || tile.mHeight != kSize || !tile.mPixels)
        {
            continue;
        }
        artValid[static_cast<size_t>(i)] = 1;
        reliefValid[static_cast<size_t>(i)] = tile.mCutOut ? 0 : 1;
        if (reliefValid[static_cast<size_t>(i)] && tile.mRoad && !config.mRoadRelief)
        {
            roadFlat[static_cast<size_t>(i)] = 1;
            stats.mRoadTiles++;
        }
    }

    std::vector<std::vector<float> > lum(static_cast<size_t>(tileCount));
    std::vector<SideProfile> sides(static_cast<size_t>(tileCount) * kSides);
    for (int i = 0; i < tileCount; i++)
    {
        if (!reliefValid[static_cast<size_t>(i)])
        {
            continue;
        }
        const TileInput& tile = tiles[static_cast<size_t>(i)];
        std::vector<float>& tileLum = lum[static_cast<size_t>(i)];
        tileLum.resize(static_cast<size_t>(kSize) * kSize);
        for (int y = 0; y < kSize; y++)
        {
            for (int x = 0; x < kSize; x++)
            {
                const unsigned int p = tile.mPixels[y * kSize + x];
                const float r = static_cast<float>(p & 0xFFu) / 255.0f;
                const float g = static_cast<float>((p >> 8) & 0xFFu) / 255.0f;
                const float b = static_cast<float>((p >> 16) & 0xFFu) / 255.0f;
                tileLum[static_cast<size_t>(y) * kSize + x] = 0.299f * r + 0.587f * g + 0.114f * b;
            }
        }
        for (int side = 0; side < kSides; side++)
        {
            SideProfile& profile = sides[static_cast<size_t>(i) * kSides + side];
            for (int t = 0; t < kSize; t++)
            {
                int x = 0, y = 0;
                SidePixel(side, t, &x, &y);
                const unsigned int p = tile.mPixels[y * kSize + x];
                profile.mRgb[t][0] = static_cast<float>(p & 0xFFu) / 255.0f;
                profile.mRgb[t][1] = static_cast<float>((p >> 8) & 0xFFu) / 255.0f;
                profile.mRgb[t][2] = static_cast<float>((p >> 16) & 0xFFu) / 255.0f;
                profile.mLum[t] = tileLum[static_cast<size_t>(y) * kSize + x];
            }
        }
    }

    const int sideCount = tileCount * kSides;
    std::vector<std::vector<Link> > links(static_cast<size_t>(sideCount));
    std::vector<unsigned char> matchedSide(static_cast<size_t>(sideCount), 0);
    std::vector<unsigned char> wrapSide(static_cast<size_t>(sideCount), 0);
    std::vector<PadSource> padSrc(static_cast<size_t>(sideCount));
    std::vector<float> padBest(static_cast<size_t>(sideCount), 1e9f);
    for (int i = 0; i < tileCount; i++)
    {
        for (int s = 0; s < kSides; s++)
        {
            PadSource& src = padSrc[static_cast<size_t>(i * kSides + s)];
            src.mTile = i;
            src.mSide = s;
            src.mReverse = false;
            src.mReplicate = true;
        }
    }
    const float threshold = config.mMatchThreshold > 0.0f ? config.mMatchThreshold : 0.05f;
    float matchedDiffSum = 0.0f;
    int matchedDiffCount = 0;
    std::vector<unsigned char> seamMatched(seams.size(), 0);
    std::vector<unsigned char> seamReverse(seams.size(), 0);

    const auto addLink = [&](int sideA, int sideB, bool reverse, float weight) {
        if (sideA < 0 || sideB < 0 || sideA >= sideCount || sideB >= sideCount || sideA == sideB)
        {
            return;
        }
        Link forward = {sideB, reverse, weight};
        Link backward = {sideA, reverse, weight};
        links[static_cast<size_t>(sideA)].push_back(forward);
        links[static_cast<size_t>(sideB)].push_back(backward);
    };

    for (size_t s = 0; s < seams.size(); s++)
    {
        const Seam& seam = seams[s];
        if (seam.mTileA < 0 || seam.mTileB < 0 || seam.mTileA >= tileCount || seam.mTileB >= tileCount ||
            seam.mSideA < 0 || seam.mSideA >= kSides || seam.mSideB < 0 || seam.mSideB >= kSides)
        {
            continue;
        }
        if (!reliefValid[static_cast<size_t>(seam.mTileA)] || !reliefValid[static_cast<size_t>(seam.mTileB)])
        {
            continue;
        }
        const SideProfile& a = sides[static_cast<size_t>(seam.mTileA) * kSides + seam.mSideA];
        const SideProfile& b = sides[static_cast<size_t>(seam.mTileB) * kSides + seam.mSideB];
        const bool reverse = seam.mReverseA != seam.mReverseB;
        const float diff = RgbDiff(a, b, reverse);
        if (diff > threshold)
        {
            continue;
        }
        const int sideA = seam.mTileA * kSides + seam.mSideA;
        const int sideB = seam.mTileB * kSides + seam.mSideB;
        const float weight = static_cast<float>(seam.mCount < 1 ? 1 : (seam.mCount > 4 ? 4 : seam.mCount));
        addLink(sideA, sideB, reverse, weight);
        matchedSide[static_cast<size_t>(sideA)] = 1;
        matchedSide[static_cast<size_t>(sideB)] = 1;
        // Padding picks the best-matching neighbour of each side: its own texels continue the surface across the
        // seam, so a parallax sample sliding past the tile edge still lands on the real picture.
        if (diff < padBest[static_cast<size_t>(sideA)])
        {
            padBest[static_cast<size_t>(sideA)] = diff;
            padSrc[static_cast<size_t>(sideA)] = {seam.mTileB, seam.mSideB, reverse, false};
        }
        if (diff < padBest[static_cast<size_t>(sideB)])
        {
            padBest[static_cast<size_t>(sideB)] = diff;
            padSrc[static_cast<size_t>(sideB)] = {seam.mTileA, seam.mSideA, reverse, false};
        }
        matchedDiffSum += diff;
        matchedDiffCount++;
        stats.mSeamPairs++;
        seamMatched[s] = 1;
        seamReverse[s] = reverse ? 1 : 0;
    }
    // A tile that repeats (grass, asphalt, a brick wall) touches itself across the map edge. Its opposite sides are
    // measured directly: when they match, the two sides share one border profile so the repeat has no seam, and a
    // side with no neighbour link pads itself from the opposite edge.
    for (int i = 0; i < tileCount; i++)
    {
        if (!reliefValid[static_cast<size_t>(i)])
        {
            continue;
        }
        const SideProfile* base = &sides[static_cast<size_t>(i) * kSides];
        if (RgbDiff(base[kSideLeft], base[kSideRight], false) <= threshold)
        {
            addLink(i * kSides + kSideLeft, i * kSides + kSideRight, false, 2.0f);
            wrapSide[static_cast<size_t>(i * kSides + kSideLeft)] = 1;
            wrapSide[static_cast<size_t>(i * kSides + kSideRight)] = 1;
            stats.mWrapSides += 2;
            if (padSrc[static_cast<size_t>(i * kSides + kSideLeft)].mReplicate)
            {
                padSrc[static_cast<size_t>(i * kSides + kSideLeft)] = {i, kSideRight, false, false};
            }
            if (padSrc[static_cast<size_t>(i * kSides + kSideRight)].mReplicate)
            {
                padSrc[static_cast<size_t>(i * kSides + kSideRight)] = {i, kSideLeft, false, false};
            }
        }
        if (RgbDiff(base[kSideTop], base[kSideBottom], false) <= threshold)
        {
            addLink(i * kSides + kSideTop, i * kSides + kSideBottom, false, 2.0f);
            wrapSide[static_cast<size_t>(i * kSides + kSideTop)] = 1;
            wrapSide[static_cast<size_t>(i * kSides + kSideBottom)] = 1;
            stats.mWrapSides += 2;
            if (padSrc[static_cast<size_t>(i * kSides + kSideTop)].mReplicate)
            {
                padSrc[static_cast<size_t>(i * kSides + kSideTop)] = {i, kSideBottom, false, false};
            }
            if (padSrc[static_cast<size_t>(i * kSides + kSideBottom)].mReplicate)
            {
                padSrc[static_cast<size_t>(i * kSides + kSideBottom)] = {i, kSideTop, false, false};
            }
        }
    }

    // Turn 1006: the height is the picture's structure, not its luminance (tile_height.hpp), read with the neighbours'
    // texels around the tile. From here on `lum` and the sides' profiles are heights either way.
    std::vector<std::vector<float> > masonry(static_cast<size_t>(tileCount)); // tile_height.hpp, empty for the old heights
    if (config.mShape)
    {
        const auto pixelLuma = [](unsigned int pixel) -> float {
            return (0.299f * static_cast<float>(pixel & 0xFFu) + 0.587f * static_cast<float>((pixel >> 8) & 0xFFu) +
                    0.114f * static_cast<float>((pixel >> 16) & 0xFFu)) / 255.0f;
        };
        std::vector<float> padded(static_cast<size_t>(kPadSize) * kPadSize);
        for (int i = 0; i < tileCount; i++)
        {
            if (!reliefValid[static_cast<size_t>(i)])
            {
                continue;
            }
            for (int y = 0; y < kPadSize; y++)
            {
                for (int x = 0; x < kPadSize; x++)
                {
                    // A corner of the border repeats the side's own end.
                    const int tx = x - kPadPx, ty = y - kPadPx;
                    const int cx = tx < 0 ? 0 : (tx >= kSize ? kSize - 1 : tx), cy = ty < 0 ? 0 : (ty >= kSize ? kSize - 1 : ty);
                    unsigned int pixel = tiles[static_cast<size_t>(i)].mPixels[cy * kSize + cx];
                    const int side = tx < 0 ? kSideLeft : (tx >= kSize ? kSideRight : (ty < 0 ? kSideTop : (ty >= kSize ? kSideBottom : -1)));
                    if (side >= 0)
                    {
                        const PadSource& src = padSrc[static_cast<size_t>(i * kSides + side)];
                        const bool upright = side == kSideLeft || side == kSideRight;
                        const int out = upright ? (tx < 0 ? -tx - 1 : tx - kSize) : (ty < 0 ? -ty - 1 : ty - kSize);
                        pixel = SourcePixel(tiles[static_cast<size_t>(src.mTile)], src.mSide, src.mReverse, upright ? cy : cx,
                                            src.mReplicate ? 0 : out);
                    }
                    padded[static_cast<size_t>(y) * kPadSize + x] = pixelLuma(pixel);
                }
            }
            std::vector<float>& height = lum[static_cast<size_t>(i)];
            PortTileHeight::Shape(padded, tiles[static_cast<size_t>(i)].mRoad, &height, &masonry[static_cast<size_t>(i)]);
            for (int side = 0; side < kSides; side++)
            {
                for (int t = 0; t < kSize; t++)
                {
                    int x = 0, y = 0;
                    SidePixel(side, t, &x, &y);
                    sides[static_cast<size_t>(i) * kSides + side].mLum[t] = height[static_cast<size_t>(y) * kSize + x];
                }
            }
        }
    }

    // Turn 562: height 0.5 is the parallax's zero plane, so each group of tiles that share seams is centred on it.
    // Raw luminance sits where the art's brightness is (most level tiles are dark, so the whole map's texture was
    // pushed back by a constant share of the parallax depth, and two neighbours of different brightness slid by
    // different amounts). The offset is per connected group of matched tiles, not per tile: linked tiles keep
    // their border heights equal, so the seam continuity of the height field is untouched and the normals do not
    // change at all (a constant cancels in their gradient). A tile with no matched neighbour is its own group.
    {
        std::vector<int> parent(static_cast<size_t>(tileCount));
        for (int i = 0; i < tileCount; i++)
        {
            parent[static_cast<size_t>(i)] = i;
        }
        const auto findRoot = [&parent](int a) {
            while (parent[static_cast<size_t>(a)] != a)
            {
                parent[static_cast<size_t>(a)] = parent[static_cast<size_t>(parent[static_cast<size_t>(a)])];
                a = parent[static_cast<size_t>(a)];
            }
            return a;
        };
        for (size_t s = 0; s < seams.size(); s++)
        {
            if (!seamMatched[s])
            {
                continue;
            }
            const int ra = findRoot(seams[s].mTileA);
            const int rb = findRoot(seams[s].mTileB);
            if (ra != rb)
            {
                parent[static_cast<size_t>(ra)] = rb;
            }
        }
        std::vector<double> sum(static_cast<size_t>(tileCount), 0.0);
        std::vector<int> count(static_cast<size_t>(tileCount), 0);
        for (int i = 0; i < tileCount; i++)
        {
            if (!reliefValid[static_cast<size_t>(i)])
            {
                continue;
            }
            const int root = findRoot(i);
            const std::vector<float>& tileLum = lum[static_cast<size_t>(i)];
            for (size_t p = 0; p < tileLum.size(); p++)
            {
                sum[static_cast<size_t>(root)] += tileLum[p];
            }
            count[static_cast<size_t>(root)] += static_cast<int>(tileLum.size());
        }
        for (int i = 0; i < tileCount; i++)
        {
            if (!reliefValid[static_cast<size_t>(i)])
            {
                continue;
            }
            const int root = findRoot(i);
            if (count[static_cast<size_t>(root)] <= 0)
            {
                continue;
            }
            // Turn 1009: the shaped heights have the wall's face and the windows at 0 already. Centred on their mean, they
            // stood off the real wall by the depth of the joints, and at a slant every tile's edge showed it.
            const float offset = config.mShape ? 0.5f
                                               : 0.5f - static_cast<float>(sum[static_cast<size_t>(root)] /
                                                                           count[static_cast<size_t>(root)]);
            std::vector<float>& tileLum = lum[static_cast<size_t>(i)];
            for (size_t p = 0; p < tileLum.size(); p++)
            {
                tileLum[p] = Clamp01(tileLum[p] + offset);
            }
            for (int side = 0; side < kSides; side++)
            {
                SideProfile& profile = sides[static_cast<size_t>(i) * kSides + side];
                for (int t = 0; t < kSize; t++)
                {
                    profile.mLum[t] = Clamp01(profile.mLum[t] + offset);
                }
            }
        }
    }

    // The border profile a side converges to: its own edge plus every matching neighbour's edge. The update is
    // edge-centric (both ends of a link take the same average) so two linked sides meet at the same height; doing it
    // per side against its own weight would leave the pair biased towards the more common neighbour.
    std::vector<Profile> p(static_cast<size_t>(sideCount));
    std::vector<Profile> acc(static_cast<size_t>(sideCount));
    std::vector<float> weightSum(static_cast<size_t>(sideCount));
    for (int s = 0; s < sideCount; s++)
    {
        for (int t = 0; t < kSize; t++)
        {
            p[static_cast<size_t>(s)][static_cast<size_t>(t)] = sides[static_cast<size_t>(s)].mLum[t];
        }
    }
    const float ownWeight = 0.5f;
    for (int pass = 0; pass < config.mRelaxPasses; pass++)
    {
        for (int s = 0; s < sideCount; s++)
        {
            const float own = ownWeight;
            weightSum[static_cast<size_t>(s)] = own;
            for (int t = 0; t < kSize; t++)
            {
                acc[static_cast<size_t>(s)][static_cast<size_t>(t)] =
                    own * p[static_cast<size_t>(s)][static_cast<size_t>(t)];
            }
        }
        for (int s = 0; s < sideCount; s++)
        {
            const std::vector<Link>& list = links[static_cast<size_t>(s)];
            for (size_t l = 0; l < list.size(); l++)
            {
                const Link& link = list[l];
                const Profile& mine = p[static_cast<size_t>(s)];
                const Profile& other = p[static_cast<size_t>(link.mOther)];
                Profile& out = acc[static_cast<size_t>(s)];
                for (int t = 0; t < kSize; t++)
                {
                    const int j = link.mReverse ? (kSize - 1 - t) : t;
                    out[static_cast<size_t>(t)] += link.mWeight * 0.5f * (mine[static_cast<size_t>(t)] +
                                                                         other[static_cast<size_t>(j)]);
                }
                weightSum[static_cast<size_t>(s)] += link.mWeight;
            }
        }
        for (int s = 0; s < sideCount; s++)
        {
            const float inv = 1.0f / weightSum[static_cast<size_t>(s)];
            for (int t = 0; t < kSize; t++)
            {
                p[static_cast<size_t>(s)][static_cast<size_t>(t)] =
                    acc[static_cast<size_t>(s)][static_cast<size_t>(t)] * inv;
            }
        }
    }

    // How well the matched borders now agree: the residual between the two sides' converged profiles (0 means the
    // border heights of neighbours are identical, so no seam can appear in the normal map).
    {
        float residualSum = 0.0f;
        float residualMax = 0.0f;
        int count = 0;
        for (size_t s = 0; s < seams.size(); s++)
        {
            if (!seamMatched[s])
            {
                continue;
            }
            const Seam& seam = seams[s];
            const int sideA = seam.mTileA * kSides + seam.mSideA;
            const int sideB = seam.mTileB * kSides + seam.mSideB;
            const bool reverse = seamReverse[s] != 0;
            float sum = 0.0f;
            for (int t = 0; t < kSize; t++)
            {
                const int tb = reverse ? (kSize - 1 - t) : t;
                sum += fabsf(p[static_cast<size_t>(sideA)][static_cast<size_t>(t)] -
                             p[static_cast<size_t>(sideB)][static_cast<size_t>(tb)]);
            }
            const float mean = sum / static_cast<float>(kSize);
            residualSum += mean;
            residualMax = mean > residualMax ? mean : residualMax;
            count++;
        }
        stats.mSeamProfileResidualMean = count > 0 ? residualSum / static_cast<float>(count) : 0.0f;
        stats.mSeamProfileResidualMax = residualMax;
    }

    // The tile's own height field, ramped at every side into the converged border profile.
    const float blend = config.mEdgeBlendPx;
    std::vector<std::vector<float> > finalH(static_cast<size_t>(tileCount));
    for (int i = 0; i < tileCount; i++)
    {
        if (!reliefValid[static_cast<size_t>(i)])
        {
            continue;
        }
        const std::vector<float>& tileLum = lum[static_cast<size_t>(i)];
        std::vector<float>& h = finalH[static_cast<size_t>(i)];
        h.resize(static_cast<size_t>(kSize) * kSize);
        for (int y = 0; y < kSize; y++)
        {
            for (int x = 0; x < kSize; x++)
            {
                float sumW = 0.0f;
                float sumV = 0.0f;
                if (blend > 0.0f)
                {
                    const auto addSide = [&](int side, int d, int param) {
                        if (d >= blend)
                        {
                            return;
                        }
                        const float w = 1.0f - static_cast<float>(d) / blend;
                        sumW += w;
                        sumV += w * p[static_cast<size_t>(i) * kSides + side][static_cast<size_t>(param)];
                    };
                    addSide(kSideLeft, x, y);
                    addSide(kSideRight, kSize - 1 - x, y);
                    addSide(kSideTop, y, x);
                    addSide(kSideBottom, kSize - 1 - y, x);
                }
                const float own = tileLum[static_cast<size_t>(y) * kSize + x];
                float value = own;
                if (sumW > 0.0f)
                {
                    const float clamped = sumW > 1.0f ? 1.0f : sumW;
                    value = own * (1.0f - clamped) + sumV * (clamped / sumW);
                }
                h[static_cast<size_t>(y) * kSize + x] = value;
            }
        }
    }

    // Turn 606: smooth the tile's height field before the normals and the parallax depth are taken from it. The
    // field is luminance, so a one-texel line of bright art (lettering, a window frame, the weave of a brick) was
    // a one-texel wall in the relief — at the deeper height the user asked for those spikes dominated and the
    // slopes jumped in a single texel. Each pass is a separable [1 2 1]/4 blur with the tile's own edges clamped;
    // the padding (the neighbour's texels) is built from these smoothed fields afterwards, so the relief still
    // runs on into the neighbour. A blur leaves the slope of a ramp alone (a linear height keeps its gradient), so
    // the depth the height scale asks for survives — it is the texel-to-texel steps that get soft shoulders.
    if (config.mSmoothPasses > 0)
    {
        std::vector<float> tmp(static_cast<size_t>(kSize) * kSize);
        for (int i = 0; i < tileCount; i++)
        {
            if (!reliefValid[static_cast<size_t>(i)])
            {
                continue;
            }
            std::vector<float>& h = finalH[static_cast<size_t>(i)];
            for (int pass = 0; pass < config.mSmoothPasses; pass++)
            {
                for (int y = 0; y < kSize; y++)
                {
                    for (int x = 0; x < kSize; x++)
                    {
                        const float l = h[static_cast<size_t>(y) * kSize + (x > 0 ? x - 1 : 0)];
                        const float r = h[static_cast<size_t>(y) * kSize + (x + 1 < kSize ? x + 1 : kSize - 1)];
                        tmp[static_cast<size_t>(y) * kSize + x] =
                            0.25f * (l + r) + 0.5f * h[static_cast<size_t>(y) * kSize + x];
                    }
                }
                for (int y = 0; y < kSize; y++)
                {
                    const int yu = y > 0 ? y - 1 : 0;
                    const int yd = y + 1 < kSize ? y + 1 : kSize - 1;
                    for (int x = 0; x < kSize; x++)
                    {
                        h[static_cast<size_t>(y) * kSize + x] =
                            0.25f * (tmp[static_cast<size_t>(yu) * kSize + x] + tmp[static_cast<size_t>(yd) * kSize + x]) +
                            0.5f * tmp[static_cast<size_t>(y) * kSize + x];
                    }
                }
            }
        }
    }

    const float slopeScale = config.mHeightScale * 32.0f;
    for (int i = 0; i < tileCount; i++)
    {
        if (!artValid[static_cast<size_t>(i)])
        {
            continue;
        }
        Result& result = (*pOut)[static_cast<size_t>(i)];
        result.mWidth = kPadSize;
        result.mHeight = kPadSize;
        const TileInput& tile = tiles[static_cast<size_t>(i)];

        // Padded albedo: the tile's own pixels in the interior, the neighbour's real texels around it.
        result.mArt.assign(static_cast<size_t>(kPadSize) * kPadSize, tile.mPixels[0]);
        for (int y = 0; y < kSize; y++)
        {
            for (int x = 0; x < kSize; x++)
            {
                result.mArt[static_cast<size_t>(y + kPadPx) * kPadSize + (x + kPadPx)] =
                    tile.mPixels[y * kSize + x];
            }
        }
        const auto artPad = [&](int side, int t, int depth) -> unsigned int {
            const PadSource& src = padSrc[static_cast<size_t>(i) * kSides + side];
            return SourcePixel(tiles[static_cast<size_t>(src.mTile)], src.mSide, src.mReverse, t,
                               src.mReplicate ? 0 : depth);
        };
        for (int d = 1; d <= kPadPx; d++)
        {
            const int srcDepth = d - 1;
            for (int t = 0; t < kSize; t++)
            {
                result.mArt[static_cast<size_t>(t + kPadPx) * kPadSize + (kPadPx - d)] =
                    artPad(kSideLeft, t, srcDepth);
                result.mArt[static_cast<size_t>(t + kPadPx) * kPadSize + (kPadPx + kSize + d - 1)] =
                    artPad(kSideRight, t, srcDepth);
                result.mArt[static_cast<size_t>(kPadPx - d) * kPadSize + (t + kPadPx)] =
                    artPad(kSideTop, t, srcDepth);
                result.mArt[static_cast<size_t>(kPadPx + kSize + d - 1) * kPadSize + (t + kPadPx)] =
                    artPad(kSideBottom, t, srcDepth);
            }
        }
        for (int y = 0; y < kPadPx; y++)
        {
            for (int x = 0; x < kPadPx; x++)
            {
                result.mArt[static_cast<size_t>(y) * kPadSize + x] =
                    result.mArt[static_cast<size_t>(y) * kPadSize + kPadPx];
                result.mArt[static_cast<size_t>(y) * kPadSize + (kPadSize - 1 - x)] =
                    result.mArt[static_cast<size_t>(y) * kPadSize + (kPadSize - 1 - kPadPx)];
                result.mArt[static_cast<size_t>(kPadSize - 1 - y) * kPadSize + x] =
                    result.mArt[static_cast<size_t>(kPadSize - 1 - y) * kPadSize + kPadPx];
                result.mArt[static_cast<size_t>(kPadSize - 1 - y) * kPadSize + (kPadSize - 1 - x)] =
                    result.mArt[static_cast<size_t>(kPadSize - 1 - y) * kPadSize + (kPadSize - 1 - kPadPx)];
            }
        }

        // Turn 831: the specular map from the padded albedo (the same layout, so the shader samples both with
        // TileTextureUv). A texel's luminance is its specular strength (the game's art is drawn already shaded: a
        // chrome strip, a lamp lens, a window or white paint are pale, rubber and matte paint are dark); the local
        // luminance step says how busy the surface is — a smooth bright face is glossy, a noisy one matte — and a
        // neutral (unsaturated) bright texel reflects the sky, a saturated paint does not.
        if (config.mSpec)
        {
        result.mSpec.assign(static_cast<size_t>(kPadSize) * kPadSize, PackRgba(0.0f, 0.0f, 0.0f, 1.0f));
        const auto specLuma = [&result](int px, int py) -> float {
            const unsigned int p = result.mArt[static_cast<size_t>(py) * kPadSize + px];
            return (0.299f * static_cast<float>(p & 0xFFu) + 0.587f * static_cast<float>((p >> 8) & 0xFFu) +
                    0.114f * static_cast<float>((p >> 16) & 0xFFu)) / 255.0f;
        };
        for (int y = 0; y < kPadSize; y++)
        {
            for (int x = 0; x < kPadSize; x++)
            {
                const unsigned int p = result.mArt[static_cast<size_t>(y) * kPadSize + x];
                const float r = static_cast<float>(p & 0xFFu) / 255.0f;
                const float g = static_cast<float>((p >> 8) & 0xFFu) / 255.0f;
                const float b = static_cast<float>((p >> 16) & 0xFFu) / 255.0f;
                const float luma = 0.299f * r + 0.587f * g + 0.114f * b;
                const float cmax = r > g ? (r > b ? r : b) : (g > b ? g : b);
                const float cmin = r < g ? (r < b ? r : b) : (g < b ? g : b);
                const float sat = cmax > 1e-4f ? (cmax - cmin) / cmax : 0.0f;
                const int xl = x > 0 ? x - 1 : x, xr = x + 1 < kPadSize ? x + 1 : x;
                const int yu = y > 0 ? y - 1 : y, yd = y + 1 < kPadSize ? y + 1 : y;
                float step = fabsf(specLuma(xr, y) - specLuma(xl, y)) + fabsf(specLuma(x, yd) - specLuma(x, yu));
                step = step > 1.0f ? 1.0f : step;
                const float brightRaw = (luma - 0.32f) / (0.86f - 0.32f);
                const float bright = brightRaw < 0.0f ? 0.0f : (brightRaw > 1.0f ? 1.0f : brightRaw);
                float gloss = 0.20f + 0.78f * bright - 0.85f * step;
                gloss = gloss < 0.0f ? 0.0f : (gloss > 1.0f ? 1.0f : gloss);
                float env = bright * (1.0f - 0.65f * sat);
                env = env < 0.0f ? 0.0f : (env > 1.0f ? 1.0f : env);
                result.mSpec[static_cast<size_t>(y) * kPadSize + x] = PackRgba(bright, gloss, env, 1.0f);
            }
        }
        // Turn 1005: A says where the window panes are: 255 no pane, less for a pane (a dark one 96, a lit one 0).
        if (!tile.mCutOut && !tile.mRoad && !tile.mWater)
        {
            std::vector<unsigned char> panes;
            PortTilePanes::Find(tile.mPixels, &panes);
            for (int at = 0; at < kSize * kSize; at++)
            {
                if (panes[static_cast<size_t>(at)])
                {
                    unsigned int& texel =
                        result.mSpec[static_cast<size_t>(at / kSize + kPadPx) * kPadSize + (at % kSize + kPadPx)];
                    texel = (texel & 0x00FFFFFFu) | (panes[static_cast<size_t>(at)] == 2 ? 0u : 96u << 24);
                }
            }
        }
        // Turn 1007: a flight of steps says so in the A of the border's corner, which no picture reaches: how many
        // steps, and beside it the row of the first line in eighths of a texel.
        if (const PortTileSteps::Flight* pFlight = tile.mCutOut ? nullptr : PortTileSteps::Find(tile.mPixels))
        {
            const unsigned int line = static_cast<unsigned int>(pFlight->mLine * 8.0f + 0.5f);
            result.mSpec[0] = (result.mSpec[0] & 0x00FFFFFFu) | (static_cast<unsigned int>(pFlight->mCount) << 24);
            result.mSpec[1] = (result.mSpec[1] & 0x00FFFFFFu) | (line << 24);
            stats.mStepTiles++;
        }
        }

        if (!reliefValid[static_cast<size_t>(i)] || roadFlat[static_cast<size_t>(i)])
        {
            continue;  // cut-out art, or a road tile with its relief off: padded albedo only, the flat normal stands in
        }
        // Padded height field, then the normal map from it: the interior is this tile's ramped height, the padding
        // the neighbour's (or the opposite side's) own height, so the relief runs on across the seam.
        std::vector<float> hp(static_cast<size_t>(kPadSize) * kPadSize, 0.0f);
        const std::vector<float>& h = finalH[static_cast<size_t>(i)];
        for (int y = 0; y < kSize; y++)
        {
            for (int x = 0; x < kSize; x++)
            {
                hp[static_cast<size_t>(y + kPadPx) * kPadSize + (x + kPadPx)] =
                    h[static_cast<size_t>(y) * kSize + x];
            }
        }
        const auto heightPad = [&](int side, int t, int depth) -> float {
            const PadSource& src = padSrc[static_cast<size_t>(i) * kSides + side];
            if (!reliefValid[static_cast<size_t>(src.mTile)])
            {
                return 0.5f;
            }
            int tt = src.mReverse ? (kSize - 1 - t) : t;
            if (tt < 0)
            {
                tt = 0;
            }
            else if (tt >= kSize)
            {
                tt = kSize - 1;
            }
            int d = src.mReplicate ? 0 : depth;
            if (d < 0)
            {
                d = 0;
            }
            else if (d >= kSize)
            {
                d = kSize - 1;
            }
            int x = 0, y = 0;
            switch (src.mSide)
            {
            case kSideLeft:
                x = d;
                y = tt;
                break;
            case kSideRight:
                x = kSize - 1 - d;
                y = tt;
                break;
            case kSideTop:
                x = tt;
                y = d;
                break;
            default:
                x = tt;
                y = kSize - 1 - d;
                break;
            }
            return finalH[static_cast<size_t>(src.mTile)][static_cast<size_t>(y) * kSize + x];
        };
        for (int d = 1; d <= kPadPx; d++)
        {
            const int srcDepth = d - 1;
            for (int t = 0; t < kSize; t++)
            {
                hp[static_cast<size_t>(t + kPadPx) * kPadSize + (kPadPx - d)] = heightPad(kSideLeft, t, srcDepth);
                hp[static_cast<size_t>(t + kPadPx) * kPadSize + (kPadPx + kSize + d - 1)] =
                    heightPad(kSideRight, t, srcDepth);
                hp[static_cast<size_t>(kPadPx - d) * kPadSize + (t + kPadPx)] = heightPad(kSideTop, t, srcDepth);
                hp[static_cast<size_t>(kPadPx + kSize + d - 1) * kPadSize + (t + kPadPx)] =
                    heightPad(kSideBottom, t, srcDepth);
            }
        }
        for (int y = 0; y < kPadPx; y++)
        {
            for (int x = 0; x < kPadPx; x++)
            {
                hp[static_cast<size_t>(y) * kPadSize + x] = hp[static_cast<size_t>(y) * kPadSize + kPadPx];
                hp[static_cast<size_t>(y) * kPadSize + (kPadSize - 1 - x)] =
                    hp[static_cast<size_t>(y) * kPadSize + (kPadSize - 1 - kPadPx)];
                hp[static_cast<size_t>(kPadSize - 1 - y) * kPadSize + x] =
                    hp[static_cast<size_t>(kPadSize - 1 - y) * kPadSize + kPadPx];
                hp[static_cast<size_t>(kPadSize - 1 - y) * kPadSize + (kPadSize - 1 - x)] =
                    hp[static_cast<size_t>(kPadSize - 1 - y) * kPadSize + (kPadSize - 1 - kPadPx)];
            }
        }
        result.mNormal.assign(static_cast<size_t>(kPadSize) * kPadSize, FlatPixel());
        const std::vector<float>& wall = masonry[static_cast<size_t>(i)];
        for (int y = 0; y < kPadSize; y++)
        {
            for (int x = 0; x < kPadSize; x++)
            {
                const float left = hp[static_cast<size_t>(y) * kPadSize + (x > 0 ? x - 1 : 0)];
                const float right = hp[static_cast<size_t>(y) * kPadSize + (x + 1 < kPadSize ? x + 1 : kPadSize - 1)];
                const float up = hp[static_cast<size_t>(y > 0 ? y - 1 : 0) * kPadSize + x];
                const float down = hp[static_cast<size_t>(y + 1 < kPadSize ? y + 1 : kPadSize - 1) * kPadSize + x];
                const float nx = -(right - left) * slopeScale;
                const float ny = -(down - up) * slopeScale;
                const float nz = 1.0f;
                const float inv = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz);
                // Turn 1009: B is the share of wall, for the shader's grain and gloss; Z follows from X and Y.
                const size_t wx = static_cast<size_t>(std::min(std::max(x - kPadPx, 0), kSize - 1));
                const size_t wy = static_cast<size_t>(std::min(std::max(y - kPadPx, 0), kSize - 1));
                result.mNormal[static_cast<size_t>(y) * kPadSize + x] =
                    PackRgba(nx * inv * 0.5f + 0.5f, ny * inv * 0.5f + 0.5f, wall.empty() ? 1.0f : wall[wy * kSize + wx],
                             hp[static_cast<size_t>(y) * kPadSize + x]);
            }
        }
    }

    for (int s = 0; s < sideCount; s++)
    {
        const int tile = s / kSides;
        if (!reliefValid[static_cast<size_t>(tile)])
        {
            continue;
        }
        if (matchedSide[static_cast<size_t>(s)])
        {
            stats.mMatchedSides++;
        }
        else if (!wrapSide[static_cast<size_t>(s)])
        {
            stats.mOpenSides++;
        }
    }
    stats.mMeanMatchedEdgeDiff = matchedDiffCount > 0 ? matchedDiffSum / static_cast<float>(matchedDiffCount) : 0.0f;
    if (pStats)
    {
        *pStats = stats;
    }
}
} // namespace PortTileRelief
