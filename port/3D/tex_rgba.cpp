#include "tex_rgba.hpp"
#include "asset_pack.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstring>
#include <vector>

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif

namespace PortMipTexture
{
float MaxAnisotropy(const GLFuncs& gl)
{
    static const float sMax = [&gl] {
        GLint count = 0;
        gl.glGetIntegerv(GL_NUM_EXTENSIONS, &count);
        for (GLint i = 0; i < count; i++)
        {
            const char* pName = reinterpret_cast<const char*>(gl.glGetStringi(GL_EXTENSIONS, i));
            if (pName && (!strcmp(pName, "GL_EXT_texture_filter_anisotropic") ||
                          !strcmp(pName, "GL_ARB_texture_filter_anisotropic")))
            {
                GLint most = 1;
                gl.glGetIntegerv(0x84FF, &most); // GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
                return static_cast<float>(most < 1 ? 1 : (most < 16 ? most : 16));
            }
        }
        return 1.0f;
    }();
    return sMax;
}

Texture Load(const GLFuncs& gl, const char* path, bool repeat)
{
    Texture texture = {0, 0, 0, false, {}};
    // SDL's IO so the sheets load from the APK's assets on Android, where stdio cannot reach them.
    // A "pak:" path is a sheet of the asset pack (asset_pack.hpp).
    SDL_IOStream* pIo = PortAssetPack::OpenIO(path);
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
    const float anisotropy = MaxAnisotropy(gl);
    if (anisotropy > 1.0f)
    {
        gl.glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, anisotropy < 8.0f ? anisotropy : 8.0f);
    }

    texture.mWidth = static_cast<int>(size[0]);
    texture.mHeight = static_cast<int>(size[1]);
    texture.mLoaded = true;
    texture.mPixels.swap(pixels);
    fprintf(stderr, "[atlas] %s: %dx%d\n", path, texture.mWidth, texture.mHeight);
    return texture;
}
} // namespace PortMipTexture
