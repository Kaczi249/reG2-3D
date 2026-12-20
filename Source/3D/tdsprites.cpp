#include "tdsprites.hpp"

#include "reg2_shaders_text.hpp"

#include "gl_renderer.hpp"
#include "pass3d.hpp"
#include "shader_common.hpp"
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

PortShader::Program sProgram;
PortPass3D::LightUniforms sLight;
GLuint sVao;
GLuint sVbo;
bool sFailed;

const char* const kAttributes[2] = {"aPos", "aUv"};

const char* kVS = PortShaderText::kTdSpritesVert;

const char* kFS = PortShaderText::kTdSpritesFrag;

bool EnsureProgram(const GLFuncs& gl)
{
    if (sProgram.mOk)
    {
        return true;
    }
    if (sFailed)
    {
        return false;
    }
    std::string vs(kVS);
    const size_t at = vs.find("LIGHT_GLSL");
    if (at != std::string::npos)
    {
        vs.replace(at, strlen("LIGHT_GLSL"), PortShader::kLightGlsl);
    }
    const char* pVersion = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
    const bool es = pVersion && strncmp(pVersion, "OpenGL ES", 9) == 0;
    sProgram = PortShader::BuildWithAttributes(gl, es, vs.c_str(), kFS, "render3d/tdsprites", kAttributes, 2);
    if (!sProgram.mOk)
    {
        sFailed = true;
        return false;
    }
    PortPass3D::LookUpLight(gl, sProgram, &sLight);
    gl.glGenVertexArrays(1, &sVao);
    gl.glGenBuffers(1, &sVbo);
    return true;
}

struct Vertex
{
    float x, y, z, u, v;
};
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

void DrawShadow(const GLFuncs& gl)
{
    if (sCommitted.empty())
    {
        return;
    }
    // Turn 345: the Vulkan shadow passes take the cards as quads; the GL program only runs when the GL path owns the
    // maps (REG2_3D_TDGL=1 or a machine without the backend).
    if (PortVkModels::Capturing())
    {
        CaptureVulkanCards();
        return;
    }
    if (!EnsureProgram(gl))
    {
        return;
    }
    gl.glUseProgram(sProgram.mId);
    PortPass3D::UploadLight(gl, sLight);
    const GLint uTex = PortShader::Uniform(gl, sProgram, "uTex");
    gl.glUniform1i(uTex, 0);
    gl.glBindSampler(0, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindVertexArray(sVao);
    gl.glBindBuffer(GL_ARRAY_BUFFER, sVbo);
    gl.glEnableVertexAttribArray(0);
    gl.glEnableVertexAttribArray(1);

    std::vector<Vertex> batch;
    batch.reserve(64);
    GLuint bound = 0;
    for (size_t i = 0; i <= sCommitted.size(); i++)
    {
        const Card* pCard = i < sCommitted.size() ? &sCommitted[i] : nullptr;
        if (pCard && (!pCard->mpTex || !pCard->mpTex->mId))
        {
            pCard = nullptr;
        }
        if (pCard && pCard->mpTex->mId == bound)
        {
            const Card& c = *pCard;
            const float hw = c.mWidth * 0.5f;
            float dirX, dirY;
            CardDirection(c, &dirX, &dirY);
            const float lx = c.mX - dirX * hw, ly = c.mY - dirY * hw;
            const float rx = c.mX + dirX * hw, ry = c.mY + dirY * hw;
            const float z0 = c.mZ, z1 = c.mZ + c.mHeight;
            // Upright card: bottom edge on the sprite's footprint centre line, top a sprite height above it; the
            // image's first row (v0) is its top, so v increases downwards as on the game's own quad.
            const Vertex bl = {lx, ly, z0, c.mU0, c.mV1};
            const Vertex br = {rx, ry, z0, c.mU1, c.mV1};
            const Vertex tr = {rx, ry, z1, c.mU1, c.mV0};
            const Vertex tl = {lx, ly, z1, c.mU0, c.mV0};
            batch.push_back(bl);
            batch.push_back(br);
            batch.push_back(tr);
            batch.push_back(bl);
            batch.push_back(tr);
            batch.push_back(tl);
            continue;
        }
        if (!batch.empty())
        {
            gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(batch.size() * sizeof(Vertex)), &batch[0],
                            GL_STREAM_DRAW);
            gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(0));
            gl.glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                     reinterpret_cast<const void*>(sizeof(float) * 3));
            gl.glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(batch.size()));
            batch.clear();
        }
        if (!pCard)
        {
            continue;
        }
        bound = pCard->mpTex->mId;
        gl.glBindTexture(GL_TEXTURE_2D, bound);
        const Card& c = *pCard;
        const float hw = c.mWidth * 0.5f;
        float dirX, dirY;
        CardDirection(c, &dirX, &dirY);
        const float lx = c.mX - dirX * hw, ly = c.mY - dirY * hw;
        const float rx = c.mX + dirX * hw, ry = c.mY + dirY * hw;
        const float z0 = c.mZ, z1 = c.mZ + c.mHeight;
        const Vertex bl = {lx, ly, z0, c.mU0, c.mV1};
        const Vertex br = {rx, ry, z0, c.mU1, c.mV1};
        const Vertex tr = {rx, ry, z1, c.mU1, c.mV0};
        const Vertex tl = {lx, ly, z1, c.mU0, c.mV0};
        batch.push_back(bl);
        batch.push_back(br);
        batch.push_back(tr);
        batch.push_back(bl);
        batch.push_back(tr);
        batch.push_back(tl);
    }
    gl.glBindVertexArray(0);
    gl.glActiveTexture(GL_TEXTURE0);
}

void Shutdown()
{
    sCaptured.clear();
    sCommitted.clear();
    sCapturing = false;
    sCarSpriteShadowLift = 0.0f;
    sProgram.mId = 0;
    sProgram.mOk = false;
    sVao = 0;
    sVbo = 0;
    sFailed = false;
}
} // namespace PortTdSprites
