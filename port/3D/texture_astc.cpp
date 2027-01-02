// See texture_astc.hpp. One kind of block only, which every ASTC decoder reads: 4x4 weights of 16 steps, one pair of
// colours. Without alpha the colours have 192 steps, with it 48.
#include "texture_astc.hpp"

#include <algorithm>
#include <math.h>
#include <string.h>

namespace
{
// A colour's steps are a trit and `mBits` bits. The trits of five values share eight bits (the ASTC specification,
// "Integer Sequence Encoding").
struct Steps
{
    int mBits;
    unsigned char mNearest[256]; // the step for a colour
    unsigned char mColour[192];  // and back

    explicit Steps(int bits) : mBits(bits)
    {
        const int count = 3 << bits;
        for (int step = 0; step < count; step++)
        {
            const int low = step & ((1 << bits) - 1);
            const int trit = step >> bits;
            const int a = (low & 1) ? 0x1FF : 0;
            int b;
            int c;
            if (bits == 6) // fedcb000f
            {
                b = ((low >> 1) << 4) | (low >> 5);
                c = 5;
            }
            else // four bits: dcb000dcb
            {
                b = ((low >> 1) << 6) | (low >> 1);
                c = 22;
            }
            const int t = (trit * c + b) ^ a;
            mColour[step] = static_cast<unsigned char>((a & 0x80) | (t >> 2));
        }
        for (int colour = 0; colour < 256; colour++)
        {
            int best = 0;
            for (int step = 1; step < count; step++)
            {
                best = abs(mColour[step] - colour) < abs(mColour[best] - colour) ? step : best;
            }
            mNearest[colour] = static_cast<unsigned char>(best);
        }
    }
};

const Steps sFine(6);
const Steps sCoarse(4);

// The eight bits for five trits (the first is the lowest digit): the smallest code, so that a short row's fits too.
struct TritCodes
{
    unsigned char mCode[243];

    TritCodes()
    {
        for (int code = 255; code >= 0; code--)
        {
            int trit[5];
            int c = code & 31;
            if (((code >> 2) & 7) == 7)
            {
                c = ((code >> 5) << 2) | (code & 3);
                trit[4] = trit[3] = 2;
            }
            else if (((code >> 5) & 3) == 3)
            {
                trit[4] = 2;
                trit[3] = code >> 7;
            }
            else
            {
                trit[4] = code >> 7;
                trit[3] = (code >> 5) & 3;
            }
            if ((c & 3) == 3)
            {
                trit[2] = 2;
                trit[1] = c >> 4;
                trit[0] = (((c >> 3) & 1) << 1) | (((c >> 2) & 1) & ~((c >> 3) & 1));
            }
            else if (((c >> 2) & 3) == 3)
            {
                trit[2] = trit[1] = 2;
                trit[0] = c & 3;
            }
            else
            {
                trit[2] = c >> 4;
                trit[1] = (c >> 2) & 3;
                trit[0] = (((c >> 1) & 1) << 1) | ((c & 1) & ~((c >> 1) & 1));
            }
            mCode[trit[0] + 3 * (trit[1] + 3 * (trit[2] + 3 * (trit[3] + 3 * trit[4])))] = static_cast<unsigned char>(code);
        }
    }
};

const TritCodes sTrits;

struct BitWriter
{
    unsigned char* mBlock;
    int mAt;

    void Put(unsigned int value, int bits)
    {
        for (int i = 0; i < bits; i++, mAt++)
        {
            mBlock[mAt >> 3] = static_cast<unsigned char>(mBlock[mAt >> 3] | (((value >> i) & 1u) << (mAt & 7)));
        }
    }
};

void PutSteps(BitWriter& out, const int* pSteps, int count, int bits)
{
    const int tritBits[5] = {2, 2, 1, 2, 1};
    for (int first = 0; first < count; first += 5)
    {
        const int here = std::min(5, count - first);
        int code = 0;
        for (int i = here - 1; i >= 0; i--)
        {
            code = code * 3 + (pSteps[first + i] >> bits);
        }
        unsigned int trits = sTrits.mCode[code];
        for (int i = 0; i < here; i++)
        {
            out.Put(static_cast<unsigned int>(pSteps[first + i]) & ((1u << bits) - 1u), bits);
            out.Put(trits, tritBits[i]);
            trits >>= tritBits[i];
        }
    }
}

struct Choice
{
    int mSteps[2][4];
    int mWeights[16];
    int mError;
};

// The share of the second colour, of 64, for each of the 16 weights.
int WeightShare(int weight)
{
    const int wide = (weight << 2) | (weight >> 2);
    return wide > 32 ? wide + 1 : wide;
}

// The nearest steps for two colours, the best weights between them, and the error that leaves.
void Try(const int (*pTexels)[4], int channels, const Steps& steps, const float ends[2][4], Choice* pBest)
{
    Choice choice;
    int colours[2][4];
    for (int e = 0; e < 2; e++)
    {
        for (int c = 0; c < channels; c++)
        {
            const int colour = std::clamp(static_cast<int>(lroundf(ends[e][c])), 0, 255);
            choice.mSteps[e][c] = steps.mNearest[colour];
            colours[e][c] = steps.mColour[choice.mSteps[e][c]];
        }
    }
    int palette[16][4];
    for (int w = 0; w < 16; w++)
    {
        const int share = WeightShare(w);
        for (int c = 0; c < channels; c++)
        {
            palette[w][c] = ((colours[0][c] * (64 - share) + colours[1][c] * share) * 257 + 32) >> 14;
        }
    }
    int axis[4] = {};
    int length = 0;
    for (int c = 0; c < channels; c++)
    {
        axis[c] = colours[1][c] - colours[0][c];
        length += axis[c] * axis[c];
    }
    choice.mError = 0;
    for (int t = 0; t < 16; t++)
    {
        int along = 0;
        for (int c = 0; c < channels; c++)
        {
            along += (pTexels[t][c] - colours[0][c]) * axis[c];
        }
        const int guess = length ? std::clamp((along * 30 + length) / (length * 2), 0, 15) : 0;
        int bestError = 0x7FFFFFFF;
        for (int w = std::max(guess - 1, 0); w <= std::min(guess + 1, 15); w++)
        {
            int error = 0;
            for (int c = 0; c < channels; c++)
            {
                const int d = palette[w][c] - pTexels[t][c];
                error += d * d;
            }
            if (error < bestError)
            {
                bestError = error;
                choice.mWeights[t] = w;
            }
        }
        choice.mError += bestError;
    }
    if (choice.mError < pBest->mError)
    {
        *pBest = choice;
    }
}

// The two colours that fit the texels best for the weights chosen (least squares). False when the weights are all alike.
bool Refit(const int (*pTexels)[4], int channels, const Choice& choice, float ends[2][4])
{
    float aa = 0.0f;
    float ab = 0.0f;
    float bb = 0.0f;
    float ax[4] = {};
    float bx[4] = {};
    for (int t = 0; t < 16; t++)
    {
        const float b = static_cast<float>(WeightShare(choice.mWeights[t])) / 64.0f;
        const float a = 1.0f - b;
        aa += a * a;
        ab += a * b;
        bb += b * b;
        for (int c = 0; c < channels; c++)
        {
            ax[c] += a * static_cast<float>(pTexels[t][c]);
            bx[c] += b * static_cast<float>(pTexels[t][c]);
        }
    }
    const float det = aa * bb - ab * ab;
    if (det < 1e-3f)
    {
        return false;
    }
    for (int c = 0; c < channels; c++)
    {
        ends[0][c] = (ax[c] * bb - bx[c] * ab) / det;
        ends[1][c] = (bx[c] * aa - ax[c] * ab) / det;
    }
    return true;
}
} // namespace

namespace PortAstc
{
int EncodeBlock(const unsigned int* pTexels, unsigned char* pBlock)
{
    int texels[16][4];
    float mean[4] = {};
    bool opaque = true;
    for (int t = 0; t < 16; t++)
    {
        for (int c = 0; c < 4; c++)
        {
            texels[t][c] = static_cast<int>((pTexels[t] >> (8 * c)) & 0xFFu);
            mean[c] += static_cast<float>(texels[t][c]) / 16.0f;
        }
        opaque = opaque && texels[t][3] == 255;
    }
    const int channels = opaque ? 3 : 4;
    const Steps& steps = opaque ? sFine : sCoarse;

    // The line the texels lie along: the covariance's longest axis.
    float spread[4][4] = {};
    for (int t = 0; t < 16; t++)
    {
        for (int i = 0; i < channels; i++)
        {
            for (int j = 0; j < channels; j++)
            {
                spread[i][j] += (static_cast<float>(texels[t][i]) - mean[i]) * (static_cast<float>(texels[t][j]) - mean[j]);
            }
        }
    }
    int widest = 0;
    for (int c = 1; c < channels; c++)
    {
        widest = spread[c][c] > spread[widest][widest] ? c : widest;
    }
    float axis[4];
    memcpy(axis, spread[widest], sizeof(axis));
    for (int pass = 0; pass < 5; pass++)
    {
        float length = 0.0f;
        for (int c = 0; c < channels; c++)
        {
            length += axis[c] * axis[c];
        }
        if (length < 1e-6f)
        {
            break;
        }
        length = 1.0f / sqrtf(length);
        float next[4] = {};
        for (int i = 0; i < channels; i++)
        {
            for (int j = 0; j < channels; j++)
            {
                next[i] += spread[i][j] * axis[j] * length;
            }
        }
        memcpy(axis, next, sizeof(axis));
    }
    float length = 0.0f;
    for (int c = 0; c < channels; c++)
    {
        length += axis[c] * axis[c];
    }
    length = length > 1e-6f ? 1.0f / length : 0.0f;
    float low = 0.0f;
    float high = 0.0f;
    for (int t = 0; t < 16; t++)
    {
        float along = 0.0f;
        for (int c = 0; c < channels; c++)
        {
            along += (static_cast<float>(texels[t][c]) - mean[c]) * axis[c] * length;
        }
        low = std::min(low, along);
        high = std::max(high, along);
    }
    float ends[2][4] = {};
    for (int c = 0; c < channels; c++)
    {
        ends[0][c] = mean[c] + axis[c] * low;
        ends[1][c] = mean[c] + axis[c] * high;
    }
    Choice best;
    best.mError = 0x7FFFFFFF;
    Try(texels, channels, steps, ends, &best);
    for (int pass = 0; pass < 3 && best.mError > 0; pass++)
    {
        const int before = best.mError;
        if (!Refit(texels, channels, best, ends))
        {
            break;
        }
        Try(texels, channels, steps, ends, &best);
        if (best.mError == before)
        {
            break;
        }
    }

    // The second colour must be the brighter one: the other order means another kind of block to the decoder.
    int sum[2] = {};
    for (int e = 0; e < 2; e++)
    {
        for (int c = 0; c < 3; c++)
        {
            sum[e] += steps.mColour[best.mSteps[e][c]];
        }
    }
    const int first = sum[1] >= sum[0] ? 0 : 1;
    int order[8];
    for (int c = 0; c < channels; c++)
    {
        order[c * 2] = best.mSteps[first][c];
        order[c * 2 + 1] = best.mSteps[1 - first][c];
    }
    memset(pBlock, 0, 16);
    BitWriter out = {pBlock, 0};
    out.Put(0x242, 11); // 4x4 weights of 16 steps
    out.Put(0, 2);      // one pair of colours
    out.Put(opaque ? 8 : 12, 4);
    PutSteps(out, order, channels * 2, steps.mBits);
    for (int t = 0; t < 16; t++) // from the last bit down
    {
        const int weight = first ? 15 - best.mWeights[t] : best.mWeights[t];
        for (int bit = 0; bit < 4; bit++)
        {
            const int at = 127 - t * 4 - bit;
            pBlock[at >> 3] = static_cast<unsigned char>(pBlock[at >> 3] | (((weight >> bit) & 1) << (at & 7)));
        }
    }
    return best.mError;
}

std::vector<Level> Encode(const unsigned int* pPixels, int width, int height, float minPsnr)
{
    std::vector<Level> levels;
    std::vector<unsigned int> pixels(pPixels, pPixels + static_cast<size_t>(width) * static_cast<size_t>(height));
    const double allowed = 255.0 * 255.0 * 4.0 * width * height / pow(10.0, minPsnr / 10.0);
    for (;;)
    {
        Level level = {width, height, {}};
        const int across = (width + 3) / 4;
        const int down = (height + 3) / 4;
        level.mBlocks.resize(static_cast<size_t>(across) * static_cast<size_t>(down) * 16);
        double error = 0.0;
        for (int by = 0; by < down; by++)
        {
            for (int bx = 0; bx < across; bx++)
            {
                unsigned int texels[16];
                for (int t = 0; t < 16; t++)
                {
                    const int x = std::min(bx * 4 + (t & 3), width - 1);
                    const int y = std::min(by * 4 + (t >> 2), height - 1);
                    texels[t] = pixels[static_cast<size_t>(y) * width + x];
                }
                error += EncodeBlock(texels, &level.mBlocks[(static_cast<size_t>(by) * across + bx) * 16]);
            }
            if (levels.empty() && error > allowed)
            {
                return {};
            }
        }
        levels.push_back(std::move(level));
        if (width == 1 && height == 1)
        {
            return levels;
        }
        // The next level, as glGenerateMipmap makes it: the mean of four texels.
        const int nextWidth = std::max(width / 2, 1);
        const int nextHeight = std::max(height / 2, 1);
        std::vector<unsigned int> next(static_cast<size_t>(nextWidth) * static_cast<size_t>(nextHeight));
        for (int y = 0; y < nextHeight; y++)
        {
            for (int x = 0; x < nextWidth; x++)
            {
                const int x0 = std::min(x * 2, width - 1);
                const int x1 = std::min(x * 2 + 1, width - 1);
                const size_t y0 = static_cast<size_t>(std::min(y * 2, height - 1)) * width;
                const size_t y1 = static_cast<size_t>(std::min(y * 2 + 1, height - 1)) * width;
                const unsigned int four[4] = {pixels[y0 + x0], pixels[y0 + x1], pixels[y1 + x0], pixels[y1 + x1]};
                unsigned int mean = 0;
                for (int shift = 0; shift < 32; shift += 8)
                {
                    unsigned int total = 2;
                    for (const unsigned int texel : four)
                    {
                        total += (texel >> shift) & 0xFFu;
                    }
                    mean |= (total / 4) << shift;
                }
                next[static_cast<size_t>(y) * nextWidth + x] = mean;
            }
        }
        pixels = std::move(next);
        width = nextWidth;
        height = nextHeight;
    }
}
} // namespace PortAstc
