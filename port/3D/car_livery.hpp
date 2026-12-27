// Runtime car livery library: scans a top-down vehicle sprite and turns it into a posterised lacquer plan plus
// the flat ink colours of its details, for the 3D car models.
//
// Turn 970 — the library is a quantiser, not a filter. A GTA2 car sprite is a 40-70 px top-down drawing: a few
// flat inks (the body paint with its shade ramp, a second paint for a two-tone car, white, grey, black, the lamp
// colours) plus the artist's smooth shading (gloss streaks, soft shadows, anti-aliased edges). The sprite's
// colours are quantised into a handful of families (k-means in a shade-tolerant space, families merged by hue),
// the solid chromatic families become lacquer segments, and every other family is an ink drawn only where it is
// thick enough to be a shape (a 3x3 cross of the same kind of ink): a streak, a seam, a glint or an anti-aliased
// edge has no such core and falls back to the lacquer. `Analysis::mFlat` is the result — one flat colour per
// sprite pixel — and `models3d_draw.cpp`'s car sheet (BuildCarSheet) reads it pixel by pixel for the plan tile
// and the end panels, so the body is one even lacquer and the details (checkers, stripes, lamps, emblems) are
// flat-coloured shapes with hard edges. The flank and roof tiles wear the lacquer of their own segment.
#pragma once

#include <vector>

namespace PortCarLivery
{
constexpr int kMaxSegments = 4;

struct Segment
{
    float mColour[3];         // 0..1, the lacquer colour with the car-paint shade applied
    float mRaw[3];            // 0..1, the median of the segment's own pixels before the shade
    float mShare;             // share of the sprite's opaque area the segment covers
};

struct Analysis
{
    int mWidth = 0;
    int mHeight = 0;
    int mCount = 0;
    Segment mSegments[kMaxSegments];

    // Per source pixel. `mLabel` is the livery segment (0..mCount-1) or 255 when the pixel is art detail (glass,
    // chrome, lamps, stripes, shut lines, the silhouette outline). `mPaint` is 255 on livery paint (sampled
    // bilinearly by the sheet so the lacquer edge fades across the art texel). `mDetail` is 255 on details that
    // should be sharpened. mFillLabel gives every opaque pixel the nearest livery segment (255 when none is near),
    // so the plan can lacquer the outline ring and panel gaps with the colour beside them.
    std::vector<unsigned char> mLabel;
    std::vector<unsigned char> mPaint;
    std::vector<unsigned char> mDetail;
    std::vector<unsigned char> mFillLabel;
    // Turn 970: the posterised plan — one flat 0xAABBGGRR colour per source pixel (alpha 0 = transparent): the
    // segment's lacquer on livery pixels, the flat colour of the quantised ink on detail pixels. The sheet reads
    // it pixel by pixel (no resampling of the art), so edges stay hard and the lacquer is one even colour.
    std::vector<unsigned int> mFlat;

    // Region colours (0..1, shade applied): the largest segment, the dominant segment of the plan/top, of the
    // rim band (the sides), of the front (the sprite's last rows) and of the rear (its first rows).
    float mDominant[3] = {0.0f, 0.0f, 0.0f};
    float mTop[3] = {0.0f, 0.0f, 0.0f};
    float mSide[3] = {0.0f, 0.0f, 0.0f};
    float mFront[3] = {0.0f, 0.0f, 0.0f};
    float mRear[3] = {0.0f, 0.0f, 0.0f};
    int mDominantId = -1;
    int mTopId = -1;
    int mSideId = -1;
    int mFrontId = -1;
    int mRearId = -1;
    // The sheet's flat roof tile (models3d_draw.cpp: BuildCarSheet, the roof faces of the model address it): the
    // top region's colour, except on a sprite whose cabin the art paints as one folding roof (soft top) — the
    // six cars Beamer, Minx, Morton, Maurice, Arachnid, T-Rex — where the band is a livery segment of its own
    // and the roof tile wears that roof colour (turn 878, 880).
    float mRoof[3] = {0.0f, 0.0f, 0.0f};
};

struct Options
{
    float mShade = 0.80f;
    int mRimColumns = 0;
    // AnalyzeCarSpritePaint's class map (R glass, G paint, B material class * 36, A opaque), or null.
    const unsigned int* mClassMap = nullptr;
    // Turn 960: the sprite's fixed (shared) part — one byte per source pixel, 255 where the pixel keeps its
    // colour in every livery variant of the car (the palette entry is the same in the sprite's own palette and in
    // every remap palette the car can be painted with: tools/cars/car_livery_fixed.py). Those pixels are not the
    // livery's paint: the body segments ignore them and they become a lacquer segment of their own. Null on a
    // sprite without a fixed part.
    const unsigned char* mFixedMask = nullptr;
    // The old single paint colour (0..1, already shaded) — kept as the caller's fallback when no segment is found.
    float mFallback[3] = {0.0f, 0.0f, 0.0f};
};

// Scans the sprite. `pixels` are the sprite's RGBA texels as the game stores them (0xAABBGGRR: red in the low
// byte, alpha in the top one). Returns false only when the input is unusable; a sprite with no recoverable livery
// yields mCount 0 and Usable() false, so the caller keeps its old single-colour path.
bool Analyze(const unsigned int* pixels, int w, int h, const Options& options, Analysis* pOut);

bool Usable(const Analysis& analysis);
bool SegmentColour(const Analysis& analysis, int id, float out[3]);
// The dominant segment inside a rectangle of the canvas (inclusive pixel bounds); -1 when there is no livery paint.
int DominantSegmentIn(const Analysis& analysis, int x0, int y0, int x1, int y1);
// Colour at a source pixel: its own segment, else the nearest lacquer segment (mFillLabel), else the fallback.
bool ColourAt(const Analysis& analysis, float x, float y, const float fallback[3], float out[3]);
// True when an RGB colour (0..1) matches one of the livery segments within the shade range the analysis accepts.
bool IsLiveryColour(const Analysis& analysis, float r, float g, float b);
// Bilinear weights (0..1) of livery paint and detail at source coordinates.
float PaintWeightAt(const Analysis& analysis, float x, float y);
float DetailWeightAt(const Analysis& analysis, float x, float y);
// Sharpens the detail pixels of a Lanczos-upscaled sprite with a 5-tap unsharp mask masked by mDetail, so glass
// edges, stripes, emblems, lamps and shut lines come out crisp while the lacquer panels stay smooth. `pSource`,
// `sourceW` and `sourceH` (the sprite's own pixels, the same canvas the analysis scanned) cap the mask at the
// art's own colours: a texel may be pulled back to the darkest or brightest source pixel around it, never past.
void SharpenDetail(std::vector<unsigned int>& pixels, int w, int h, const Analysis& analysis, int scale, float amount,
                   const unsigned int* pSource, int sourceW, int sourceH);
} // namespace PortCarLivery
