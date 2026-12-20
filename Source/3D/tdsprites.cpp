#include "tdsprites.hpp"

#include "gl_renderer.hpp"
#include "pass3d.hpp"
#include "vk_models.hpp"

#include <math.h>
#include <string.h>
#include <string>
#include <vector>

// Resolved by gbh_api.cpp (the texture cache's alpha variant of the game's sprite texture).
RTexture* port_ResolveAlphaTexture(STexture* pTexture);
// Resolved by gbh_api.cpp (turn 345): the alpha variant's pixels, for the Vulkan shadow maps.
bool port_ExpandAlphaTexture(STexture* pTexture, std::vector<unsigned int>* pOut, int* pWidth, int* pHeight);

namespace PortTdSprites
{
namespace
{
struct Card
{
    RTexture* mpTex;
    const STexture* mpSource; // the game's sprite texture (turn 345: the Vulkan shadow maps expand its alpha art)
    float mX, mY, mZ;
    float mRightX, mRightY;
    float mWidth, mHeight;
    float mU0, mV0, mU1, mV1;
    bool mFacesSun;
};

std::vector<Card> sCaptured;  // this frame's sprites (the previous frame's, while the new frame captures)
std::vector<Card> sCommitted; // what the shadow pass draws
bool sCapturing;
float sCarSpriteShadowLift;  // see SetCarSpriteShadowLift

} // namespace

int Count()
{
    return static_cast<int>(sCommitted.size());
}

void BeginCapture()
{
    sCaptured.clear();
    sCapturing = true;
}

void StopCapture()
{
    sCapturing = false;
}

bool Capturing()
{
    return sCapturing;
}

void SetCarSpriteShadowLift(float lift)
{
    sCarSpriteShadowLift = lift;
}

float TakeCarSpriteShadowLift()
{
    const float lift = sCarSpriteShadowLift;
    sCarSpriteShadowLift = 0.0f;
    return lift;
}

void Capture(STexture* pTexture, float x, float y, float z, float angle, float width, float height,
             bool facesSun)
{
    if (!sCapturing || !pTexture || width <= 0.0f || height <= 0.0f)
    {
        return;
    }
    RTexture* pTex = port_ResolveAlphaTexture(pTexture);
    if (!pTex || !pTex->mId || pTex->mWidth <= 0 || pTex->mHeight <= 0)
    {
        return;
    }
    // Sprite::Draw maps its canvas 0.3 .. (w - 0.3) onto the quad; the renderer's texture is the square slot the
    // palette-expanded sprite was uploaded to.
    const float u0 = 0.3f / static_cast<float>(pTex->mWidth);
    const float v0 = 0.3f / static_cast<float>(pTex->mHeight);
    const float u1 = (static_cast<float>(pTexture->field_E_width) - 0.3f) / static_cast<float>(pTex->mWidth);
    const float v1 = (static_cast<float>(pTexture->field_10_height) - 0.3f) / static_cast<float>(pTex->mHeight);
    Card card = {};
    card.mpTex = pTex;
    card.mpSource = pTexture;
    card.mX = x;
    card.mY = y;
    card.mZ = z;
    // The game rotates a sprite's corners by RotateByAngle: its local +X becomes (cos, -sin).
    card.mRightX = cosf(angle);
    card.mRightY = -sinf(angle);
    card.mWidth = width;
    card.mHeight = height;
    card.mU0 = u0;
    card.mV0 = v0;
    card.mU1 = u1;
    card.mV1 = v1;
    card.mFacesSun = facesSun;
    sCaptured.push_back(card);
}

unsigned int Commit()
{
    sCommitted.swap(sCaptured);
    sCaptured.clear();
    unsigned int hash = 2166136261u;
    for (size_t i = 0; i < sCommitted.size(); i++)
    {
        const Card& c = sCommitted[i];
        // Field by field: hashing the struct's raw bytes also hashed its padding, which is not initialised.
        const unsigned char* fields[] = {reinterpret_cast<const unsigned char*>(&c.mpTex),
                                         reinterpret_cast<const unsigned char*>(&c.mX),
                                         reinterpret_cast<const unsigned char*>(&c.mY),
                                         reinterpret_cast<const unsigned char*>(&c.mZ),
                                         reinterpret_cast<const unsigned char*>(&c.mRightX),
                                         reinterpret_cast<const unsigned char*>(&c.mRightY),
                                         reinterpret_cast<const unsigned char*>(&c.mWidth),
                                         reinterpret_cast<const unsigned char*>(&c.mHeight),
                                         reinterpret_cast<const unsigned char*>(&c.mU0),
                                         reinterpret_cast<const unsigned char*>(&c.mV0),
                                         reinterpret_cast<const unsigned char*>(&c.mU1),
                                         reinterpret_cast<const unsigned char*>(&c.mV1),
                                         reinterpret_cast<const unsigned char*>(&c.mFacesSun)};
        const size_t sizes[] = {sizeof(c.mpTex), sizeof(c.mX), sizeof(c.mY), sizeof(c.mZ), sizeof(c.mRightX),
                                sizeof(c.mRightY), sizeof(c.mWidth), sizeof(c.mHeight), sizeof(c.mU0), sizeof(c.mV0),
                                sizeof(c.mU1), sizeof(c.mV1), sizeof(c.mFacesSun)};
        for (size_t f = 0; f < sizeof(sizes) / sizeof(sizes[0]); f++)
        {
            for (size_t k = 0; k < sizes[f]; k++)
            {
                hash ^= fields[f][k];
                hash *= 16777619u;
            }
        }
    }
    return hash;
}

// A card's horizontal axis: the sprite's own, unless it faces the light, in which case it is square to the sun's
// horizontal direction so the silhouette does not depend on how the sprite's art is rotated.
void CardDirection(const Card& c, float* pDirX, float* pDirY)
{
    *pDirX = c.mRightX;
    *pDirY = c.mRightY;
    if (!c.mFacesSun || PortPass3D::LampShadowPass())
    {
        return;
    }
    const PortPass3D::Sun sun = PortPass3D::EffectiveSun();
    const float len = sqrtf(sun.mToSun.mX * sun.mToSun.mX + sun.mToSun.mY * sun.mToSun.mY);
    if (len > 1e-4f)
    {
        *pDirX = -sun.mToSun.mY / len;
        *pDirY = sun.mToSun.mX / len;
    }
}

// Turn 345: the cards as Vulkan shadow casters — an upright quad per card, drawn by the Vulkan shadow passes with the
// world's depth pipeline (the alpha cut-out is the sprite's own silhouette, so a fence or grate lets the sun through).
void CaptureVulkanCards()
{
    int pass = 0;
    if (PortPass3D::ShadowPass())
    {
        pass = PortPass3D::ShadowNearPass() ? 1 : 0;
    }
    else if (PortPass3D::LampShadowPass())
    {
        pass = 2 + PortPass3D::LampShadowPassSlot();
    }
    else
    {
        return; // the colour pass and the mirror draw the sprites themselves
    }
    std::vector<unsigned int> pixels;
    for (size_t i = 0; i < sCommitted.size(); i++)
    {
        const Card& c = sCommitted[i];
        if (!c.mpTex || !c.mpTex->mId || !c.mpSource)
        {
            continue;
        }
        int width = 0;
        int height = 0;
        if (!port_ExpandAlphaTexture(const_cast<STexture*>(c.mpSource), &pixels, &width, &height) || width <= 0 ||
            height <= 0)
        {
            continue;
        }
        PortVkModels::RegisterTexture(c.mpTex->mId, &pixels[0], width, height, PortVkModels::kNearest);
        const float hw = c.mWidth * 0.5f;
        float dirX = 0.0f;
        float dirY = 0.0f;
        CardDirection(c, &dirX, &dirY);
        const float lx = c.mX - dirX * hw;
        const float ly = c.mY - dirY * hw;
        const float rx = c.mX + dirX * hw;
        const float ry = c.mY + dirY * hw;
        const float z0 = c.mZ;
        const float z1 = c.mZ + c.mHeight;
        PortVkModels::CardDraw draw = {};
        draw.mPass = pass;
        draw.mTexture = static_cast<int>(c.mpTex->mId);
        // bl, br, tr, tl — the same quad the GL pass builds.
        const float xs[4] = {lx, rx, rx, lx};
        const float ys[4] = {ly, ry, ry, ly};
        const float zs[4] = {z0, z0, z1, z1};
        const float us[4] = {c.mU0, c.mU1, c.mU1, c.mU0};
        const float vs[4] = {c.mV1, c.mV1, c.mV0, c.mV0};
        for (int k = 0; k < 4; k++)
        {
            draw.mPos[k][0] = xs[k];
            draw.mPos[k][1] = ys[k];
            draw.mPos[k][2] = zs[k];
            draw.mUv[k][0] = us[k];
            draw.mUv[k][1] = vs[k];
        }
        PortVkModels::AddCardDraw(draw);
    }
}

void DrawShadow()
{
    if (sCommitted.empty())
    {
        return;
    }
    // Turn 345/346: the cards are shadow casters of the Vulkan shadow passes only (the GL depth passes are gone);
    // CaptureVulkanCards records the quads the passes draw with the world's depth pipeline.
    if (PortVkModels::Capturing())
    {
        CaptureVulkanCards();
    }
}

void Shutdown()
{
    sCaptured.clear();
    sCommitted.clear();
    sCapturing = false;
    sCarSpriteShadowLift = 0.0f;
}
} // namespace PortTdSprites
