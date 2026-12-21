#include "tex_rgba.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstring>
#include <vector>

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif

namespace PortMipTexture
{
Texture Load(const GLFuncs& gl, const char* path, bool repeat)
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

    gl.glGenTextures(1, &texture.mId);
    gl.glBindTexture(GL_TEXTURE_2D, texture.mId);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(size[0]), static_cast<GLsizei>(size[1]), 0,
                    GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
    // Mipmaps and anisotropic filtering: the sheets are sampled at wildly different scales on the same car, and
    // without them the bodywork crawls with aliasing as the camera moves.
    gl.glGenerateMipmap(GL_TEXTURE_2D);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    gl.glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 8.0f);

    texture.mWidth = static_cast<int>(size[0]);
    texture.mHeight = static_cast<int>(size[1]);
    texture.mLoaded = true;
    texture.mPixels.swap(pixels);
    fprintf(stderr, "[atlas] %s: %dx%d\n", path, texture.mWidth, texture.mHeight);
    return texture;
}
} // namespace PortMipTexture
