// Turn 1007: the tiles that are a flight of steps seen from above, and how the steps lie in them. Picked by eye from
// every tile the three maps put on a slope: the rest are roofs, soil, trusses and ladders. The shader builds the treads
// and risers from this where such a tile lies on a slope (world_frag_main.glsl); on flat ground it stays a picture.
#pragma once

namespace PortTileSteps
{
struct Flight
{
    unsigned int mArt; // Hash() of the tile's 64x64 pixels
    int mCount;        // steps up the tile
    float mLine;       // the texel row, counted from the top, of the first dark line under a nosing
};

const Flight kFlights[] = {
    {0x574B82EFu, 8, 7.0f}, // wil 65
    {0x33E2475Bu, 8, 0.0f}, // wil 451
    {0x990884B9u, 8, 7.0f}, // wil 197
    {0xC6E6C01Bu, 9, 0.7f}, // ste 747
    {0x943CA44Au, 8, 7.0f}, // ste 928
    {0x8F28A843u, 8, 7.0f}, // ste 561
    {0xFF988314u, 7, 8.2f}, // ste 114
    {0xC5409D2Bu, 8, 7.0f}, // ste 977
    {0x1AF7FD43u, 8, 0.0f}, // ste 502
    {0x038EBB29u, 4, 4.5f}, // bil 265
    {0xC90F5017u, 4, 4.5f}, // bil 271
    {0x5A9993ACu, 4, 6.8f}, // bil 527
    {0xD3AAD924u, 6, 0.7f}, // bil 849
    {0x0BF6E5E5u, 6, 0.7f}, // bil 832
};

// FNV-1a over the pixels' R, G and B.
inline unsigned int Hash(const unsigned int* pPixels)
{
    unsigned int hash = 0x811C9DC5u;
    for (int i = 0; i < 64 * 64; i++)
    {
        for (int shift = 0; shift < 24; shift += 8)
        {
            hash = (hash ^ ((pPixels[i] >> shift) & 0xFFu)) * 0x01000193u;
        }
    }
    return hash;
}

inline const Flight* Find(const unsigned int* pPixels)
{
    const unsigned int hash = Hash(pPixels);
    for (const Flight& flight : kFlights)
    {
        if (flight.mArt == hash)
        {
            return &flight;
        }
    }
    return nullptr;
}
} // namespace PortTileSteps
