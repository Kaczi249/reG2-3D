// Per-tile relief maps (turn 543): a tangent-space normal map and a one-tile-padded albedo for every 64x64 level
// tile, derived from the tile's own luminance with its seams made continuous against the tiles the map actually
// puts next to it.
//
// The level's tiles are NOT independent pictures: many are pieces of one larger drawing laid side by side in the
// map (a facade split over tiles, a road with a pavement edge) and others repeat (grass, asphalt). A relief derived
// from one tile's pixels alone either wraps around at its edge (GL_REPEAT) or drops to flat there, so the bumps of
// two neighbours do not line up and a visible seam runs along every tile boundary. The bake knows which tile sides
// touch which (the captured triangles share their world edges); this module takes that adjacency plus the tile
// pixels and produces one map per tile whose border heights agree across every matched seam. The same adjacency
// pads the albedo and the relief map by kPad texels on each side (the neighbour's own texels, or the tile's own
// opposite side for a repeating tile), so the parallax pass can slide the sample across a seam without leaving
// the real art.
#pragma once

#include <vector>

namespace PortTileRelief
{
const int kTileSize = 64;
// Turn 562: 8 texels of neighbour art on every side, so the parallax slide (REG2_3D_PARALLAX, default 5 texels)
// can cross a tile edge at a grazing view without hitting the clamp.
const int kPad = 8;
const int kPaddedSize = kTileSize + 2 * kPad;

// One tile's pixels as the world builder loaded them: 64x64, RGBA in little-endian bytes (R = p & 0xFF).
struct TileInput
{
    const unsigned int* mPixels;
    int mWidth;
    int mHeight;
    bool mCutOut;  // a cut-out tile (fence, lamp, scaffolding) keeps the flat normal: its holes make relief noise
    bool mWater;   // a water tile is left alone (SceneWater owns its normal) and keeps its raw 64x64 texture
    // Turn 624: a carriageway tile (road, with painted lane lines, arrows, crossings). It stays in the seam and
    // height graph — the kerb's padding still continues onto the road's art and its border profile still agrees
    // with the pavement — but with Config::mRoadRelief off its own output is the padded albedo only: the flat
    // normal stands in, so the paint is flat paint and not a raised ridge with a shadow along it.
    bool mRoad;
};

// Sides of a tile, the index used by Seam and the output builder: 0 = left (x = 0, t = y), 1 = right (x = w-1,
// t = y), 2 = top (y = 0, t = x), 3 = bottom (y = h-1, t = x).
enum
{
    kSideLeft = 0,
    kSideRight = 1,
    kSideTop = 2,
    kSideBottom = 3
};

// One observed seam in the level: side mSideA of tile mTileA lies against side mSideB of tile mTileB. mReverseA /
// mReverseB are true when that side's t coordinate runs backwards along the shared world edge; the two sides match
// pixel for pixel when the flags are equal, and t of A matches (63 - t) of B when they differ. mCount is how many
// times the map shows this same pair.
struct Seam
{
    int mTileA;
    int mSideA;
    bool mReverseA;
    int mTileB;
    int mSideB;
    bool mReverseB;
    int mCount;
};

struct Config
{
    // Relief height in level cells for a full 0..1 luminance range. The normal's slope is this times the luminance
    // gradient over the 64 texels (so 0.70 gives ~4.3 slope on a strong two-texel edge). With the smoothing below
    // the measured tilt of the stored normals is 29.4 deg mean / 60.7 deg at the 90th percentile (turn 562's 0.14
    // smoothed 0 passes was 19.6 / 42.2, turn 546's 0.05 was 8.0 / 18.0) and the texel-to-texel tilt step drops
    // 13.0 -> 8.8 deg mean — deeper and smoother at once. `REG2_3D_BUMPHEIGHT` overrides it at load.
    // Turn 1006: 0.11, near the depth the parallax walks (6 texels of 64); 0.70 belonged to the luminance heights.
    float mHeightScale = 0.11f;
    // How many texels inside the tile the seam profile is ramped into (both sides end at the same border height).
    float mEdgeBlendPx = 4.0f;
    // Mean absolute RGB difference (0..1) an edge pair must beat to be treated as a continuous seam.
    float mMatchThreshold = 0.05f;
    // Consensus passes over the side graph so sides joined by seams share one border profile.
    int mRelaxPasses = 24;
    // Turn 606: separable [1 2 1]/4 smoothing passes over the tile's height field before the normals and the
    // parallax depth are taken from it (the tile's own edges clamped, the neighbour's padding built from the
    // smoothed fields after). Softens the one-texel luminance steps so the deeper relief has smooth shoulders
    // (sigma grows as sqrt(passes/2) texels: 6 passes is ~1.7). 0 gives the unsmoothed turn-562 maps back;
    // `REG2_3D_BUMPBLUR` overrides it at load.
    // Turn 1006: 1, for the shaped heights have edges of their own.
    int mSmoothPasses = 1;
    // Turn 624: give the road tiles (TileInput::mRoad) a relief map of their own. Off by default: the bright
    // painted markings become raised ridges with a dark side under the sun (and slide in the parallax), which is
    // not what painted paint does.
    // Turn 1007: on, for the shaped heights leave the paint out. `REG2_3D_BUMPROAD=0` lays the roads flat again.
    bool mRoadRelief = true;
    // Turn 1006: heights from the picture's structure (tile_height.hpp). `REG2_3D_BUMPSHAPE=0` takes the luminance again,
    // with the depth and the smoothing it had.
    bool mShape = true;
    // Turn 884: build the tile specular map (Result::mSpec). Only the full shaders read it — the Android low
    // profile (REG2_LOW) drops every specular term from Shade, so a phone would generate and upload ~20 MB of
    // textures nothing samples. world3d.cpp sets this from the shader profile; `REG2_3D_TILESPEC=1` forces it on.
    bool mSpec = true;
};

// Output for one tile: mNormal is kPaddedSize x kPaddedSize RGBA8, R/G/B = tangent-space normal * 0.5 + 0.5
// (T = +u / right, B = +v / down, N = out of the surface), A = height 0..255 (for the parallax pass). mArt is the
// same padded albedo (RGBA in the tile's pixel layout). A cut-out tile and (with mRoadRelief off) a road tile
// have only mArt (the flat normal stands in for their relief); a water tile has neither and keeps its raw 64x64
// texture.
struct Result
{
    std::vector<unsigned int> mNormal;
    std::vector<unsigned int> mArt;
    // Turn 831: the tile's specular map (kPaddedSize x kPaddedSize, the albedo's layout): R specular strength (the
    // art's bright pixels: chrome, glass, lamp lenses, white paint), G gloss (smooth bright surfaces are glossy,
    // busy dark ones matte), B how much of the sky the surface reflects (neutral bright = metal/glass), A 255 or
    // less where the tile has a window pane (turn 1005, tile_panes.hpp).
    // Built from the padded albedo for every tile with art (cut-outs and road tiles too).
    std::vector<unsigned int> mSpec;
    int mWidth;
    int mHeight;
};

struct Stats
{
    int mTiles;
    int mMatchedSides;
    int mWrapSides;
    int mOpenSides;
    int mSeamPairs;
    int mStepTiles;  // tiles that carry a flight of steps (tile_steps.hpp)
    int mRoadTiles;  // road tiles kept in the graph whose relief output was dropped to the flat normal (turn 611)
    float mMeanMatchedEdgeDiff;
    // Residual height difference across the matched seams after the border profiles converged (0..1 luminance).
    float mSeamProfileResidualMean;
    float mSeamProfileResidualMax;
};

void Build(const std::vector<TileInput>& tiles, const std::vector<Seam>& seams, const Config& config,
           std::vector<Result>* pOut, Stats* pStats = nullptr);
} // namespace PortTileRelief
