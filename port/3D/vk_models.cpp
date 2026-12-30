#include "vk_models.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace PortVkModels
{
void BeginFrame();
namespace
{
struct TextureEntry
{
    unsigned int mGlId;
    std::vector<unsigned char> mPixels;
    int mWidth;
    int mHeight;
    int mFilter;
    // Turn 315: bumped whenever the pixels are written, so the Vulkan side can keep one image per entry and re-upload
    // it only when the GL path really changed the texture.
    unsigned int mVersion;
};
std::vector<TextureEntry> sTextures;
// Turn 689: the GL texture id -> index table. FindTexture was a linear scan over every registered texture and the
// capture calls it five times per model draw — a shadow pass's casters, the colour pass and the reflection pass
// walked the whole list thousands of times a frame (the near shadow's CPU millisecond).
std::unordered_map<unsigned int, int> sTextureIndex;
std::vector<Draw> sDraws;
std::vector<Draw> sCasterDraws;
std::vector<int> sCasterPassDraws[kCasterPasses];
std::vector<Draw> sReflectDraws;
// Turn 670: the bones of the skinned draws (see Draw::mBoneIndex).
std::vector<std::array<float, kMaxBones * 16>> sDrawBones;
std::vector<SpriteDraw> sSpriteDraws;
std::vector<SpriteDraw> sCasterSpriteDraws;
std::vector<CardDraw> sCasterCards;
std::vector<SpriteDraw> sReflectSpriteDraws;
int sSeq;
unsigned int sFrameSerial;
bool sCapturing;
bool sHasReflectionFrame;
float sReflectRows[PortPass3D::kWorldFrameRows][4];
std::vector<unsigned char> sReflectDynLights;
std::vector<unsigned char> sReflectLampSlots;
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
        BeginFrame();
    }
}

void BeginFrame()
{
    // Turn 317: a serial per captured frame, so the Vulkan side can tell that two shots belong to the same frame (the
    // shadow maps are drawn by the first and reused by the second).
    sFrameSerial++;
    // REG2_3D_VKCAPDBG: every 120 captures, what the last one held for each pass.
    static const bool sCapDbg = getenv("REG2_3D_VKCAPDBG") != nullptr;
    static int sCaptures;
    if (sCapDbg && !sDraws.empty() && ++sCaptures % 120 == 0)
    {
        size_t lampDraws = 0;
        int lampTiles = 0;
        for (int pass = 2; pass < kCasterPasses; pass++)
        {
            lampDraws += sCasterPassDraws[pass].size();
            lampTiles += sCasterPassDraws[pass].empty() ? 0 : 1;
        }
        fprintf(stderr, "[vkpasses] far %d, near %d, lamps %d in %d tiles, mirror %d, colour %d; %d caster records\n",
                static_cast<int>(sCasterPassDraws[0].size()), static_cast<int>(sCasterPassDraws[1].size()),
                static_cast<int>(lampDraws), lampTiles, static_cast<int>(sReflectDraws.size()),
                static_cast<int>(sDraws.size()), static_cast<int>(sCasterDraws.size()));
    }
    sDraws.clear();
    sCasterDraws.clear();
    for (std::vector<int>& list : sCasterPassDraws)
    {
        list.clear();
    }
    sReflectDraws.clear();
    sDrawBones.clear();
    sSpriteDraws.clear();
    sCasterSpriteDraws.clear();
    sReflectSpriteDraws.clear();
    sCasterCards.clear();
    sSeq = 0;
    sHasReflectionFrame = false;
    sReflectDynLights.clear();
    sReflectLampSlots.clear();
}

void NextEye()
{
    sDraws.clear();
    sSpriteDraws.clear();
    sCapturing = true;
}

void AddDraw(const Draw& draw)
{
    // Turn 670: straight into its list — one copy of the ~420 B draw instead of a local copy and a push.
    std::vector<Draw>& target = draw.mPass == -1 ? sDraws : (draw.mPass <= -2 ? sReflectDraws : sCasterDraws);
    target.push_back(draw);
    target.back().mSeq = sSeq++;
    if (draw.mPass >= 0)
    {
        AddCasterRef(draw.mPass, static_cast<int>(sCasterDraws.size()) - 1);
    }
}

int AddDrawBones(const float* pBones)
{
    std::array<float, kMaxBones * 16> bones;
    memcpy(bones.data(), pBones, sizeof(float) * bones.size());
    const int index = static_cast<int>(sDrawBones.size());
    sDrawBones.push_back(bones);
    return index;
}

const float* GetDrawBones(int boneIndex)
{
    if (boneIndex < 0 || boneIndex >= static_cast<int>(sDrawBones.size()))
    {
        return nullptr;
    }
    return sDrawBones[static_cast<size_t>(boneIndex)].data();
}

int DrawBoneCount()
{
    return static_cast<int>(sDrawBones.size());
}

unsigned int FrameSerial()
{
    return sFrameSerial;
}

int ReflectDrawCount()
{
    return static_cast<int>(sReflectDraws.size());
}

const Draw* GetReflectDraw(int index)
{
    if (index < 0 || index >= static_cast<int>(sReflectDraws.size()))
    {
        return nullptr;
    }
    return &sReflectDraws[static_cast<size_t>(index)];
}

void AddCasterRef(int pass, int index)
{
    if (pass >= 0 && pass < kCasterPasses)
    {
        sCasterPassDraws[pass].push_back(index);
    }
}

const std::vector<int>& CasterPassDraws(int pass)
{
    static const std::vector<int> sNone;
    return pass >= 0 && pass < kCasterPasses ? sCasterPassDraws[pass] : sNone;
}

void CutCasterPass(int pass, size_t count)
{
    if (pass >= 0 && pass < kCasterPasses && sCasterPassDraws[pass].size() > count)
    {
        sCasterPassDraws[pass].resize(count);
    }
}

int CasterDrawCount()
{
    return static_cast<int>(sCasterDraws.size());
}

const Draw* GetCasterDraw(int index)
{
    if (index < 0 || index >= static_cast<int>(sCasterDraws.size()))
    {
        return nullptr;
    }
    return &sCasterDraws[static_cast<size_t>(index)];
}

void AddCardDraw(const CardDraw& draw)
{
    CardDraw copy = draw;
    copy.mSeq = sSeq++;
    sCasterCards.push_back(copy);
}

int CasterCardDrawCount()
{
    return static_cast<int>(sCasterCards.size());
}

const CardDraw* GetCasterCardDraw(int index)
{
    if (index < 0 || index >= static_cast<int>(sCasterCards.size()))
    {
        return nullptr;
    }
    return &sCasterCards[static_cast<size_t>(index)];
}

void AddSpriteDraw(const SpriteDraw& draw)
{
    SpriteDraw copy = draw;
    copy.mSeq = sSeq++;
    if (copy.mPass == -1)
    {
        sSpriteDraws.push_back(copy);
    }
    else if (copy.mPass <= -2)
    {
        sReflectSpriteDraws.push_back(copy);
    }
    else
    {
        sCasterSpriteDraws.push_back(copy);
    }
}

int ReflectSpriteDrawCount()
{
    return static_cast<int>(sReflectSpriteDraws.size());
}

const SpriteDraw* GetReflectSpriteDraw(int index)
{
    if (index < 0 || index >= static_cast<int>(sReflectSpriteDraws.size()))
    {
        return nullptr;
    }
    return &sReflectSpriteDraws[static_cast<size_t>(index)];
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

int CasterSpriteDrawCount()
{
    return static_cast<int>(sCasterSpriteDraws.size());
}

const SpriteDraw* GetCasterSpriteDraw(int index)
{
    if (index < 0 || index >= static_cast<int>(sCasterSpriteDraws.size()))
    {
        return nullptr;
    }
    return &sCasterSpriteDraws[static_cast<size_t>(index)];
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
    static unsigned int sVersion;
    std::unordered_map<unsigned int, int>::iterator found = sTextureIndex.find(glId);
    if (found != sTextureIndex.end())
    {
        TextureEntry& entry = sTextures[static_cast<size_t>(found->second)];
        entry.mWidth = width;
        entry.mHeight = height;
        entry.mFilter = filter;
        // Turn 345: the same pixels again (a top-down sprite card registers its texture every frame) must not bump
        // the version — the Vulkan side would re-upload the image every shot.
        if (entry.mPixels.size() == bytes && memcmp(&entry.mPixels[0], pPixels, bytes) == 0)
        {
            return;
        }
        entry.mPixels.resize(bytes);
        memcpy(&entry.mPixels[0], pPixels, bytes);
        entry.mVersion = ++sVersion;
        return;
    }
    TextureEntry entry;
    entry.mGlId = glId;
    entry.mVersion = ++sVersion;
    entry.mWidth = width;
    entry.mHeight = height;
    entry.mFilter = filter;
    entry.mPixels.resize(bytes);
    memcpy(&entry.mPixels[0], pPixels, bytes);
    sTextureIndex.emplace(glId, static_cast<int>(sTextures.size()));
    sTextures.push_back(entry);
}

int FindTexture(unsigned int glId)
{
    if (!glId)
    {
        return -1;
    }
    std::unordered_map<unsigned int, int>::const_iterator found = sTextureIndex.find(glId);
    return found != sTextureIndex.end() ? found->second : -1;
}

int TextureCount()
{
    return static_cast<int>(sTextures.size());
}

TextureView GetTexture(int index)
{
    TextureView view = {nullptr, 0, 0, 0, 0};
    if (index < 0 || index >= static_cast<int>(sTextures.size()))
    {
        return view;
    }
    const TextureEntry& entry = sTextures[static_cast<size_t>(index)];
    view.mPixels = entry.mPixels.empty() ? nullptr : &entry.mPixels[0];
    view.mWidth = entry.mWidth;
    view.mHeight = entry.mHeight;
    view.mFilter = entry.mFilter;
    view.mVersion = entry.mVersion;
    return view;
}
void SetReflectionFrame(const float rows[PortPass3D::kWorldFrameRows][4], const std::vector<unsigned char>& dynLights,
                        const std::vector<unsigned char>& lampSlots)
{
    memcpy(sReflectRows, rows, sizeof(sReflectRows));
    sReflectDynLights = dynLights;
    sReflectLampSlots = lampSlots;
    sHasReflectionFrame = true;
}

bool HasReflectionFrame()
{
    return sHasReflectionFrame;
}

void ClearReflectionFrame()
{
    sHasReflectionFrame = false;
    sReflectDynLights.clear();
    sReflectLampSlots.clear();
}

void GetReflectionFrame(float rows[PortPass3D::kWorldFrameRows][4], std::vector<unsigned char>* pDynLights,
                        std::vector<unsigned char>* pLampSlots)
{
    memcpy(rows, sReflectRows, sizeof(sReflectRows));
    if (pDynLights)
    {
        *pDynLights = sReflectDynLights;
    }
    if (pLampSlots)
    {
        *pLampSlots = sReflectLampSlots;
    }
}

} // namespace PortVkModels
