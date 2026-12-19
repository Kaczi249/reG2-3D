#include "vk_models.hpp"

#include <cstring>
#include <vector>

namespace PortVkModels
{
namespace
{
struct TextureEntry
{
    unsigned int mGlId;
    std::vector<unsigned char> mPixels;
    int mWidth;
    int mHeight;
    int mFilter;
};
std::vector<TextureEntry> sTextures;
std::vector<Draw> sDraws;
std::vector<SpriteDraw> sSpriteDraws;
int sSeq;
bool sCapturing;
} // namespace

bool Capturing()
{
    return sCapturing;
}

void SetCapture(bool on)
{
    sCapturing = on;
    if (on)
    {
        sDraws.clear();
        sSpriteDraws.clear();
        sSeq = 0;
    }
}

void BeginFrame()
{
    sDraws.clear();
    sSpriteDraws.clear();
    sSeq = 0;
}

void AddDraw(const Draw& draw)
{
    Draw copy = draw;
    copy.mSeq = sSeq++;
    sDraws.push_back(copy);
}

void AddSpriteDraw(const SpriteDraw& draw)
{
    SpriteDraw copy = draw;
    copy.mSeq = sSeq++;
    sSpriteDraws.push_back(copy);
}

int SpriteDrawCount()
{
    return static_cast<int>(sSpriteDraws.size());
}

const SpriteDraw* GetSpriteDraw(int index)
{
    if (index < 0 || index >= static_cast<int>(sSpriteDraws.size()))
    {
        return nullptr;
    }
    return &sSpriteDraws[static_cast<size_t>(index)];
}

int DrawCount()
{
    return static_cast<int>(sDraws.size());
}

const Draw* GetDraw(int index)
{
    if (index < 0 || index >= static_cast<int>(sDraws.size()))
    {
        return nullptr;
    }
    return &sDraws[static_cast<size_t>(index)];
}

void RegisterTexture(unsigned int glId, const void* pPixels, int width, int height, int filter)
{
    if (!glId || !pPixels || width <= 0 || height <= 0)
    {
        return;
    }
    const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    for (size_t i = 0; i < sTextures.size(); i++)
    {
        if (sTextures[i].mGlId == glId)
        {
            TextureEntry& entry = sTextures[i];
            entry.mWidth = width;
            entry.mHeight = height;
            entry.mFilter = filter;
            entry.mPixels.resize(bytes);
            memcpy(&entry.mPixels[0], pPixels, bytes);
            return;
        }
    }
    TextureEntry entry;
    entry.mGlId = glId;
    entry.mWidth = width;
    entry.mHeight = height;
    entry.mFilter = filter;
    entry.mPixels.resize(bytes);
    memcpy(&entry.mPixels[0], pPixels, bytes);
    sTextures.push_back(entry);
}

int FindTexture(unsigned int glId)
{
    if (!glId)
    {
        return -1;
    }
    for (size_t i = 0; i < sTextures.size(); i++)
    {
        if (sTextures[i].mGlId == glId)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int TextureCount()
{
    return static_cast<int>(sTextures.size());
}

TextureView GetTexture(int index)
{
    TextureView view = {nullptr, 0, 0, 0};
    if (index < 0 || index >= static_cast<int>(sTextures.size()))
    {
        return view;
    }
    const TextureEntry& entry = sTextures[static_cast<size_t>(index)];
    view.mPixels = entry.mPixels.empty() ? nullptr : &entry.mPixels[0];
    view.mWidth = entry.mWidth;
    view.mHeight = entry.mHeight;
    view.mFilter = entry.mFilter;
    return view;
}
} // namespace PortVkModels
