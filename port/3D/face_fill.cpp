#include "face_fill.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <tuple>
#include <utility>

namespace PortFaceFill
{
namespace
{
constexpr int kTileMask = 0x3FF;
constexpr int kBitWall = 0x400;
constexpr int kBitBullet = 0x800;
constexpr int kBitFlat = 0x1000;
// From here on the numbers are no surfaces: a map paints nothing with them, and the game gives them to the doors of its
// scripts (gtx_0x106C::GetFirstFreeReservedTileIdx), so one may be empty in the style and full in the running game.
constexpr int kFirstSpriteTile = 992;
constexpr int kStep[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
// The face-shade groups (PortPass3D::FaceShadeGroups) by side.
constexpr signed char kShadeGroup[5] = {0, 1, 3, 2, 4};

enum class Shape
{
    kFlat,
    kRamp,
    kDiagonal,
    kPart
};

Shape ShapeOf(int slope)
{
    const int bits = slope & 0xFC;
    return bits == 0 || bits == 0xFC ? Shape::kFlat
           : bits < 0xB4             ? Shape::kRamp
           : bits < 0xD4             ? Shape::kDiagonal
                                     : Shape::kPart;
}

// The side on which a ramp reaches the ceiling of its storey, -1 when it ends lower.
int RampHighSide(int slope)
{
    const int step = (slope >> 2) & 63;
    int direction; // 0 high at -y, 1 at +y, 2 at -x, 3 at +x
    if (step <= 8)
    {
        if (step % 2 != 0)
        {
            return -1;
        }
        direction = (step - 1) >> 1;
    }
    else if (step <= 40)
    {
        if ((step - 9) % 8 != 7)
        {
            return -1;
        }
        direction = (step - 9) / 8;
    }
    else
    {
        direction = step - 41;
    }
    static const int kSides[4] = {kTop, kBottom, kLeft, kRight};
    return kSides[direction & 3];
}

// What a cell is, for the spreading view. The grid has one level more than the map: the air over it.
enum Flag : uint32_t
{
    kFlagLid = 1u << 0,      // an opaque flat lid
    kFlagSlope = 1u << 1,    // a ramp block
    kFlagSlab = 1u << 2,     // a ramp with an opaque surface
    kFlagCorner = 1u << 3,   // the solid half of a diagonal block with an opaque lid
    kFlagArt = 1u << 5,      // painted from above
    kFlagBare = 1u << 6,     // a road, pavement or field with no tile
    kFlagWay = 1u << 7,      // carries arrows: a street or a track
    kFlagWalled = 1u << 8,   // walls of its own and no ground to stand on
    kFlagRoof = 1u << 9,     // something opaque over it
    kFlagFloor = 1u << 10,   // something painted under it
    kFlagOverBare = 1u << 11,
    kFlagHouse = 1u << 12,
    kFlagSeen = 1u << 13,    // the view from the open air reaches it
    kFlagFilled = 1u << 14,  // its lid is in the result already
    kFlagWall = 1u << 16,    // four bits, one a side: hides the view
    kFlagStop = 1u << 20,    // four bits: stops people
    kFlagEdge = 1u << 24,    // four bits: the high end of a ramp
    kFlagPainted = 1u << 28  // four bits: a wall with a tile
};

class Filler
{
  public:
    Filler(const std::vector<Block>& blocks, const std::function<bool(int)>& cutOut)
        : mBlocks(blocks), mFlags(static_cast<size_t>(Index(0, 0, kLevels + 1)), 0)
    {
        int lids[1024] = {0}, walls[1024] = {0};
        for (const Block& block : blocks)
        {
            if (!block.mExists)
            {
                continue;
            }
            lids[block.mWord[kLid] & kTileMask]++;
            for (int side = 0; side < 4; side++)
            {
                const int word = block.mWord[side];
                walls[word & kTileMask] += (word & (kBitWall | kBitBullet)) != 0 ? 1 : 0;
            }
        }
        mCommonLid = std::max(1, static_cast<int>(std::max_element(lids + 1, lids + 1024) - lids));
        mCommonWall = std::max(1, static_cast<int>(std::max_element(walls + 1, walls + 1024) - walls));
        for (int tile = 1; tile < 1024; tile++)
        {
            mCutOut[tile] = tile >= kFirstSpriteTile || (lids[tile] > 0 && cutOut(tile));
        }
    }

    std::vector<Fill> Run()
    {
        Classify();
        Spread();
        Collect();
        FloorsUnderDecks();
        std::sort(mFills.begin(), mFills.end(), [](const Fill& a, const Fill& b) {
            return std::tie(a.mLevel, a.mY, a.mX, a.mSide) < std::tie(b.mLevel, b.mY, b.mX, b.mSide);
        });
        return std::move(mFills);
    }

  private:
    const Block* At(int x, int y, int level) const
    {
        if (x < 0 || y < 0 || level < 0 || x >= kSize || y >= kSize || level >= kLevels)
        {
            return NULL;
        }
        const Block& block = mBlocks[Index(x, y, level)];
        return block.mExists ? &block : NULL;
    }

    uint32_t FlagsAt(int x, int y, int level) const
    {
        return x < 0 || y < 0 || level < 0 || x >= kSize || y >= kSize || level > kLevels
                   ? 0
                   : mFlags[Index(x, y, level)];
    }

    // One of the flags with four bits, for the wall between a cell and its neighbour: either of the two may have it.
    bool Between(Flag flag, int x, int y, int level, int side) const
    {
        return (FlagsAt(x, y, level) & (static_cast<uint32_t>(flag) << side)) != 0 ||
               (FlagsAt(x + kStep[side][0], y + kStep[side][1], level) & (static_cast<uint32_t>(flag) << (side ^ 1))) != 0;
    }

    // A wall with art the eye cannot pass. One of a pair of opposite walls with the flat bit is the thin see-through
    // kind: a fence, a railing, the frame of a sign.
    static bool SolidWall(const Block& block, int side)
    {
        return (block.mWord[side] & kTileMask) != 0 && ((block.mWord[side] | block.mWord[side ^ 1]) & kBitFlat) == 0;
    }

    // A lid nobody sees through.
    bool SolidLid(const Block* pBlock) const
    {
        const int lid = pBlock ? pBlock->mWord[kLid] : 0;
        return (lid & kTileMask) != 0 && (lid & kBitFlat) == 0 && !mCutOut[lid & kTileMask];
    }

    static bool HasWallArt(const Block& block)
    {
        return ((block.mWord[0] | block.mWord[1] | block.mWord[2] | block.mWord[3]) & kTileMask) != 0;
    }

    void Classify()
    {
        // The two sides of a diagonal block that belong to its solid half (0xB4, 0xB8, 0xBC, 0xC0).
        static const int kDiagonalSolid[4][2] = {{kRight, kBottom}, {kLeft, kBottom}, {kRight, kTop}, {kLeft, kTop}};
        for (int level = 0; level < kLevels; level++)
        {
            for (int y = 0; y < kSize; y++)
            {
                for (int x = 0; x < kSize; x++)
                {
                    const Block* pBlock = At(x, y, level);
                    if (!pBlock)
                    {
                        continue;
                    }
                    const Block& block = *pBlock;
                    const int bits = block.mSlope & 0xFC;
                    const Shape shape = ShapeOf(block.mSlope);
                    const bool painted = (block.mWord[kLid] & kTileMask) != 0;
                    const bool opaque = painted && (block.mWord[kLid] & kBitFlat) == 0;
                    // A ramp is solid from its storey's bottom up to its slope, but the map paints only the slope: the
                    // side where it reaches the storey's ceiling is a wall with no tile of its own.
                    const int highSide = shape == Shape::kRamp && opaque ? RampHighSide(block.mSlope) : -1;
                    uint32_t flags = 0;
                    bool walled = false, tornLid = false;
                    for (int side = 0; side < 4; side++)
                    {
                        const int word = block.mWord[side];
                        const bool solid = SolidWall(block, side);
                        bool hides = solid;
                        if (shape == Shape::kPart) // a pillar or a thin wall: the side it covers from edge to edge
                        {
                            hides = bits == 0xD4 + side * 4;
                        }
                        else if (side == highSide)
                        {
                            hides = true;
                            flags |= static_cast<uint32_t>(kFlagEdge) << side;
                        }
                        else if (shape == Shape::kDiagonal)
                        {
                            const int* pSolid = kDiagonalSolid[((bits - 0xB4) >> 2) % 4];
                            hides = hides || side == pSolid[0] || side == pSolid[1];
                        }
                        flags |= hides ? static_cast<uint32_t>(kFlagWall) << side : 0u;
                        flags |= (word & kBitWall) != 0 ? static_cast<uint32_t>(kFlagStop) << side : 0u;
                        flags |= (word & kTileMask) != 0 ? static_cast<uint32_t>(kFlagPainted) << side : 0u;
                        walled = walled || solid;
                        tornLid = tornLid || ((word & kBitFlat) != 0 && (word & kTileMask) != 0);
                    }
                    if (shape != Shape::kPart)
                    {
                        const Block* pGround = At(x, y, level - 1);
                        const bool diagonal = shape == Shape::kDiagonal;
                        flags |= painted || diagonal ? kFlagArt : 0u;
                        flags |= !painted && (block.mSlope & 3) != 0 && !diagonal ? kFlagBare : 0u;
                        flags |= block.mArrows != 0 ? kFlagWay : 0u;
                        flags |= opaque && shape == Shape::kFlat ? kFlagLid : 0u;
                        flags |= shape == Shape::kRamp ? kFlagSlope : 0u;
                        flags |= opaque && shape == Shape::kRamp ? kFlagSlab : 0u;
                        flags |= opaque && diagonal && !tornLid ? kFlagCorner : 0u;
                        flags |= shape == Shape::kFlat && walled && !(pGround && (pGround->mSlope & 3) != 0) ? kFlagWalled
                                                                                                          : 0u;
                    }
                    mFlags[Index(x, y, level)] = flags;
                }
            }
        }
        for (int column = 0; column < kSize * kSize; column++)
        {
            bool over = false, under = false;
            for (int level = kLevels; level >= 0; level--)
            {
                uint32_t& flags = mFlags[column + Index(0, 0, level)];
                flags |= over || (flags & kFlagLid) != 0 ? kFlagRoof : 0u;
                over = over || (flags & (kFlagLid | kFlagSlab)) != 0;
            }
            for (int level = 0; level <= kLevels; level++)
            {
                uint32_t& flags = mFlags[column + Index(0, 0, level)];
                const uint32_t below = level > 0 ? mFlags[column + Index(0, 0, level - 1)] : 0u;
                const uint32_t art = kFlagSlope | kFlagArt, bare = kFlagSlope | kFlagBare;
                flags |= under || (flags & art) == art ? kFlagFloor : 0u;
                under = under || (flags & kFlagArt) != 0;
                flags |= (below & kFlagBare) != 0 || (flags & bare) == bare ? kFlagOverBare : 0u;
                flags |= (flags & kFlagWalled) != 0 && (flags & kFlagRoof) != 0 ? kFlagHouse : 0u;
            }
        }
        NearRoads();
    }

    // Off the roads and tracks nobody looks further than a dozen cells under a deck (lorne2e's whole country is one):
    // kFlagOverBare stays only within that distance of a floor or a way.
    void NearRoads()
    {
        std::vector<unsigned char> near(mFlags.size(), 0);
        for (int cell = 0; cell < static_cast<int>(mFlags.size()); cell++)
        {
            const uint32_t below = cell >= Index(0, 0, 1) ? mFlags[cell - Index(0, 0, 1)] : 0u;
            const uint32_t way = kFlagSlope | kFlagWay;
            near[cell] = (mFlags[cell] & kFlagFloor) != 0 || (below & kFlagWay) != 0 || (mFlags[cell] & way) == way;
        }
        // Twelve cells along x, and from there twelve along y.
        for (const int step : {1, kSize})
        {
            for (int first = 0; first < static_cast<int>(near.size()); first++)
            {
                if (first / step % kSize != 0)
                {
                    continue; // not the start of a row (a column)
                }
                bool from[kSize];
                for (int i = 0; i < kSize; i++)
                {
                    from[i] = near[first + i * step] != 0;
                }
                for (int i = 0; i < kSize; i++)
                {
                    for (int j = std::max(0, i - 12); from[i] && j <= std::min(kSize - 1, i + 12); j++)
                    {
                        near[first + j * step] = 1;
                    }
                }
            }
        }
        for (size_t cell = 0; cell < mFlags.size(); cell++)
        {
            mFlags[cell] &= near[cell] != 0 ? ~0u : ~static_cast<uint32_t>(kFlagOverBare);
        }
    }

    // Whether the view reaches this cell from one beside, over or under it that it has reached.
    bool Reached(int x, int y, int level) const
    {
        const uint32_t flags = FlagsAt(x, y, level);
        if ((flags & (kFlagHouse | kFlagSeen)) != 0)
        {
            return false;
        }
        const bool floor = (flags & kFlagFloor) != 0, overBare = (flags & kFlagOverBare) != 0;
        const uint32_t above = FlagsAt(x, y, level + 1), below = FlagsAt(x, y, level - 1);
        if ((above & kFlagSeen) != 0 && (above & kFlagSlab) == 0 && (flags & kFlagLid) == 0 &&
            ((flags & kFlagBare) == 0 || (flags & kFlagSlope) != 0) && (floor || overBare))
        {
            return true;
        }
        const bool reach = floor || ((below & kFlagSeen) != 0 && (below & kFlagLid) == 0);
        for (int side = 0; side < 4 && (reach || overBare); side++)
        {
            if ((FlagsAt(x + kStep[side][0], y + kStep[side][1], level) & kFlagSeen) != 0 &&
                !Between(kFlagWall, x, y, level, side) && (reach || !Between(kFlagStop, x, y, level, side)))
            {
                return true;
            }
        }
        return false;
    }

    // The view spreads from the open air sideways and down: not through walls, lids and slopes, not into a storey with
    // walls of its own that nobody can stand in (the map draws a block's walls for the eye outside it: a house), and into
    // a cell without painted ground below only where a street, a track or a path without a tile leads in and no collider
    // stops people. Upwards it does not spread: a room gets its ceiling at the next storey.
    void Spread()
    {
        std::vector<int> open;
        for (int cell = 0; cell < static_cast<int>(mFlags.size()); cell++)
        {
            if ((mFlags[cell] & (kFlagFloor | kFlagRoof)) == kFlagFloor)
            {
                mFlags[cell] |= kFlagSeen;
                open.push_back(cell);
            }
        }
        const auto visit = [&](int x, int y, int level) {
            if (x >= 0 && y >= 0 && level >= 0 && x < kSize && y < kSize && level <= kLevels && Reached(x, y, level))
            {
                mFlags[Index(x, y, level)] |= kFlagSeen;
                open.push_back(Index(x, y, level));
            }
        };
        while (!open.empty())
        {
            const int cell = open.back();
            open.pop_back();
            const int x = cell % kSize, y = cell / kSize % kSize, level = cell / (kSize * kSize);
            visit(x, y, level - 1);
            visit(x, y, level + 1);
            for (int side = 0; side < 4; side++)
            {
                visit(x + kStep[side][0], y + kStep[side][1], level);
            }
        }
    }

    // Whether a diagonal block stands on one that is solid in the same half of the cell: a tower's corner goes on through the
    // storeys and shows no underside. On another half it hangs over the open one (bil: the pipes on the towers at 46,114).
    bool SameHalf(int x, int y, int level) const
    {
        const Block* pBlock = At(x, y, level);
        const Block* pBelow = At(x, y, level - 1);
        return pBlock && pBelow && ShapeOf(pBelow->mSlope) == Shape::kDiagonal &&
               (((pBlock->mSlope & 0xFC) - (pBelow->mSlope & 0xFC)) >> 2) % 4 == 0;
    }

    // What the view borders on without a face is a wall of a house or a tunnel, a ceiling, or the ground under a bridge.
    // The outermost ring is the map's invisible barrier: filled, it would stand in the sea as a wall.
    void Collect()
    {
        const auto is = [](uint32_t flags, uint32_t flag) { return (flags & flag) != 0; };
        for (int level = 0; level < kLevels; level++)
        {
            for (int y = 1; y < kSize - 1; y++)
            {
                for (int x = 1; x < kSize - 1; x++)
                {
                    const uint32_t flags = FlagsAt(x, y, level), above = FlagsAt(x, y, level + 1);
                    const uint32_t below = FlagsAt(x, y, level - 1);
                    const bool closed = is(flags, kFlagRoof) && !is(flags, kFlagSeen) &&
                                        (is(flags, kFlagHouse) || !is(flags, kFlagFloor));
                    for (int side = 0; side < 4; side++)
                    {
                        const bool seenBeside = is(FlagsAt(x + kStep[side][0], y + kStep[side][1], level), kFlagSeen);
                        const bool rampSide = is(flags, static_cast<uint32_t>(kFlagEdge) << side) && is(flags, kFlagSeen) &&
                                              !Between(kFlagPainted, x, y, level, side);
                        if (seenBeside && (rampSide || (closed && !Between(kFlagWall, x, y, level, side))))
                        {
                            Add(x, y, level, side, Kind::kWall, {FacadeTile(x, y, level, side), 0, -1});
                        }
                    }
                    if (is(flags, kFlagBare) && is(above, kFlagRoof) &&
                        (is(flags, kFlagSlope) ? is(flags, kFlagSeen) : is(above, kFlagSeen) && !is(above, kFlagSlab)))
                    {
                        Add(x, y, level, kLid, Kind::kRoad, FloorTile(x, y, level));
                        mFlags[Index(x, y, level)] |= kFlagFilled;
                    }
                    if (is(below, kFlagSeen) && (is(below, kFlagLid) || (is(flags, kFlagRoof) && !is(flags, kFlagSeen)) ||
                                                 is(flags, kFlagSlab) || (is(flags, kFlagCorner) && !SameHalf(x, y, level))))
                    {
                        Add(x, y, level, kUnder, Kind::kCeiling, CeilingTile(x, y, level));
                    }
                }
            }
        }
    }

    // A tile with its mirror and turn (the word's bits 13..15) and the shade group of the face it was taken from.
    struct Art
    {
        int mTile;
        int mMode;
        signed char mShade;
    };

    static Art LidArt(const Block& block, signed char shade)
    {
        return {block.mWord[kLid] & kTileMask, (block.mWord[kLid] >> 13) & 7, shade};
    }

    void Add(int x, int y, int level, int side, Kind kind, Art art)
    {
        if (art.mTile <= 0 || art.mTile >= kFirstSpriteTile)
        {
            art.mTile = side >= kLid ? mCommonLid : mCommonWall;
            art.mMode = 0;
        }
        const Block* pBlock = At(x, y, level);
        Fill fill;
        fill.mX = static_cast<unsigned char>(x);
        fill.mY = static_cast<unsigned char>(y);
        fill.mLevel = static_cast<unsigned char>(level);
        fill.mSide = static_cast<unsigned char>(side);
        fill.mWord = static_cast<unsigned short>(art.mTile | art.mMode << 13);
        fill.mRamp = side == kLid && pBlock && ShapeOf(pBlock->mSlope) == Shape::kRamp;
        fill.mShade = art.mShade;
        fill.mKind = kind;
        mFills.push_back(fill);
    }

    // The tile of a wall the eye cannot pass, 0 without one.
    int WallTile(int x, int y, int level, int side) const
    {
        const Block* pBlock = At(x, y, level);
        const int tile = pBlock && SolidWall(*pBlock, side) ? pBlock->mWord[side] & kTileMask : 0;
        return tile < kFirstSpriteTile ? tile : 0;
    }

    // The tile of a wall the map leaves out: the same wall a storey higher or lower, the wall beside it, the walls
    // across the house, else the map's common wall.
    int FacadeTile(int x, int y, int level, int side) const
    {
        const int dx = kStep[side ^ 1][0], dy = kStep[side ^ 1][1]; // into the house
        int tile = 0;
        for (int other = level + 1; other < kLevels && !tile; other++)
        {
            tile = WallTile(x, y, other, side);
        }
        for (int other = level - 1; other >= 0 && !tile; other--)
        {
            tile = WallTile(x, y, other, side);
        }
        for (int k = 1; k < 6 && !tile; k++)
        {
            tile = WallTile(x - dy * k, y - dx * k, level, side);
            tile = tile ? tile : WallTile(x + dy * k, y + dx * k, level, side);
        }
        for (int k = 0; k < 9 && !tile; k++)
        {
            for (const int face : {side ^ 1, side, side ^ 2, side ^ 3})
            {
                tile = tile ? tile : WallTile(x + dx * k, y + dy * k, level, face);
            }
        }
        return tile ? tile : mCommonWall;
    }

    // The tile of an underside: the deck's own lid (a thin deck lies right on it, a storey lower), else the nearest wall
    // around the storeys under it, else the map's common wall. The shade group goes with it, so a ceiling of brick is as
    // dark as the brick walls it hangs between.
    Art CeilingTile(int x, int y, int level) const
    {
        const Block* pThin = At(x, y, level - 1);
        for (const Block* pBlock : {pThin && ShapeOf(pThin->mSlope) == Shape::kFlat ? pThin : NULL, At(x, y, level)})
        {
            const int lid = pBlock ? pBlock->mWord[kLid] : 0, tile = lid & kTileMask;
            if ((lid & kBitFlat) == 0 && tile != 0 && tile < kFirstSpriteTile)
            {
                return LidArt(*pBlock, kShadeGroup[kLid]);
            }
        }
        for (int low = level; low >= 0; low--)
        {
            for (int side = 0; side < 4; side++)
            {
                if (const int tile = WallTile(x, y, low, side))
                {
                    return {tile, 0, kShadeGroup[side]};
                }
                if (const int tile = WallTile(x + kStep[side][0], y + kStep[side][1], low, side ^ 1))
                {
                    return {tile, 0, kShadeGroup[side ^ 1]};
                }
            }
        }
        return {mCommonWall, 0, -1};
    }

    // The tile of a lid the map leaves empty under a deck: the full lid most common one to three cells away (the street
    // goes on there), then the nearest one of that level, then the deck's own a level up, then the map's common one. Never
    // a tile with holes: a railing, a grate, a cable.
    Art FloorTile(int x, int y, int level)
    {
        for (int distance = 1; distance <= 3; distance++)
        {
            std::vector<std::pair<int, int>> votes; // the word's tile and mode, how many
            for (int dx = -distance; dx <= distance; dx++)
            {
                const int rest = distance - std::abs(dx);
                for (int turn = 0; turn < (rest ? 2 : 1); turn++)
                {
                    const Block* pBlock = At(x + dx, y + (turn ? -rest : rest), level);
                    if (!SolidLid(pBlock))
                    {
                        continue;
                    }
                    const int key = pBlock->mWord[kLid] & (kTileMask | 0xE000);
                    const auto it = std::find_if(votes.begin(), votes.end(), [key](const auto& vote) { return vote.first == key; });
                    if (it != votes.end())
                    {
                        it->second++;
                    }
                    else
                    {
                        votes.emplace_back(key, 1);
                    }
                }
            }
            if (!votes.empty()) // the first of the most common
            {
                const int key = std::max_element(votes.begin(), votes.end(), [](const auto& a, const auto& b) {
                                    return a.second < b.second;
                                })->first;
                return {key & kTileMask, key >> 13, -1};
            }
        }
        if (const int tile = NearestLid(x, y, level))
        {
            return {tile, 0, -1};
        }
        const Block* pDeck = At(x, y, level + 1);
        return SolidLid(pDeck) ? LidArt(*pDeck, -1) : Art{mCommonLid, 0, -1};
    }

    // The tile of the nearest full lid of a level, 0 when it has none.
    int NearestLid(int x, int y, int level)
    {
        std::vector<unsigned short>& nearest = mNearest[level];
        if (nearest.empty())
        {
            nearest.assign(kSize * kSize, 0);
            std::vector<int> queue;
            for (int cell = 0; cell < kSize * kSize; cell++)
            {
                const Block* pBlock = At(cell % kSize, cell / kSize, level);
                if (SolidLid(pBlock))
                {
                    nearest[cell] = static_cast<unsigned short>(pBlock->mWord[kLid] & kTileMask);
                    queue.push_back(cell);
                }
            }
            for (size_t head = 0; head < queue.size(); head++)
            {
                const int cell = queue[head];
                for (const auto& step : kStep)
                {
                    const int nx = cell % kSize + step[0], ny = cell / kSize + step[1];
                    if (nx >= 0 && ny >= 0 && nx < kSize && ny < kSize && nearest[ny * kSize + nx] == 0)
                    {
                        nearest[ny * kSize + nx] = nearest[cell];
                        queue.push_back(ny * kSize + nx);
                    }
                }
            }
        }
        return nearest[y * kSize + x];
    }

    // The ground under a deck that the view cannot reach: an empty block (no lid, no wall art) whose storey above is a
    // flat deck and which has nothing painted under it: over a street or the sea it would be a slab in mid-air (mike1m's
    // bridges). A group of them gets its ground along its rim only, within three steps of a painted floor or of one
    // filled already (lorne2e's empty storey under the whole country stays at its edges). A ramp is no such deck: the
    // storey under it is the inside of the wedge.
    void FloorsUnderDecks()
    {
        std::vector<signed char> depth(static_cast<size_t>(Index(0, 0, kLevels)), -2); // -2: no such block, -1: not in the rim
        for (int level = 0; level < kLevels; level++)
        {
            for (int y = 1; y < kSize - 1; y++)
            {
                for (int x = 1; x < kSize - 1; x++)
                {
                    const Block* pBlock = At(x, y, level);
                    const Block* pDeck = At(x, y, level + 1);
                    if (pBlock && pDeck && (FlagsAt(x, y, level) & (kFlagFilled | kFlagFloor)) == 0 &&
                        ShapeOf(pBlock->mSlope) == Shape::kFlat && (pBlock->mWord[kLid] & kTileMask) == 0 &&
                        !HasWallArt(*pBlock) && ShapeOf(pDeck->mSlope) == Shape::kFlat && !HasWallArt(*pDeck) &&
                        SolidLid(pDeck))
                    {
                        depth[Index(x, y, level)] = -1;
                    }
                }
            }
        }
        std::vector<int> rim;
        for (int cell = 0; cell < static_cast<int>(depth.size()); cell++)
        {
            const int x = cell % kSize, y = cell / kSize % kSize, level = cell / (kSize * kSize);
            for (int side = 0; side < 4 && depth[cell] == -1; side++)
            {
                const int nx = x + kStep[side][0], ny = y + kStep[side][1];
                if (SolidLid(At(nx, ny, level)) || (FlagsAt(nx, ny, level) & kFlagFilled) != 0)
                {
                    depth[cell] = 0;
                    rim.push_back(cell);
                }
            }
        }
        for (size_t head = 0; head < rim.size(); head++)
        {
            const int cell = rim[head];
            const int x = cell % kSize, y = cell / kSize % kSize, level = cell / (kSize * kSize);
            Add(x, y, level, kLid, Kind::kRoad, FloorTile(x, y, level));
            for (int side = 0; side < 4 && depth[cell] < 3; side++)
            {
                // The outermost ring is never marked, so a neighbour of a marked block is on the map.
                const int beside = cell + kStep[side][0] + kStep[side][1] * kSize;
                if (depth[beside] == -1)
                {
                    depth[beside] = static_cast<signed char>(depth[cell] + 1);
                    rim.push_back(beside);
                }
            }
        }
    }

    const std::vector<Block>& mBlocks;
    std::vector<uint32_t> mFlags;
    std::vector<unsigned short> mNearest[kLevels];
    std::vector<Fill> mFills;
    bool mCutOut[1024] = {false};
    int mCommonLid = 1, mCommonWall = 1;
};
} // namespace

const char* KindName(Kind kind)
{
    return kind == Kind::kWall ? "gap:wall" : kind == Kind::kCeiling ? "gap:ceiling" : "bridge:road";
}

std::vector<Fill> ComputeFaceFills(const std::vector<Block>& blocks, const std::function<bool(int)>& cutOut)
{
    if (blocks.size() != static_cast<size_t>(Index(0, 0, kLevels)))
    {
        return {};
    }
    return Filler(blocks, cutOut).Run();
}
} // namespace PortFaceFill
