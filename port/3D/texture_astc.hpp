// The map's tiles in ASTC 4x4 blocks (turn 1218): a quarter of the memory of RGBA8, and a quarter of what a phone's card
// reads for a texel. Made on the processor while the level loads: the tiles come out of the player's own GTA2 files.
#pragma once

#include <vector>

namespace PortAstc
{
// One level of a texture: 16 bytes for each block of 4x4 texels, the blocks in rows from the top.
struct Level
{
    int mWidth;
    int mHeight;
    std::vector<unsigned char> mBlocks;
};

// 4x4 texels (RGBA in little-endian bytes) to one block. Returns the squared error, summed over the channels.
int EncodeBlock(const unsigned int* pTexels, unsigned char* pBlock);

// The texture and its mipmaps down to 1x1. Empty when the first level is further from the original than `minPsnr`
// decibels: such a tile is better left as it is.
std::vector<Level> Encode(const unsigned int* pPixels, int width, int height, float minPsnr);
} // namespace PortAstc
