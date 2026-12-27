// Turn 1006: a wall tile's height from its picture. The luminance itself made pillows: a stone lit in the middle rose in
// the middle, and a lit window stood out of its wall. This looks for what the picture draws dark and thin, the joints,
// the frames, the gaps between boards, and cuts those into faces that stay flat; a window pane lies back in the wall.
#pragma once

#include <algorithm>
#include <vector>

namespace PortTileHeight
{
const int kSize = 64;
const int kPad = 8;
const int kPadded = kSize + 2 * kPad;

// The largest (or smallest) value within `radius` of each texel of a kPadded square.
inline void Spread(std::vector<float>* pField, int radius, bool largest)
{
    std::vector<float> across(pField->size());
    for (int pass = 0; pass < 2; pass++)
    {
        const int step = pass == 0 ? 1 : kPadded;
        for (int y = 0; y < kPadded; y++)
        {
            for (int x = 0; x < kPadded; x++)
            {
                const int at = y * kPadded + x, along = pass == 0 ? x : y;
                float v = (*pField)[static_cast<size_t>(at)];
                for (int d = std::max(-radius, -along); d <= std::min(radius, kPadded - 1 - along); d++)
                {
                    const float o = (*pField)[static_cast<size_t>(at + d * step)];
                    v = largest ? std::max(v, o) : std::min(v, o);
                }
                across[static_cast<size_t>(at)] = v;
            }
        }
        pField->swap(across);
    }
}

// The mean within `radius` of each texel of a kPadded square.
inline std::vector<float> Mean(const std::vector<float>& field, int radius)
{
    std::vector<float> from(field), to(field.size());
    for (int pass = 0; pass < 2; pass++)
    {
        const int step = pass == 0 ? 1 : kPadded;
        for (int at = 0; at < kPadded * kPadded; at++)
        {
            const int along = pass == 0 ? at % kPadded : at / kPadded;
            const int low = std::max(-radius, -along), high = std::min(radius, kPadded - 1 - along);
            float sum = 0.0f;
            for (int d = low; d <= high; d++)
            {
                sum += from[static_cast<size_t>(at + d * step)];
            }
            to[static_cast<size_t>(at)] = sum / static_cast<float>(high - low + 1);
        }
        from.swap(to);
    }
    return from;
}

// `luma` is the tile with its neighbours' texels around it (kPadded squared), `panes` PortTilePanes' mask of the tile.
// *pOut gets kSize squared heights; only their differences mean something (Build centres them).
inline void Shape(const std::vector<float>& luma, const std::vector<unsigned char>& panes, bool road, std::vector<float>* pOut)
{
    // Turn 1007: paint lies flat on a road. What is lighter than the road itself is taken down to it, so that a marking
    // neither rises nor leaves a trench between two lines; the cracks, the manholes and the drains are left.
    if (road)
    {
        std::vector<float> flat(luma);
        std::nth_element(flat.begin(), flat.begin() + flat.size() / 2, flat.end());
        const float top = flat[flat.size() / 2] * 1.10f;
        for (size_t i = 0; i < flat.size(); i++)
        {
            flat[i] = std::min(luma[i], top);
        }
        Shape(flat, panes, false, pOut);
        return;
    }
    // Thin bright lines are highlights and lettering: painted, not raised.
    std::vector<float> plain(luma);
    Spread(&plain, 1, false);
    Spread(&plain, 1, true);
    // The faces, with everything dark and up to eight texels wide filled in; what was filled in is the joints.
    std::vector<float> face(plain);
    Spread(&face, 4, true);
    Spread(&face, 4, false);
    std::vector<float> inner(static_cast<size_t>(kSize) * kSize), depth(inner.size());
    for (int y = 0; y < kSize; y++)
    {
        for (int x = 0; x < kSize; x++)
        {
            const size_t from = static_cast<size_t>(y + kPad) * kPadded + (x + kPad), to = static_cast<size_t>(y) * kSize + x;
            inner[to] = face[from];
            depth[to] = face[from] - std::min(plain[from], luma[from]);
        }
    }
    std::vector<float> sorted(depth);
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() * 92 / 100, sorted.end());
    const float deep = std::max(sorted[sorted.size() * 92 / 100], 0.12f);
    sorted = inner;
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
    const float wall = 0.30f * sorted[sorted.size() / 2];
    for (size_t i = 0; i < inner.size(); i++)
    {
        const float cut = std::min(std::max((depth[i] / deep - 0.30f) / 0.55f, 0.0f), 1.0f);
        depth[i] = cut * cut * (3.0f - 2.0f * cut);
    }
    // A joint is a line. A speck of a few dark texels, clear of the edge, is the grain of the stone.
    std::vector<int> patch;
    std::vector<unsigned char> seen(depth.size(), 0);
    for (int start = 0; start < kSize * kSize; start++)
    {
        if (seen[static_cast<size_t>(start)] || depth[static_cast<size_t>(start)] <= 0.05f)
        {
            continue;
        }
        patch.assign(1, start);
        seen[static_cast<size_t>(start)] = 1;
        bool atEdge = false;
        for (size_t k = 0; k < patch.size(); k++)
        {
            const int x = patch[k] % kSize, y = patch[k] / kSize;
            atEdge = atEdge || x == 0 || y == 0 || x == kSize - 1 || y == kSize - 1;
            for (int ny = std::max(y - 1, 0); ny <= std::min(y + 1, kSize - 1); ny++)
            {
                for (int nx = std::max(x - 1, 0); nx <= std::min(x + 1, kSize - 1); nx++)
                {
                    const int next = ny * kSize + nx;
                    if (!seen[static_cast<size_t>(next)] && depth[static_cast<size_t>(next)] > 0.05f)
                    {
                        seen[static_cast<size_t>(next)] = 1;
                        patch.push_back(next);
                    }
                }
            }
        }
        if (patch.size() < (atEdge ? 5u : 18u))
        {
            for (int at : patch)
            {
                depth[static_cast<size_t>(at)] = 0.0f;
            }
        }
    }
    // Turn 1007: a picture without joints (grass, soil, gravel, asphalt) is rough all over: the light texels are the tufts
    // and the stones. Only what is a few texels wide counts, or a stain would be a hill.
    float jointed = 0.0f;
    for (float cut : depth)
    {
        jointed += cut;
    }
    const float loose = std::min(std::max(1.5f - jointed / static_cast<float>(depth.size()) / 0.04f, 0.0f), 1.0f);
    std::vector<float> rough(inner.size(), 0.0f);
    if (loose > 0.0f)
    {
        const std::vector<float> fine = Mean(luma, 1), wide = Mean(luma, 5);
        for (size_t i = 0; i < rough.size(); i++)
        {
            const size_t from = (i / kSize + kPad) * kPadded + (i % kSize + kPad);
            rough[i] = loose * std::min(std::max(1.1f * (fine[from] - wide[from]), -0.10f), 0.10f);
        }
    }
    // The panes with their ragged edges and the curtains' gaps closed, so that a window is one straight-sided recess.
    std::vector<float> glass(luma.size(), 0.0f);
    for (int i = 0; i < kSize * kSize; i++)
    {
        glass[static_cast<size_t>(i / kSize + kPad) * kPadded + (i % kSize + kPad)] = panes[static_cast<size_t>(i)] ? 1.0f : 0.0f;
    }
    Spread(&glass, 4, true);
    Spread(&glass, 4, false);
    pOut->resize(inner.size());
    for (size_t i = 0; i < inner.size(); i++)
    {
        const bool pane = glass[(i / kSize + kPad) * kPadded + (i % kSize + kPad)] > 0.5f;
        (*pOut)[i] = pane ? wall - 0.50f : 0.30f * inner[i] - 0.42f * depth[i] + rough[i];
    }
}
} // namespace PortTileHeight
