// reG2-3D: the map's tiles in ASTC blocks (port/3D/texture_astc.cpp), read back by a decoder written on its own after the
// specification's tables.
#include "../3D/texture_astc.hpp"

#include <math.h>
#include <stdio.h>
#include <vector>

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

static int Bits(const unsigned char* pBlock, int at, int count)
{
    int value = 0;
    for (int i = 0; i < count; i++)
    {
        value |= ((pBlock[(at + i) >> 3] >> ((at + i) & 7)) & 1) << i;
    }
    return value;
}

static int Bit(int value, int bit)
{
    return (value >> bit) & 1;
}

// Table C.2.14 and after: five trits out of eight bits.
static void Trits(int t, int* pOut)
{
    int c;
    if (((t >> 2) & 7) == 7)
    {
        c = (((t >> 5) & 7) << 2) | (t & 3);
        pOut[4] = pOut[3] = 2;
    }
    else
    {
        c = t & 31;
        const bool two = ((t >> 5) & 3) == 3;
        pOut[4] = two ? 2 : Bit(t, 7);
        pOut[3] = two ? Bit(t, 7) : (t >> 5) & 3;
    }
    if ((c & 3) == 3)
    {
        pOut[2] = 2;
        pOut[1] = Bit(c, 4);
        pOut[0] = (Bit(c, 3) << 1) | (Bit(c, 2) & (Bit(c, 3) ^ 1));
    }
    else if (((c >> 2) & 3) == 3)
    {
        pOut[2] = pOut[1] = 2;
        pOut[0] = c & 3;
    }
    else
    {
        pOut[2] = Bit(c, 4);
        pOut[1] = (c >> 2) & 3;
        pOut[0] = (Bit(c, 1) << 1) | (Bit(c, 0) & (Bit(c, 1) ^ 1));
    }
}

static void Decode(const unsigned char* pBlock, unsigned int* pTexels)
{
    CHECK(Bits(pBlock, 0, 11) == 0x242);
    CHECK(Bits(pBlock, 11, 2) == 0);
    const int mode = Bits(pBlock, 13, 4);
    CHECK(mode == 8 || mode == 12);
    const int count = mode == 8 ? 6 : 8;
    const int bits = mode == 8 ? 6 : 4;
    int value[8] = {};
    int at = 17;
    for (int first = 0; first < count; first += 5)
    {
        const int width[5] = {2, 2, 1, 2, 1};
        int low[5] = {};
        int code = 0;
        int shift = 0;
        for (int i = 0; i < 5 && first + i < count; i++)
        {
            low[i] = Bits(pBlock, at, bits);
            code |= Bits(pBlock, at + bits, width[i]) << shift;
            at += bits + width[i];
            shift += width[i];
        }
        int trit[5];
        Trits(code, trit);
        for (int i = 0; i < 5 && first + i < count; i++)
        {
            const int m = low[i];
            const int a = Bit(m, 0) * 0x1FF;
            int b = 0;
            if (bits == 6)
            {
                b = Bit(m, 5) * 0x101 + Bit(m, 4) * 0x80 + Bit(m, 3) * 0x40 + Bit(m, 2) * 0x20 + Bit(m, 1) * 0x10;
            }
            else
            {
                b = Bit(m, 3) * 0x104 + Bit(m, 2) * 0x82 + Bit(m, 1) * 0x41;
            }
            const int t = (trit[i] * (bits == 6 ? 5 : 22) + b) ^ a;
            value[first + i] = (a & 0x80) | (t >> 2);
        }
    }
    CHECK(at <= 64);
    CHECK(value[1] + value[3] + value[5] >= value[0] + value[2] + value[4]);
    for (int t = 0; t < 16; t++)
    {
        int weight = 0;
        for (int bit = 0; bit < 4; bit++)
        {
            weight |= Bits(pBlock, 127 - t * 4 - bit, 1) << bit;
        }
        weight = weight * 4 + weight / 4;
        weight += weight > 32;
        unsigned int texel = mode == 8 ? 0xFF000000u : 0u;
        for (int c = 0; c < count / 2; c++)
        {
            const int mixed = (value[c * 2] * 257 * (64 - weight) + value[c * 2 + 1] * 257 * weight + 32) / 64;
            texel |= static_cast<unsigned int>(mixed >> 8) << (8 * c);
        }
        pTexels[t] = texel;
    }
}

static int Error(const unsigned int* pA, const unsigned int* pB)
{
    int error = 0;
    for (int t = 0; t < 16; t++)
    {
        for (int shift = 0; shift < 32; shift += 8)
        {
            const int d = static_cast<int>((pA[t] >> shift) & 255) - static_cast<int>((pB[t] >> shift) & 255);
            error += d * d;
        }
    }
    return error;
}

static unsigned int sSeed = 1;
static unsigned int Random()
{
    sSeed = sSeed * 1664525u + 1013904223u;
    return sSeed >> 8;
}

// The block read back; the error the encoder reports is the one it really leaves.
static int RoundTrip(const unsigned int* pTexels)
{
    unsigned char block[16];
    unsigned int back[16];
    const int told = PortAstc::EncodeBlock(pTexels, block);
    Decode(block, back);
    const int error = Error(pTexels, back);
    CHECK(told == error);
    return error;
}

int main()
{
    // One colour: within a step of it.
    for (int i = 0; i < 2000; i++)
    {
        unsigned int texels[16];
        const unsigned int colour = Random() | 0xFF000000u;
        for (unsigned int& texel : texels)
        {
            texel = colour;
        }
        CHECK(RoundTrip(texels) <= 16 * 3);
    }
    // A slope between two colours, either way, opaque or not.
    for (int i = 0; i < 2000; i++)
    {
        int ends[2][4];
        for (int c = 0; c < 4; c++)
        {
            ends[0][c] = static_cast<int>(Random() & 255);
            ends[1][c] = static_cast<int>(Random() & 255);
        }
        if (i & 1)
        {
            ends[0][3] = ends[1][3] = 255;
        }
        unsigned int texels[16];
        for (int t = 0; t < 16; t++)
        {
            texels[t] = 0;
            for (int c = 0; c < 4; c++)
            {
                texels[t] |= static_cast<unsigned int>((ends[0][c] * (15 - t) + ends[1][c] * t) / 15) << (8 * c);
            }
        }
        CHECK(RoundTrip(texels) <= 16 * 4 * 9);
    }
    // Noise: any error, but a sound block.
    for (int i = 0; i < 20000; i++)
    {
        unsigned int texels[16];
        for (unsigned int& texel : texels)
        {
            texel = Random() ^ (Random() << 16);
        }
        RoundTrip(texels);
    }
    // A texture with its levels, and one that is refused.
    std::vector<unsigned int> picture(80 * 80);
    for (int y = 0; y < 80; y++)
    {
        for (int x = 0; x < 80; x++)
        {
            picture[static_cast<size_t>(y) * 80 + x] = 0xFF000000u | static_cast<unsigned int>(x * 3) | static_cast<unsigned int>(x + y) << 8;
        }
    }
    const std::vector<PortAstc::Level> levels = PortAstc::Encode(picture.data(), 80, 80, 38.0f);
    CHECK(levels.size() == 7);
    size_t bytes = 0;
    for (const PortAstc::Level& level : levels)
    {
        CHECK(level.mBlocks.size() == static_cast<size_t>((level.mWidth + 3) / 4 * ((level.mHeight + 3) / 4) * 16));
        bytes += level.mBlocks.size();
    }
    CHECK(bytes == 16 * (400 + 100 + 25 + 9 + 4 + 1 + 1));
    for (unsigned int& texel : picture)
    {
        texel = Random() | 0xFF000000u;
    }
    CHECK(PortAstc::Encode(picture.data(), 80, 80, 38.0f).empty());
    printf("%d failed\n", sFailed);
    return sFailed ? 1 : 0;
}
