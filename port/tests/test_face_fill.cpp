// reG2-3D: the faces a map made for the top-down view leaves out (port/3D/face_fill.cpp).
#include "../3D/face_fill.hpp"

#include <optional>
#include <stdio.h>

using namespace PortFaceFill;

static int sFailed;
#define CHECK(what)                                                                                                    \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(what))                                                                                                   \
        {                                                                                                              \
            printf("line %d: %s\n", __LINE__, #what);                                                                  \
            sFailed++;                                                                                                 \
        }                                                                                                              \
    } while (0)

enum
{
    kGrass = 10,
    kStreet = 20,
    kDeck = 30,
    kBrick = 40,
    kGrate = 50,
    kRoadType = 1 // the slope byte's ground type
};

static std::vector<Block> Country()
{
    std::vector<Block> map(Index(0, 0, kLevels), Block{});
    for (int cell = 0; cell < kSize * kSize; cell++)
    {
        map[cell] = {{0, 0, 0, 0, kGrass}, 0, 3, true};
    }
    return map;
}

// Air inside a column of blocks: there, but with nothing on it.
static void Put(std::vector<Block>& map, int x, int y, int level, int lid, int slope)
{
    map[Index(x, y, level)] = {{0, 0, 0, 0, static_cast<unsigned short>(lid)}, 0, static_cast<unsigned char>(slope), true};
}

static std::optional<Fill> Find(const std::vector<Fill>& fills, int x, int y, int level, int side)
{
    for (const Fill& fill : fills)
    {
        if (fill.mX == x && fill.mY == y && fill.mLevel == level && fill.mSide == side)
        {
            return fill;
        }
    }
    return std::nullopt;
}

static bool CutOut(int tile)
{
    return tile == kGrate;
}

int main()
{
    CHECK(ComputeFaceFills({}, CutOut).empty());
    CHECK(ComputeFaceFills(std::vector<Block>(Index(0, 0, kLevels), Block{}), CutOut).empty());
    CHECK(ComputeFaceFills(Country(), CutOut).empty()); // open ground hides nothing

    // A street along x with a deck three cells wide across it. A lid is the top of its block, so the deck of level 2 has
    // its underside at level 3; under it the map has no tile.
    std::vector<Block> bridge = Country();
    for (int x = 90; x <= 110; x++)
    {
        for (int y = 100; y <= 103; y++)
        {
            const bool under = x >= 99 && x <= 101;
            bridge[Index(x, y, 0)] = {{0, 0, 0, 0, static_cast<unsigned short>(under ? 0 : kStreet | 0x4000)}, 1, kRoadType, true};
        }
    }
    for (int x = 99; x <= 101; x++)
    {
        for (int y = 95; y <= 108; y++)
        {
            Put(bridge, x, y, 1, 0, 0);
            Put(bridge, x, y, 2, kDeck, kRoadType);
        }
    }
    const std::vector<Fill> under = ComputeFaceFills(bridge, CutOut);
    const std::optional<Fill> pRoad = Find(under, 100, 101, 0, kLid);
    CHECK(pRoad && pRoad->mWord == (kStreet | 0x4000) && pRoad->mKind == Kind::kRoad); // turned as the street beside it
    int ceilings = 0;
    for (const Fill& fill : under)
    {
        CHECK(fill.mX >= 98 && fill.mX <= 102 && fill.mY >= 94 && fill.mY <= 109); // nothing away from the bridge
        if (fill.mSide == kUnder)
        {
            ceilings++;
            CHECK(fill.mLevel == 3 && (fill.mWord & 0x3FF) == kDeck && fill.mKind == Kind::kCeiling && fill.mShade == 4);
        }
    }
    CHECK(ceilings == 3 * 14);
    for (size_t i = 1; i < under.size(); i++)
    {
        CHECK(Index(under[i - 1].mX, under[i - 1].mY, under[i - 1].mLevel) <= Index(under[i].mX, under[i].mY, under[i].mLevel));
    }

    CHECK(!Find(under, 100, 97, 1, kLid)); // the empty blocks between the deck and the grass get no floor in mid-air

    // With nothing painted at the bottom either, that block is the ground beside the painted one.
    std::vector<Block> hollow = Country();
    for (int x = 99; x <= 101; x++)
    {
        Put(hollow, x, 100, 0, 0, 0);
        Put(hollow, x, 100, 1, kDeck, kRoadType);
    }
    const std::optional<Fill> pGround = Find(ComputeFaceFills(hollow, CutOut), 100, 100, 0, kLid);
    CHECK(pGround && (pGround->mWord & 0x3FF) == kGrass);

    // The same bridge of a tile with holes is still a deck; one with the flat bit is a grate and hides nothing.
    std::vector<Block> grate = bridge;
    for (int x = 99; x <= 101; x++)
    {
        for (int y = 95; y <= 108; y++)
        {
            grate[Index(x, y, 2)].mWord[kLid] = kGrate | 0x1000;
        }
    }
    CHECK(!Find(ComputeFaceFills(grate, CutOut), 100, 101, 3, kUnder));

    // A house under a deck, open to the street on one side without a wall there: the wall comes in the brick of the
    // other walls. Its roof is the deck.
    std::vector<Block> house = bridge;
    Block& cell = house[Index(100, 97, 1)];
    cell.mWord[kLeft] = cell.mWord[kRight] = cell.mWord[kTop] = kBrick | 0x400;
    cell.mWord[kLid] = kDeck;
    house[Index(100, 97, 0)].mSlope = 0; // no ground to stand on
    const std::optional<Fill> pWall = Find(ComputeFaceFills(house, CutOut), 100, 97, 1, kBottom);
    CHECK(pWall && pWall->mWord == kBrick && pWall->mKind == Kind::kWall);

    // The corner of a tower under a roof's corner: the same half of the cell goes on, another one hangs over the open half.
    for (const int slope : {0xB4, 0xB8, 0xBC, 0xC0})
    {
        std::vector<Block> tower = Country();
        Put(tower, 100, 100, 1, 0, 0xB4);
        Put(tower, 100, 100, 2, kDeck, slope);
        CHECK(Find(ComputeFaceFills(tower, CutOut), 100, 100, 2, kUnder).has_value() == (slope != 0xB4));
    }

    // Tiles from 992 on are sprites: a deck of one gets the map's common lid instead.
    std::vector<Block> sprite = bridge;
    for (Block& block : sprite)
    {
        block.mWord[kLid] = block.mWord[kLid] == kDeck ? 1000 : block.mWord[kLid];
    }
    const std::optional<Fill> pCommon = Find(ComputeFaceFills(sprite, CutOut), 100, 97, 3, kUnder);
    CHECK(pCommon && (pCommon->mWord & 0x3FF) < 992);

    printf(sFailed ? "%d checks failed\n" : "the faces under bridges and in houses: as they should be\n", sFailed);
    return sFailed ? 1 : 0;
}
