#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Turn 1213: the order of a mesh's triangles. A card keeps the last vertices it has worked out, a dozen or more, and a triangle
// that shares them costs nothing. The files of the bodies list their triangles so that every vertex is worked out almost twice
// over (1.15 vertices a triangle where 0.6 would do), and a body's vertex is a dear one: four joints, in the picture and in
// every shadow map. Here a fan of triangles is followed by the one of a vertex still kept: Sander, Nehab, Barczak, "Fast
// Triangle Reordering for Vertex Locality and Reduced Overdraw" (SIGGRAPH 2007). The time is a few passes over the list. The
// triangles and their winding stay the same.
namespace PortMeshOrder
{
inline void ForVertexCache(std::vector<uint32_t>& idx, size_t vertices, uint32_t cache = 16u)
{
    const size_t triangles = idx.size() / 3;
    if (triangles < 8 || idx.size() % 3 != 0)
    {
        return;
    }
    std::vector<uint32_t> live(vertices, 0u), first(vertices + 1, 0u), around(idx.size()), seen(vertices, 0u), dead, ring, out;
    for (const uint32_t v : idx)
    {
        if (v >= vertices)
        {
            return;
        }
        live[v]++;
    }
    for (size_t v = 0; v < vertices; v++)
    {
        first[v + 1] = first[v] + live[v];
    }
    {
        std::vector<uint32_t> at(first.begin(), first.end() - 1);
        for (size_t i = 0; i < idx.size(); i++)
        {
            around[at[idx[i]]++] = static_cast<uint32_t>(i / 3);
        }
    }
    std::vector<bool> placed(triangles, false);
    out.reserve(idx.size());
    dead.reserve(idx.size());
    uint32_t clock = cache + 1;
    size_t cursor = 0;
    int64_t fan = idx[0];
    while (fan >= 0)
    {
        ring.clear();
        for (uint32_t k = first[static_cast<size_t>(fan)]; k < first[static_cast<size_t>(fan) + 1]; k++)
        {
            const uint32_t t = around[k];
            if (placed[t])
            {
                continue;
            }
            placed[t] = true;
            for (size_t c = 0; c < 3; c++)
            {
                const uint32_t v = idx[t * size_t{3} + c];
                out.push_back(v);
                dead.push_back(v);
                ring.push_back(v);
                live[v]--;
                if (clock - seen[v] > cache)
                {
                    seen[v] = clock++;
                }
            }
        }
        // The next fan: the oldest vertex still kept that will be kept until its own triangles are through.
        fan = -1;
        int64_t best = -1;
        for (const uint32_t v : ring)
        {
            if (live[v] > 0)
            {
                const uint32_t age = clock - seen[v];
                const int64_t worth = age + 2u * live[v] <= cache ? static_cast<int64_t>(age) : 0;
                if (worth > best)
                {
                    best = worth;
                    fan = v;
                }
            }
        }
        while (fan < 0 && !dead.empty())
        {
            const uint32_t v = dead.back();
            dead.pop_back();
            fan = live[v] > 0 ? static_cast<int64_t>(v) : -1;
        }
        for (; fan < 0 && cursor < vertices; cursor++)
        {
            fan = live[cursor] > 0 ? static_cast<int64_t>(cursor) : -1;
        }
    }
    idx = std::move(out);
}
} // namespace PortMeshOrder
