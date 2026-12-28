// Sprite-sheet textures for the 3D passes, read from a raw file so the port needs no PNG decoder.
//
// The sheets are the ones the addons already carry as .png for the rest of the pipeline; `tools/atlas_to_rgba.py`
// writes the .rgba next to them, which is a small header followed by the pixels as they are.
// Format: "RGBA", uint32 width, uint32 height, then height rows of width RGBA bytes, top row first.
#pragma once

#include "gl_funcs.hpp"

#include <vector>

namespace PortMipTexture
{
struct Texture
{
    GLuint mId;
    int mWidth;
    int mHeight;
    bool mLoaded;
    // The decoded pixels (RGBA, top row first): the Vulkan model pass (vk_models.cpp) uploads the same bytes.
    std::vector<unsigned char> mPixels;
};

// Loads `path` and uploads it as a mipmapped texture. A missing or malformed file leaves mLoaded false and the id 0,
// and the passes then draw their material colour alone. `repeat` sets the wrap to GL_REPEAT for the tiling detail
// tiles (the pedestrians' skin, cloth, hair and leather: sampled through a uv that runs in tiles per metre).
Texture Load(const GLFuncs& gl, const char* path, bool repeat = false);

// The anisotropy to ask for, 16 at most: 1 on a driver without the extension, which takes the parameter for an error.
float MaxAnisotropy(const GLFuncs& gl);
} // namespace PortMipTexture
