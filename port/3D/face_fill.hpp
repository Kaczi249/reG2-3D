#pragma once

// The faces the 3D view needs and the map leaves out. GTA2's maps are drawn for a camera straight above, so the
// underside of a bridge, the walls of a tunnel and the road under a deck have no tile. ComputeFaceFills finds them
// from the level's blocks alone and paints each with a tile the map uses beside it, so any map gets them, also one
// made for the top-down view by somebody else. The rule is the one of the map editor (tools/editor3d/mapeditor3d.py,
// auto_fill); tools/editor3d/autofill.py writes the same rows as CSV, to compare the two.
#include <functional>
#include <vector>

namespace PortFaceFill
{
enum Side
{
    kLeft = 0,   // -x
    kRight = 1,  // +x
    kTop = 2,    // -y
    kBottom = 3, // +y
    kLid = 4,
    kUnder = 5 // the lid's underside
};

// A block as the map file has it: the words of the four walls and the lid (the order of Side), arrows, slope.
struct Block
{
    unsigned short mWord[5];
    unsigned char mArrows;
    unsigned char mSlope;
    bool mExists;
};

enum class Kind : unsigned char
{
    kWall,    // the side of a house, a pier or a tunnel under a deck
    kCeiling, // the underside of a deck, a roof or the storey above
    kRoad     // the road, rails, water or grass that goes on under a deck
};
// As the CSV's `kind` column has it: gap:wall, gap:ceiling, bridge:road.
const char* KindName(Kind kind);

struct Fill
{
    unsigned char mX, mY, mLevel, mSide;
    unsigned short mWord; // the tile, and its mirror and turn in bits 13..15
    bool mRamp;           // the face follows the block's slope
    signed char mShade;   // the face-shade group of the face the tile was taken from, -1 for none
    Kind mKind;
};

inline constexpr int kSize = 256;
inline constexpr int kLevels = 8;
inline constexpr int Index(int x, int y, int level)
{
    return (level * kSize + y) * kSize + x;
}

// `blocks` holds kSize * kSize * kLevels blocks by Index; `cutOut` says whether a tile (1..1023) has a transparent
// pixel, or no picture at all. The result is sorted by level, y, x and side.
std::vector<Fill> ComputeFaceFills(const std::vector<Block>& blocks, const std::function<bool(int)>& cutOut);
} // namespace PortFaceFill
