// Turn 1005: where a wall tile has window panes. The level's windows are paint: some with a lit room behind them, most
// of them dark. This finds both from the pixels when the map is loaded, so that the modern night can light them; the
// tile itself is not changed. A pane is one connected patch, clear of the tile's edge, with a frame around it that is
// darker than a lit pane or lighter than a dark one.
#pragma once

#include <algorithm>
#include <vector>

namespace PortTilePanes
{
const int kSize = 64;

// *pOut gets kSize x kSize values: 0 no pane, 1 a dark pane, 2 a pane painted with its light on.
inline void Find(const unsigned int* pPixels, std::vector<unsigned char>* pOut)
{
    const int count = kSize * kSize;
    pOut->assign(static_cast<size_t>(count), 0);
    std::vector<float> luma(static_cast<size_t>(count));
    std::vector<unsigned char> mask(static_cast<size_t>(count));
    int empty = 0;
    for (int i = 0; i < count; i++)
    {
        const unsigned int p = pPixels[i];
        empty += (p & 0xFFFFFFu) == 0 || (p >> 24) < 128u ? 1 : 0;
        luma[i] = (0.299f * (p & 0xFFu) + 0.587f * ((p >> 8) & 0xFFu) + 0.114f * ((p >> 16) & 0xFFu)) / 255.0f;
    }
    if (empty * 8 > count)
    {
        return; // art with holes: a fence, a sign
    }
    std::vector<float> sorted(luma);
    std::nth_element(sorted.begin(), sorted.begin() + count / 2, sorted.end());
    const float median = sorted[static_cast<size_t>(count / 2)];

    int patches[2] = {0, 0};
    std::vector<int> patch, seen(static_cast<size_t>(count));
    for (int kind = 2; kind >= 1; kind--)
    {
        for (int i = 0; i < count; i++)
        {
            const float r = (pPixels[i] & 0xFFu) / 255.0f, g = ((pPixels[i] >> 8) & 0xFFu) / 255.0f,
                        b = ((pPixels[i] >> 16) & 0xFFu) / 255.0f;
            const bool lit = r - b > 0.10f && g > r * 0.68f && r > g * 0.92f && luma[i] > 0.20f;
            const bool dark = luma[i] < median * 0.60f && r - b < 0.08f;
            mask[i] = kind == 2 ? lit : dark;
            seen[i] = 0;
        }
        for (int start = 0; start < count; start++)
        {
            if (!mask[start] || seen[start])
            {
                continue;
            }
            patch.assign(1, start);
            seen[start] = 1;
            int x0 = kSize, x1 = 0, y0 = kSize, y1 = 0;
            float inside = 0.0f;
            for (size_t k = 0; k < patch.size(); k++)
            {
                const int x = patch[k] % kSize, y = patch[k] / kSize;
                x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                inside += luma[patch[k]];
                const int next[4] = {x > 0 ? patch[k] - 1 : -1, x < kSize - 1 ? patch[k] + 1 : -1,
                                     y > 0 ? patch[k] - kSize : -1, y < kSize - 1 ? patch[k] + kSize : -1};
                for (int n : next)
                {
                    if (n >= 0 && mask[n] && !seen[n])
                    {
                        seen[n] = 1;
                        patch.push_back(n);
                    }
                }
            }
            const int area = static_cast<int>(patch.size()), w = x1 - x0 + 1, h = y1 - y0 + 1;
            if (x0 < 1 || y0 < 1 || x1 > kSize - 2 || y1 > kSize - 2)
            {
                continue;
            }
            const float fill = static_cast<float>(area) / (w * h);
            if (kind == 2 ? (area < 16 || y1 < 16 || w < 3 || h < 4 || w > 28 || h > 36 || fill < 0.50f || w * 2 > h * 5 || h > w * 6)
                          : (median < 0.25f || area < 20 || area > 620 || w < 4 || h < 5 || w > 26 || h > 34 || fill < 0.70f || h * 10 < w * 7))
            {
                continue;
            }
            inside /= area;
            // The frame: the texels up to two away that are not of this patch.
            int frame = 0, fits = 0;
            float around = 0.0f;
            for (int y = std::max(y0 - 2, 0); y <= std::min(y1 + 2, kSize - 1); y++)
            {
                for (int x = std::max(x0 - 2, 0); x <= std::min(x1 + 2, kSize - 1); x++)
                {
                    const int at = y * kSize + x;
                    if (mask[at])
                    {
                        continue;
                    }
                    frame++;
                    around += luma[at];
                    fits += luma[at] < inside * 0.70f ? 1 : 0;
                }
            }
            if (frame == 0 || (kind == 2 ? fits * 100 < frame * 55 : around / frame < inside + 0.12f))
            {
                continue;
            }
            patches[kind - 1]++;
            // Turn 1009: the whole pane, straight-edged, with the dirt and the flowerpots painted on it. Only a row or a
            // column that is dark most of its length is left out: a bar, or the frame.
            const auto barred = [&](int from, int step, int length) {
                int shut = 0;
                for (int k = 0; k < length; k++)
                {
                    shut += mask[from + k * step] ? 0 : 1;
                }
                return shut * 10 > length * 7;
            };
            for (int y = y0; y <= y1; y++)
            {
                const bool rowBarred = barred(y * kSize + x0, 1, w);
                for (int x = x0; x <= x1; x++)
                {
                    if (!rowBarred && !barred(y0 * kSize + x, kSize, h))
                    {
                        unsigned char& out = (*pOut)[y * kSize + x];
                        out = std::max(out, static_cast<unsigned char>(kind));
                    }
                }
            }
        }
    }
    if (patches[0] + patches[1] > 14)
    {
        pOut->assign(static_cast<size_t>(count), 0); // speckle: camouflage, a hedge, carving
    }
}
} // namespace PortTilePanes
