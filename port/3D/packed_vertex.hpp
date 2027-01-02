#pragma once
// The small forms of a vertex's numbers, for both renderers' buffers (turns 1215 and 1216).
#include <math.h>
#include <string.h>

namespace PortPacked
{
// A half float; under 1/16384 it is 0, past 65504 the largest there is.
inline unsigned short Half(float value)
{
    unsigned int bits;
    memcpy(&bits, &value, sizeof(bits));
    const unsigned int sign = (bits >> 16) & 0x8000u;
    const int exponent = static_cast<int>((bits >> 23) & 0xFF) - 112;
    if (exponent <= 0)
    {
        return static_cast<unsigned short>(sign); // under 1/16384 of a tile
    }
    if (exponent >= 31)
    {
        return static_cast<unsigned short>(sign | 0x7BFFu);
    }
    const unsigned int half = (static_cast<unsigned int>(exponent) << 10) + (((bits & 0x7FFFFFu) + 0x1000u) >> 13);
    return static_cast<unsigned short>(sign | (half > 0x7BFFu ? 0x7BFFu : half));
}

// Three axes of ten bits, signed: GL_INT_2_10_10_10_REV, VK_FORMAT_A2B10G10R10_SNORM_PACK32.
inline unsigned int Normal(const float* pNormal)
{
    unsigned int bits = 0;
    for (int k = 0; k < 3; k++)
    {
        const float n = pNormal[k] < -1.0f ? -1.0f : (pNormal[k] > 1.0f ? 1.0f : pNormal[k]);
        bits |= (static_cast<unsigned int>(static_cast<int>(floorf(n * 511.0f + 0.5f))) & 0x3FFu) << (10 * k);
    }
    return bits;
}

// The same in eight bits an axis, for a device that takes no ten.
inline unsigned int NormalBytes(const float* pNormal)
{
    unsigned int bits = 0;
    for (int k = 0; k < 3; k++)
    {
        const float n = pNormal[k] < -1.0f ? -1.0f : (pNormal[k] > 1.0f ? 1.0f : pNormal[k]);
        bits |= (static_cast<unsigned int>(static_cast<int>(floorf(n * 127.0f + 0.5f))) & 0xFFu) << (8 * k);
    }
    return bits;
}
} // namespace PortPacked
