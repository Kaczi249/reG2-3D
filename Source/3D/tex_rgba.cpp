#include "tex_rgba.hpp"

#include "vk_models.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstring>
#include <vector>

namespace PortMipTexture
{
Texture Load(const char* path)
{
    Texture texture = {0, 0, 0, false, {}};
    // SDL's IO so the sheets load from the APK's assets on Android, where stdio cannot reach them.
    SDL_IOStream* pIo = SDL_IOFromFile(path, "rb");
    if (!pIo)
    {
        return texture;
    }
    char magic[4] = {0, 0, 0, 0};
    uint32_t size[2] = {0, 0};
    const bool headerOk = SDL_ReadIO(pIo, magic, 4) == 4 && memcmp(magic, "RGBA", 4) == 0 &&
                          SDL_ReadIO(pIo, size, sizeof(uint32_t) * 2) == static_cast<Sint64>(sizeof(uint32_t) * 2) &&
                          size[0] > 0 && size[1] > 0 && size[0] <= 8192 && size[1] <= 8192;
    if (!headerOk)
    {
        SDL_CloseIO(pIo);
        fprintf(stderr, "[atlas] %s: not an .rgba sheet\n", path);
        return texture;
    }
    const size_t bytes = static_cast<size_t>(size[0]) * size[1] * 4;
    std::vector<unsigned char> pixels(bytes);
    const bool dataOk = SDL_ReadIO(pIo, &pixels[0], bytes) == static_cast<Sint64>(bytes);
    SDL_CloseIO(pIo);
    if (!dataOk)
    {
        fprintf(stderr, "[atlas] %s: truncated sheet\n", path);
        return texture;
    }

    // Turn 342: the 3D view is Vulkan-only — no GL texture, only the registry entry the Vulkan model pass uploads.
    static unsigned int sNextId = 0x20000000u;
    texture.mId = ++sNextId;
    texture.mWidth = static_cast<int>(size[0]);
    texture.mHeight = static_cast<int>(size[1]);
    texture.mLoaded = true;
    texture.mPixels.swap(pixels);
    PortVkModels::RegisterTexture(texture.mId, &texture.mPixels[0], texture.mWidth, texture.mHeight,
                                  PortVkModels::kLinearMips);
    fprintf(stderr, "[atlas] %s: %dx%d\n", path, texture.mWidth, texture.mHeight);
    return texture;
}
} // namespace PortMipTexture
