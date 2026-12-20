// Sprite-sheet textures for the 3D passes, read from a raw file so the port needs no PNG decoder.
//
// The sheets are the ones the addons already carry as .png for the rest of the pipeline; `tools/atlas_to_rgba.py`
// writes the .rgba next to them, which is a small header followed by the pixels as they are.
// Format: "RGBA", uint32 width, uint32 height, then height rows of width RGBA bytes, top row first.
#pragma once

#include <vector>

namespace PortMipTexture
{
struct Texture
{
    // Turn 342: the Vulkan-only 3D view has no GL texture object — the id is the key the Vulkan texture registry
    // indexes this sheet's pixels by (PortVkModels::RegisterTexture).
    unsigned int mId;
    int mWidth;
    int mHeight;
    bool mLoaded;
    // The decoded pixels (RGBA, top row first): the Vulkan model pass (vk_models.cpp) uploads the same bytes.
    std::vector<unsigned char> mPixels;
};

// Loads `path` and registers its pixels with the Vulkan texture registry. A missing or malformed file leaves
// mLoaded false and the id 0, and the passes then draw their material colour alone.
Texture Load(const char* path);
} // namespace PortMipTexture
