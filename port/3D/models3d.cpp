// The glTF loader for the addons' models. Deliberately dependency free: the port already ships no JSON
// library, a .glb is the one shape we need, and forty lines of scanner is cheaper to keep working than a
// new third party source that has to be rebuilt on six targets.
#include "models3d.hpp"
#include "mesh_order.hpp"
#include "asset_pack.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <utility>
#include <vector>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace PortModels3D
{
namespace
{
// "<addons>", resolved once by LoadAtStartup; the sheets are read from "<addons>/atlases".
char sAddonsDir[1024];
// ---- the smallest JSON tree a .glb needs -----------------------------------------------------------
struct JVal
{
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ };
    Type mType = NUL;
    double mNum = 0.0;
    bool mBool = false;
    std::string mStr;
    std::vector<JVal> mArr;
    // Two parallel vectors, not a vector of pair: a pair with an incomplete JVal is not a legal
    // std::vector element inside JVal's own definition.
    std::vector<std::string> mObjKeys;
    std::vector<JVal> mObjVals;

    const JVal* Get(const char* pKey) const
    {
        for (size_t i = 0; i < mObjKeys.size(); i++)
        {
            if (mObjKeys[i] == pKey)
            {
                return &mObjVals[i];
            }
        }
        return nullptr;
    }
    double Num(const char* pKey, double fallback = 0.0) const
    {
        const JVal* p = Get(pKey);
        return p && p->mType == NUM ? p->mNum : fallback;
    }
    const JVal* At(size_t i) const
    {
        return i < mArr.size() ? &mArr[i] : nullptr;
    }
};

class JParser
{
  public:
    JParser(const char* pBegin, const char* pEnd) : mp(pBegin), mpEnd(pEnd) {}

    bool Parse(JVal* pOut)
    {
        Skip();
        return Value(pOut);
    }

  private:
    const char* mp;
    const char* mpEnd;

    void Skip()
    {
        while (mp < mpEnd && (*mp == ' ' || *mp == '\t' || *mp == '\n' || *mp == '\r'))
        {
            mp++;
        }
    }
    bool Lit(const char* pWord)
    {
        const size_t len = strlen(pWord);
        if (static_cast<size_t>(mpEnd - mp) < len || strncmp(mp, pWord, len) != 0)
        {
            return false;
        }
        mp += len;
        return true;
    }
    bool Value(JVal* pOut)
    {
        Skip();
        if (mp >= mpEnd)
        {
            return false;
        }
        if (*mp == '{')
        {
            pOut->mType = JVal::OBJ;
            mp++;
            Skip();
            if (mp < mpEnd && *mp == '}')
            {
                mp++;
                return true;
            }
            for (;;)
            {
                Skip();
                JVal key;
                if (!String(&key.mStr))
                {
                    return false;
                }
                Skip();
                if (mp >= mpEnd || *mp != ':')
                {
                    return false;
                }
                mp++;
                JVal v;
                if (!Value(&v))
                {
                    return false;
                }
                pOut->mObjKeys.push_back(key.mStr);
                pOut->mObjVals.push_back(v);
                Skip();
                if (mp < mpEnd && *mp == ',')
                {
                    mp++;
                    continue;
                }
                if (mp < mpEnd && *mp == '}')
                {
                    mp++;
                    return true;
                }
                return false;
            }
        }
        if (*mp == '[')
        {
            pOut->mType = JVal::ARR;
            mp++;
            Skip();
            if (mp < mpEnd && *mp == ']')
            {
                mp++;
                return true;
            }
            for (;;)
            {
                JVal v;
                if (!Value(&v))
                {
                    return false;
                }
                pOut->mArr.push_back(v);
                Skip();
                if (mp < mpEnd && *mp == ',')
                {
                    mp++;
                    continue;
                }
                if (mp < mpEnd && *mp == ']')
                {
                    mp++;
                    return true;
                }
                return false;
            }
        }
        if (*mp == '"')
        {
            pOut->mType = JVal::STR;
            return String(&pOut->mStr);
        }
        if (Lit("true"))
        {
            pOut->mType = JVal::BOOL;
            pOut->mBool = true;
            return true;
        }
        if (Lit("false"))
        {
            pOut->mType = JVal::BOOL;
            return true;
        }
        if (Lit("null"))
        {
            pOut->mType = JVal::NUL;
            return true;
        }
        {
            char* pStop = nullptr;
            const double d = strtod(mp, &pStop);
            if (pStop == mp)
            {
                return false;
            }
            mp = pStop;
            pOut->mType = JVal::NUM;
            pOut->mNum = d;
            return true;
        }
    }
    bool String(std::string* pOut)
    {
        if (mp >= mpEnd || *mp != '"')
        {
            return false;
        }
        mp++;
        pOut->clear();
        while (mp < mpEnd && *mp != '"')
        {
            if (*mp == '\\' && mp + 1 < mpEnd)
            {
                mp++;
                switch (*mp)
                {
                    case 'n': pOut->push_back('\n'); break;
                    case 't': pOut->push_back('\t'); break;
                    case 'r': pOut->push_back('\r'); break;
                    case 'b': pOut->push_back('\b'); break;
                    case 'f': pOut->push_back('\f'); break;
                    case 'u':
                        // Only the ASCII range is kept: names and keys we read are ASCII.
                        if (mp + 4 < mpEnd)
                        {
                            char hex[5] = {mp[1], mp[2], mp[3], mp[4], 0};
                            const unsigned code = static_cast<unsigned>(strtoul(hex, nullptr, 16));
                            if (code < 0x80)
                            {
                                pOut->push_back(static_cast<char>(code));
                            }
                            mp += 4;
                        }
                        break;
                    default: pOut->push_back(*mp); break;
                }
                mp++;
                continue;
            }
            pOut->push_back(*mp++);
        }
        if (mp >= mpEnd)
        {
            return false;
        }
        mp++;
        return true;
    }
};

// ---- reading one accessor out of the binary chunk ---------------------------------------------------
struct Gltf
{
    const unsigned char* mpBin;
    size_t mBinSize;
    const JVal* pRoot;

    const JVal* Acc(size_t i) const
    {
        const JVal* pAcc = pRoot->Get("accessors");
        return pAcc ? pAcc->At(i) : nullptr;
    }
    const JVal* View(size_t i) const
    {
        const JVal* pViews = pRoot->Get("bufferViews");
        return pViews ? pViews->At(i) : nullptr;
    }

    // Copies one accessor into floats; VEC2/VEC3/VEC4 only. False when it is missing or outside the chunk.
    bool ReadFloats(size_t accessorIdx, int wantedComponents, std::vector<float>* pOut) const
    {
        const JVal* pAcc = Acc(accessorIdx);
        if (!pAcc)
        {
            return false;
        }
        const JVal* pViewIdx = pAcc->Get("bufferView");
        if (!pViewIdx)
        {
            return false;
        }
        const JVal* pView = View(static_cast<size_t>(pViewIdx->mNum));
        if (!pView)
        {
            return false;
        }
        const int componentType = static_cast<int>(pAcc->Num("componentType"));
        if (componentType != 5126)
        {
            return false;
        }
        const int components = wantedComponents;
        const size_t count = static_cast<size_t>(pAcc->Num("count"));
        const size_t viewOffset = static_cast<size_t>(pView->Num("byteOffset"));
        const size_t accOffset = static_cast<size_t>(pAcc->Num("byteOffset"));
        const size_t stride = static_cast<size_t>(pView->Num("byteStride", components * 4.0));
        const size_t step = stride ? stride : components * 4;
        const size_t need = viewOffset + accOffset + (count ? (count - 1) * step + components * 4 : 0);
        if (need > mBinSize)
        {
            return false;
        }
        pOut->resize(count * components);
        for (size_t i = 0; i < count; i++)
        {
            const unsigned char* p = mpBin + viewOffset + accOffset + i * step;
            for (int c = 0; c < components; c++)
            {
                float f;
                memcpy(&f, p + c * 4, 4);
                (*pOut)[i * components + c] = f;
            }
        }
        return true;
    }

    // Indices as 32 bit; ushort and uint inputs, and the "no indices" case which means a plain range.
    // Four components per vertex, as floats: JOINTS_0 (byte/short, widened) and WEIGHTS_0 (float, or a normalised
    // byte/short divided by its component's maximum).
    bool ReadVec4(size_t accessorIdx, bool normalise, std::vector<float>* pOut) const
    {
        const JVal* pAcc = Acc(accessorIdx);
        if (!pAcc)
        {
            return false;
        }
        const JVal* pViewIdx = pAcc->Get("bufferView");
        if (!pViewIdx)
        {
            return false;
        }
        const JVal* pView = View(static_cast<size_t>(pViewIdx->mNum));
        if (!pView)
        {
            return false;
        }
        const int componentType = static_cast<int>(pAcc->Num("componentType"));
        const size_t count = static_cast<size_t>(pAcc->Num("count"));
        const size_t viewOffset = static_cast<size_t>(pView->Num("byteOffset"));
        const size_t accOffset = static_cast<size_t>(pAcc->Num("byteOffset"));
        const size_t width = componentType == 5126 ? 4 : (componentType == 5123 ? 2 : (componentType == 5121 ? 1 : 0));
        if (!width)
        {
            return false;
        }
        const size_t stride = static_cast<size_t>(pView->Num("byteStride", static_cast<double>(width * 4)));
        const unsigned char* pBase = mpBin + viewOffset + accOffset;
        if (viewOffset + accOffset + stride * (count ? count - 1 : 0) + width * 4 > mBinSize)
        {
            return false;
        }
        pOut->resize(count * 4);
        const float scale = (componentType == 5126 || !normalise)
                                ? 1.0f
                                : (componentType == 5123 ? 1.0f / 65535.0f : 1.0f / 255.0f);
        for (size_t i = 0; i < count; i++)
        {
            for (int c = 0; c < 4; c++)
            {
                const unsigned char* p = pBase + stride * i + width * c;
                float value = 0.0f;
                if (componentType == 5126)
                {
                    memcpy(&value, p, 4);
                }
                else if (componentType == 5123)
                {
                    unsigned short v = 0;
                    memcpy(&v, p, 2);
                    value = static_cast<float>(v);
                }
                else
                {
                    value = static_cast<float>(*p);
                }
                (*pOut)[i * 4 + c] = value * scale;
            }
        }
        return true;
    }

    bool ReadIndices(size_t accessorIdx, size_t vertexCount, std::vector<uint32_t>* pOut) const
    {
        const JVal* pAcc = Acc(accessorIdx);
        if (!pAcc)
        {
            pOut->resize(vertexCount);
            for (size_t i = 0; i < vertexCount; i++)
            {
                (*pOut)[i] = static_cast<uint32_t>(i);
            }
            return true;
        }
        const JVal* pViewIdx = pAcc->Get("bufferView");
        if (!pViewIdx)
        {
            return false;
        }
        const JVal* pView = View(static_cast<size_t>(pViewIdx->mNum));
        if (!pView)
        {
            return false;
        }
        const int componentType = static_cast<int>(pAcc->Num("componentType"));
        const size_t count = static_cast<size_t>(pAcc->Num("count"));
        const size_t viewOffset = static_cast<size_t>(pView->Num("byteOffset"));
        const size_t accOffset = static_cast<size_t>(pAcc->Num("byteOffset"));
        const size_t width = componentType == 5123 ? 2 : (componentType == 5125 ? 4 : 0);
        if (!width)
        {
            return false;
        }
        const int bytes = static_cast<int>(width);
        const size_t stride = static_cast<size_t>(pView->Num("byteStride", static_cast<double>(bytes)));
        const size_t step = stride ? stride : static_cast<size_t>(bytes);
        if (viewOffset + accOffset + (count ? (count - 1) * step + static_cast<size_t>(bytes) : 0) > mBinSize)
        {
            return false;
        }
        pOut->resize(count);
        for (size_t i = 0; i < count; i++)
        {
            const unsigned char* p = mpBin + viewOffset + accOffset + i * step;
            if (width == 2)
            {
                uint16_t v;
                memcpy(&v, p, 2);
                (*pOut)[i] = v;
            }
            else
            {
                uint32_t v;
                memcpy(&v, p, 4);
                (*pOut)[i] = v;
            }
        }
        return true;
    }
};


// The file name carries what the model is: "car_012.glb" is model 12's body, "ped_158.glb" is that pedestrian's.
void TagFromFileName(const char* pName, Model* pModel)
{
    pModel->mKind = 0; // a car unless the name says otherwise
    pModel->mNumber = -1;
    const char* pUnderscore = strrchr(pName, '_');
    if (!pUnderscore)
    {
        return;
    }
    pModel->mNumber = atoi(pUnderscore + 1);
    if (strncmp(pName, "ped_", 4) == 0)
    {
        pModel->mKind = 1;
    }
    else if (strncmp(pName, "obj_", 4) == 0)
    {
        // Authored in Blender, not generated: the number is the object slot the sprite hook asks for — obj_0 is the
        // phone booth (all four gang phones, see frame3d.cpp IsPhoneObject).
        pModel->mKind = 2;
    }
    else if (strncmp(pName, "tree_", 5) == 0)
    {
        // A tree: the number picks the species. The game has no tree object, so nothing in the level names one —
        // these stand wherever the 3D view plants them.
        pModel->mKind = 4;
    }
    else if (strncmp(pName, "bush_", 5) == 0)
    {
        // A shrub: the number picks the shape, and a bush object in the level wears it.
        pModel->mKind = 5;
    }
    else if (strncmp(pName, "wpn_", 4) == 0)
    {
        // A hand weapon: authored in the pedestrian rig's rest pose, hung off the right hand's joint by the 3D
        // view. The number is the game's weapon_type, one shape per type (weapons/wpn_0..10,
        // tools/models/blender/build_weapon.py).
        pModel->mKind = 6;
    }
}

// True when the mesh's UVs cover an area rather than a single point: a generated ped rig carries one shared UV, and
// sampling a sheet with it paints the whole body one texel.
bool HasSpreadUv(const Mesh& mesh)
{
    if (mesh.mUv.size() < 4)
    {
        return false;
    }
    const float u0 = mesh.mUv[0];
    const float v0 = mesh.mUv[1];
    for (size_t i = 2; i + 1 < mesh.mUv.size(); i += 2)
    {
        if (fabsf(mesh.mUv[i] - u0) > 1e-5f || fabsf(mesh.mUv[i + 1] - v0) > 1e-5f)
        {
            return true;
        }
    }
    return false;
}

void ComputeBounds(Mesh* pMesh)
{
    for (int i = 0; i < 3; i++)
    {
        pMesh->mMin[i] = 1e30f;
        pMesh->mMax[i] = -1e30f;
    }
    for (size_t i = 0; i + 2 < pMesh->mPos.size(); i += 3)
    {
        for (int c = 0; c < 3; c++)
        {
            const float v = pMesh->mPos[i + c];
            if (v < pMesh->mMin[c])
            {
                pMesh->mMin[c] = v;
            }
            if (v > pMesh->mMax[c])
            {
                pMesh->mMax[c] = v;
            }
        }
    }
    if (pMesh->mPos.empty())
    {
        for (int i = 0; i < 3; i++)
        {
            pMesh->mMin[i] = pMesh->mMax[i] = 0.0f;
        }
    }
}

// Every model the start up loaded, so Count() and the renderer's lookup are one place.
std::vector<Model> sModels;
} // namespace

unsigned int JointParts(const char* pName)
{
    using namespace JointPart;
    static const struct
    {
        const char* mWord;
        unsigned int mPart;
        bool mWhole;
    } kWords[] = {
        {".L", kJointLeft, false},                 {"1.", kJointFirst, false},                {"2.", kJointSecond, false},
        {"Hip", kJointHip, false},                 {"Thigh", kJointThigh, false},             {"Calf", kJointCalf, false},
        {"Foot", kJointFoot, false},               {"Toe", kJointToe, false},                 {"UpperArm", kJointUpperArm, false},
        {"Shoulder", kJointShoulder, false},       {"ForeArm", kJointForeArm, false},         {"Index", kJointIndex, false},
        {"Middle", kJointMiddle, false},           {"Ring", kJointRing, false},               {"Little", kJointLittle, false},
        {"Thumb", kJointThumb, false},             {"Hand", kJointHand, false},               {"Pelvis", kJointPelvis, false},
        {"Spine3", kJointSpine3, false},           {"Spine2", kJointSpine2, false},           {"Spine", kJointSpine, false},
        {"Chest", kJointChest, false},             {"Neck2", kJointNeck2, false},             {"Neck", kJointNeck, false},
        {"Head", kJointHead, false},               {"UpperArm.L", kJointLeftUpperArm, true},  {"UpperArm.R", kJointRightUpperArm, true},
        {"ForeArm.L", kJointLeftForeArm, true},    {"ForeArm.R", kJointRightForeArm, true},   {"Hand.L", kJointLeftHand, true},
        {"Hand.R", kJointRightHand, true},
    };
    unsigned int parts = 0;
    for (const auto& word : kWords)
    {
        if (word.mWhole ? strcmp(pName, word.mWord) == 0 : strstr(pName, word.mWord) != nullptr)
        {
            parts |= word.mPart;
        }
    }
    return parts;
}

static void ReadSkin(const Gltf* pGltf, Model* pModel);
static void ReadCockpit(const Gltf* pGltf, Model* pModel);

// SDL's IO, not stdio: on Android the models live inside the APK's assets, which only the asset manager (behind
// SDL_IOFromFile) can open; on the desktop the same call reads a plain file.
bool ReadFileBytes(const char* path, std::vector<unsigned char>* pOut, const char** ppError, size_t minSize)
{
    // A "pak:" path is a file of the asset pack (asset_pack.hpp).
    SDL_IOStream* pIo = PortAssetPack::OpenIO(path);
    if (!pIo)
    {
        *ppError = "cannot open";
        return false;
    }
    const Sint64 size = SDL_GetIOSize(pIo);
    if (size < 0 || static_cast<size_t>(size) < minSize)
    {
        SDL_CloseIO(pIo);
        *ppError = size < 0 ? "cannot size" : "too small";
        return false;
    }
    pOut->resize(static_cast<size_t>(size));
    const size_t got = SDL_ReadIO(pIo, pOut->data(), pOut->size());
    SDL_CloseIO(pIo);
    if (got != pOut->size())
    {
        *ppError = "short read";
        return false;
    }
    return true;
}

bool ReadWholeFile(const char* path, std::vector<unsigned char>* pOut, const char** ppError)
{
    return ReadFileBytes(path, pOut, ppError, 20);
}

bool Load(const char* path, Model* pModel)
{
    pModel->mMeshes.clear();
    pModel->mMaterials.clear();
    pModel->mError.clear();
    pModel->mHasLampFront = false;
    pModel->mLampFront[0] = pModel->mLampFront[1] = pModel->mLampFront[2] = 0.0f;
    pModel->mHasLampRear = false;
    pModel->mLampFrontSide = pModel->mLampRearSide = 0.0f;
    pModel->mLampRear[0] = pModel->mLampRear[1] = pModel->mLampRear[2] = 0.0f;
    pModel->mFrontZ = 0.0f;
    pModel->mBackZ = 0.0f;

    // A file of the pack is read where it lies (its bytes stay for the run), any other one into memory.
    std::vector<unsigned char> loose;
    const unsigned char* file = nullptr;
    size_t fileSize = 0;
    const char* pReadError = "cannot open";
    if (PortAssetPack::IsPackPath(path) && PortAssetPack::Find(path, &file, &fileSize))
    {
        pReadError = "too small";
    }
    else if (ReadWholeFile(path, &loose, &pReadError))
    {
        file = loose.data();
        fileSize = loose.size();
    }
    if (!file || fileSize < 20)
    {
        pModel->mError = pReadError;
        return false;
    }

    if (memcmp(file, "glTF", 4) != 0)
    {
        pModel->mError = "not a glb";
        return false;
    }

    const unsigned char* pJson = nullptr;
    size_t jsonSize = 0;
    const unsigned char* pBin = nullptr;
    size_t binSize = 0;
    size_t offset = 12;
    while (offset + 8 <= fileSize)
    {
        uint32_t chunkLen;
        uint32_t chunkType;
        memcpy(&chunkLen, &file[offset], 4);
        memcpy(&chunkType, &file[offset + 4], 4);
        offset += 8;
        if (offset + chunkLen > fileSize)
        {
            break;
        }
        if (chunkType == 0x4E4F534A) // 'JSON'
        {
            pJson = &file[offset];
            jsonSize = chunkLen;
        }
        else if (chunkType == 0x004E4942) // 'BIN\0'
        {
            pBin = &file[offset];
            binSize = chunkLen;
        }
        offset += chunkLen;
    }
    if (!pJson || !pBin)
    {
        pModel->mError = "no json or bin chunk";
        return false;
    }

    JVal root;
    {
        JParser parser(reinterpret_cast<const char*>(pJson), reinterpret_cast<const char*>(pJson) + jsonSize);
        if (!parser.Parse(&root))
        {
            pModel->mError = "bad json";
            return false;
        }
    }

    Gltf gltf;
    gltf.mpBin = pBin;
    gltf.mBinSize = binSize;
    gltf.pRoot = &root;

    if (const JVal* pMaterials = root.Get("materials"))
    {
        for (size_t i = 0; i < pMaterials->mArr.size(); i++)
        {
            const JVal& m = pMaterials->mArr[i];
            Material mat;
            const JVal* pName = m.Get("name");
            snprintf(mat.mName, sizeof(mat.mName), "%s", pName && pName->mType == JVal::STR ? pName->mStr.c_str() : "unnamed");
            mat.mBaseColor[0] = mat.mBaseColor[1] = mat.mBaseColor[2] = mat.mBaseColor[3] = 1.0f;
            mat.mAtlasCell = -1;
            mat.mHinge = 0;
            mat.mLift = 0;
            mat.mHingeX = 0.0f;
            mat.mSlide = 0;
            mat.mSlideCells = 0.0f;
            mat.mRamp = 0;
            mat.mFold = 0.0f;
            mat.mBurnt = 0;
            mat.mEnclosed = 0;
            mat.mSwing = 0.0f;
            if (const JVal* pExtras = m.Get("extras"))
            {
                if (const JVal* pHinge = pExtras->Get("hinge"))
                {
                    if (pHinge->mType == JVal::STR && pHinge->mStr == "rear")
                    {
                        mat.mHinge = 1;
                    }
                }
                if (const JVal* pSwing = pExtras->Get("swing"))
                {
                    if (pSwing->mType == JVal::STR && pSwing->mStr == "up")
                    {
                        mat.mLift = 1;
                    }
                }
                if (const JVal* pHingeX = pExtras->Get("hinge_x"))
                {
                    if (pHingeX->mType == JVal::NUM)
                    {
                        mat.mHingeX = static_cast<float>(pHingeX->mNum);
                    }
                }
                if (const JVal* pMotion = pExtras->Get("motion"))
                {
                    if (pMotion->mType == JVal::STR && pMotion->mStr == "slide")
                    {
                        mat.mSlide = 1;
                    }
                    else if (pMotion->mType == JVal::STR && pMotion->mStr == "ramp")
                    {
                        mat.mRamp = 1;
                    }
                }
                if (pExtras->Get("enclosed"))
                {
                    mat.mEnclosed = 1;
                }
                if (pExtras->Get("burnt"))
                {
                    mat.mBurnt = 1;
                }
                if (const JVal* pFold = pExtras->Get("fold"))
                {
                    if (pFold->mType == JVal::NUM)
                    {
                        mat.mFold = static_cast<float>(pFold->mNum);
                    }
                }
                if (const JVal* pSlide = pExtras->Get("slide"))
                {
                    if (pSlide->mType == JVal::NUM)
                    {
                        mat.mSlideCells = static_cast<float>(pSlide->mNum);
                    }
                }
                if (const JVal* pLacquer = pExtras->Get("lacquer"))
                {
                    // reG2-3D (carsmith lacquer): three numbers are a fixed colour, an even count the sample points.
                    for (const JVal& colour : pLacquer->mArr)
                    {
                        LacquerColour lacquer = {std::vector<float>(), {0.5f, 0.5f, 0.5f}};
                        if (colour.mArr.size() == 3)
                        {
                            for (int c = 0; c < 3; c++)
                            {
                                lacquer.mFixed[c] = static_cast<float>(colour.mArr[static_cast<size_t>(c)].mNum);
                            }
                        }
                        else
                        {
                            for (const JVal& number : colour.mArr)
                            {
                                lacquer.mPoints.push_back(static_cast<float>(number.mNum));
                            }
                        }
                        pModel->mLacquer.push_back(lacquer);
                    }
                }
                if (const JVal* pAngle = pExtras->Get("angle"))
                {
                    if (pAngle->mType == JVal::NUM)
                    {
                        mat.mSwing = static_cast<float>(pAngle->mNum * 3.14159265358979 / 180.0);
                    }
                }
            }
            if (const JVal* pPbr = m.Get("pbrMetallicRoughness"))
            {
                if (const JVal* pFactor = pPbr->Get("baseColorFactor"))
                {
                    for (size_t c = 0; c < 4 && c < pFactor->mArr.size(); c++)
                    {
                        mat.mBaseColor[c] = static_cast<float>(pFactor->mArr[c].mNum);
                    }
                }
            }
            pModel->mMaterials.push_back(mat);
        }
    }

    const JVal* pMeshes = root.Get("meshes");
    if (!pMeshes)
    {
        pModel->mError = "no meshes";
        return false;
    }
    for (size_t mi = 0; mi < pMeshes->mArr.size(); mi++)
    {
        const JVal* pPrims = pMeshes->mArr[mi].Get("primitives");
        if (!pPrims)
        {
            continue;
        }
        for (size_t pi = 0; pi < pPrims->mArr.size(); pi++)
        {
            const JVal& prim = pPrims->mArr[pi];
            const JVal* pAttrs = prim.Get("attributes");
            if (!pAttrs)
            {
                continue;
            }
            const JVal* pPos = pAttrs->Get("POSITION");
            if (!pPos)
            {
                continue;
            }
            Mesh mesh;
            if (!gltf.ReadFloats(static_cast<size_t>(pPos->mNum), 3, &mesh.mPos))
            {
                continue;
            }
            if (const JVal* pNrm = pAttrs->Get("NORMAL"))
            {
                gltf.ReadFloats(static_cast<size_t>(pNrm->mNum), 3, &mesh.mNrm);
                // The shade baked into a pedestrian's vertices (build_ped.py) travels as the length of the normal: every
                // vertex layout and shader input stays as it is, and the lighting normalises the direction anyway.
                std::vector<float> shade;
                const JVal* pShade = pAttrs->Get("COLOR_0");
                if (pShade && gltf.ReadVec4(static_cast<size_t>(pShade->mNum), true, &shade) &&
                    shade.size() / 4 == mesh.mNrm.size() / 3)
                {
                    for (size_t v = 0; v < mesh.mNrm.size(); v++)
                    {
                        mesh.mNrm[v] *= shade[v / 3 * 4];
                    }
                }
            }
            if (const JVal* pUv = pAttrs->Get("TEXCOORD_0"))
            {
                gltf.ReadFloats(static_cast<size_t>(pUv->mNum), 2, &mesh.mUv);
            }
            const JVal* pIdx = prim.Get("indices");
            if (!gltf.ReadIndices(pIdx ? static_cast<size_t>(pIdx->mNum) : 0, mesh.mPos.size() / 3, &mesh.mIdx))
            {
                continue;
            }
            // The coarse triangle list over the same vertices (tools/models/pedslim.py).
            if (const JVal* pPrimExtras = prim.Get("extras"))
            {
                const JVal* pFar = pPrimExtras->Get("far");
                if (pFar && !gltf.ReadIndices(static_cast<size_t>(pFar->mNum), mesh.mPos.size() / 3, &mesh.mFarIdx))
                {
                    mesh.mFarIdx.clear();
                }
            }
            if (const JVal* pJoints = pAttrs->Get("JOINTS_0"))
            {
                std::vector<float> joints;
                std::vector<float> weights;
                if (gltf.ReadVec4(static_cast<size_t>(pJoints->mNum), false, &joints))
                {
                    mesh.mJoints.resize(joints.size());
                    for (size_t v = 0; v < joints.size(); v++)
                    {
                        mesh.mJoints[v] = static_cast<int>(joints[v] + 0.5f);
                    }
                    if (const JVal* pWeights = pAttrs->Get("WEIGHTS_0"))
                    {
                        if (gltf.ReadVec4(static_cast<size_t>(pWeights->mNum), true, &weights))
                        {
                            mesh.mWeights = std::move(weights);
                        }
                    }
                }
            }
            const JVal* pMat = prim.Get("material");
            mesh.mMaterial = pMat ? static_cast<int>(pMat->mNum) : -1;
            ComputeBounds(&mesh);
            if (HasSpreadUv(mesh))
            {
                pModel->mHasUv = true;
            }
            pModel->mMeshes.push_back(std::move(mesh));
        }
    }
    if (pModel->mMeshes.empty())
    {
        pModel->mError = "no drawable primitives";
        return false;
    }
    static const bool sOrder = [] { const char* p = getenv("REG2_3D_MESHORDER"); return !(p && *p == '0'); }();
    for (Mesh& mesh : pModel->mMeshes)
    {
        // (glass is blended: its panes keep the order the file draws them in)
        const bool glass = mesh.mMaterial >= 0 && static_cast<size_t>(mesh.mMaterial) < pModel->mMaterials.size() &&
                           strstr(pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName, "glass");
        if (sOrder && !glass)
        {
            PortMeshOrder::ForVertexCache(mesh.mIdx, mesh.mPos.size() / 3);
            PortMeshOrder::ForVertexCache(mesh.mFarIdx, mesh.mPos.size() / 3);
        }
    }
    ReadSkin(&gltf, pModel);
    ReadCockpit(&gltf, pModel);
    // Turn 864: the lamp lenses the 3D view anchors a car's light and its light shaft at. The material names are the
    // builder's (`car_lamp`, `car_lamp_rear`, `car_roofsign`): the front lamp is the one named "lamp" that is
    // neither the tail lamp nor a roof sign (the same rule CarSlot in models3d_draw.cpp paints by), the tail lamp
    // the one named "lamp_rear". Turn 869: the `car_lamp` material carries more than the headlamps (a police car's
    // roof light bar, the rear marker lamps), so the lens is the band within kLampBand cells of the front-most /
    // rear-most lamp vertex — averaging the whole mesh put the anchor inside the body (a long car's front lamp came
    // out 0.44 cells behind its bumper), and the light placed there shaded the road with the car's own nose.
    {
        constexpr float kLampBand = 0.12f;
        struct LampSet
        {
            std::vector<float> mPts; // x, y, z triples
            float mExtreme = 0.0f;   // min z for the front set, max z for the rear
            bool mHasExtreme = false;
        };
        LampSet front, rear;
        float minZ = 0.0f, maxZ = 0.0f;
        bool any = false;
        for (const Mesh& mesh : pModel->mMeshes)
        {
            for (size_t v = 0; v + 2 < mesh.mPos.size(); v += 3)
            {
                const float z = mesh.mPos[v + 2];
                if (!any || z < minZ)
                {
                    minZ = z;
                }
                if (!any || z > maxZ)
                {
                    maxZ = z;
                }
                any = true;
            }
            if (mesh.mMaterial < 0 || static_cast<size_t>(mesh.mMaterial) >= pModel->mMaterials.size())
            {
                continue;
            }
            const char* pName = pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName;
            if (!pName || !strstr(pName, "lamp"))
            {
                continue;
            }
            const bool isRear = strstr(pName, "lamp_rear") != nullptr;
            if (!isRear && strstr(pName, "roofsign"))
            {
                continue;
            }
            LampSet& set = isRear ? rear : front;
            for (size_t v = 0; v + 2 < mesh.mPos.size(); v += 3)
            {
                const float z = mesh.mPos[v + 2];
                set.mPts.push_back(mesh.mPos[v]);
                set.mPts.push_back(mesh.mPos[v + 1]);
                set.mPts.push_back(z);
                if (!set.mHasExtreme || (isRear ? z > set.mExtreme : z < set.mExtreme))
                {
                    set.mExtreme = z;
                    set.mHasExtreme = true;
                }
            }
        }
        const auto centroid = [](const LampSet& set, float out[3], float* pSide) {
            float sum[3] = {0.0f, 0.0f, 0.0f};
            float side = 0.0f;
            size_t count = 0;
            for (size_t v = 0; v + 2 < set.mPts.size(); v += 3)
            {
                const float z = set.mPts[v + 2];
                const float d = z - set.mExtreme;
                if (d > kLampBand || d < -kLampBand)
                {
                    continue;
                }
                sum[0] += set.mPts[v];
                side += fabsf(set.mPts[v]);
                sum[1] += set.mPts[v + 1];
                sum[2] += z;
                count++;
            }
            if (count == 0)
            {
                return false;
            }
            for (int c = 0; c < 3; c++)
            {
                out[c] = sum[c] / static_cast<float>(count);
            }
            *pSide = side / static_cast<float>(count);
            return true;
        };
        pModel->mHasLampFront = centroid(front, pModel->mLampFront, &pModel->mLampFrontSide);
        pModel->mHasLampRear = centroid(rear, pModel->mLampRear, &pModel->mLampRearSide);
        pModel->mFrontZ = minZ;
        pModel->mBackZ = maxZ;
    }
    return true;
}


// ---- skinning: the node tree the joints live in, and the matrices that bind the mesh to it ----

// A 4x4 column-major matrix, as glTF stores them.
static void Identity(float m[16])
{
    for (int i = 0; i < 16; i++)
    {
        m[i] = 0.0f;
    }
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static void Multiply(const float a[16], const float b[16], float out[16])
{
    // out = a * b, column-major: out[col*4 + row]
    float r[16];
    for (int col = 0; col < 4; col++)
    {
        for (int row = 0; row < 4; row++)
        {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++)
            {
                sum += a[k * 4 + row] * b[col * 4 + k];
            }
            r[col * 4 + row] = sum;
        }
    }
    memcpy(out, r, sizeof(r));
}

// Translation, rotation (quaternion xyzw) and scale of one node.
static void NodeTransform(const JVal& node, float out[16])
{
    float m[16];
    Identity(m);
    if (const JVal* pScale = node.Get("scale"))
    {
        for (size_t i = 0; i < 3 && i < pScale->mArr.size(); i++)
        {
            m[i * 4 + i] = static_cast<float>(pScale->mArr[i].mNum);
        }
    }
    if (const JVal* pRot = node.Get("rotation"); pRot && pRot->mArr.size() >= 4)
    {
        const float x = static_cast<float>(pRot->mArr[0].mNum);
        const float y = static_cast<float>(pRot->mArr[1].mNum);
        const float z = static_cast<float>(pRot->mArr[2].mNum);
        const float w = static_cast<float>(pRot->mArr[3].mNum);
        float r[16];
        Identity(r);
        r[0] = 1.0f - 2.0f * (y * y + z * z);
        r[4] = 2.0f * (x * y - z * w);
        r[8] = 2.0f * (x * z + y * w);
        r[1] = 2.0f * (x * y + z * w);
        r[5] = 1.0f - 2.0f * (x * x + z * z);
        r[9] = 2.0f * (y * z - x * w);
        r[2] = 2.0f * (x * z - y * w);
        r[6] = 2.0f * (y * z + x * w);
        r[10] = 1.0f - 2.0f * (x * x + y * y);
        float scaled[16];
        Multiply(m, r, scaled);
        memcpy(m, scaled, sizeof(m));
    }
    if (const JVal* pTrans = node.Get("translation"))
    {
        for (size_t i = 0; i < 3 && i < pTrans->mArr.size(); i++)
        {
            m[12 + i] += static_cast<float>(pTrans->mArr[i].mNum);
        }
    }
    memcpy(out, m, sizeof(m));
}

// The seats and the steering wheel of a car (Model::mSeats).
static void ReadCockpit(const Gltf* pGltf, Model* pModel)
{
    pModel->mSeats.clear();
    pModel->mHasEye = false;
    pModel->mGunRoom = false;
    pModel->mBrakeTurn = 0.0f;
    pModel->mDialTurn = 0.0f;
    const JVal* pNodes = pGltf->pRoot->Get("nodes");
    const auto point = [](const JVal* p, float out[3])
    {
        if (!p || p->mArr.size() < 3)
        {
            return false;
        }
        for (size_t i = 0; i < 3; i++)
        {
            out[i] = static_cast<float>(p->mArr[i].mNum);
        }
        return true;
    };
    for (size_t n = 0; pNodes && n < pNodes->mArr.size(); n++)
    {
        const JVal* pExtras = pNodes->mArr[n].Get("extras");
        if (const JVal* pPlan = pExtras ? pExtras->Get("plan") : nullptr;
            pPlan && pPlan->mType == JVal::ARR && pPlan->mArr.size() >= 2 && pPlan->mArr[0].mType == JVal::NUM &&
            pPlan->mArr[1].mType == JVal::NUM)
        {
            pModel->mPlan[0] = static_cast<float>(pPlan->mArr[0].mNum);
            pModel->mPlan[1] = static_cast<float>(pPlan->mArr[1].mNum);
        }
        const JVal* pCockpit = pExtras ? pExtras->Get("cockpit") : nullptr;
        const JVal* pSeats = pCockpit ? pCockpit->Get("seats") : nullptr;
        if (!pSeats || !point(pCockpit->Get("wheel"), pModel->mSteeringWheel))
        {
            continue;
        }
        if (!point(pCockpit->Get("wheel_axis"), pModel->mSteeringAxis))
        {
            pModel->mSteeringAxis[0] = 0.0f;
            pModel->mSteeringAxis[1] = 0.4983f;
            pModel->mSteeringAxis[2] = 0.8670f;
        }
        const JVal* pRadius = pCockpit->Get("wheel_r");
        pModel->mSteeringRadius = pRadius ? static_cast<float>(pRadius->mNum) : 0.044f;
        pModel->mHasEye = point(pCockpit->Get("eye"), pModel->mEye);
        const JVal *pFire = pCockpit->Get("fire"), *pFireTurn = pCockpit->Get("fire_turn"), *pShells = pCockpit->Get("shells");
        float pivot[3];
        if (pFire && pFireTurn && pShells && pFire->mArr.size() >= 2 && pShells->mArr.size() >= 2 && point(&pFire->mArr[0], pModel->mFirePin) &&
            point(&pFire->mArr[1], pModel->mFireGrip) && point(&pShells->mArr[0], pModel->mShells[0]) && point(&pShells->mArr[1], pModel->mShells[1]) &&
            point(pCockpit->Get("gun"), pModel->mBreech) && point(pCockpit->Get("turret"), pivot))
        {
            pModel->mGunRoom = true;
            pModel->mFireTurn = static_cast<float>(pFireTurn->mNum);
            pModel->mRoomPivot[0] = pivot[0];
            pModel->mRoomPivot[1] = pivot[2];
        }
        const JVal* pBrake = pCockpit->Get("brake");
        const JVal* pBrakeTurn = pCockpit->Get("brake_turn");
        if (pBrake && pBrakeTurn && pBrake->mArr.size() >= 2 && point(&pBrake->mArr[0], pModel->mBrakePin) &&
            point(&pBrake->mArr[1], pModel->mBrakeGrip))
        {
            pModel->mBrakeTurn = static_cast<float>(pBrakeTurn->mNum);
        }
        const JVal* pDials = pCockpit->Get("dials");
        const JVal* pDialTurn = pCockpit->Get("dial_turn");
        if (pDials && pDialTurn && pDials->mArr.size() >= 2 && point(&pDials->mArr[0], pModel->mDials[0]) &&
            point(&pDials->mArr[1], pModel->mDials[1]) && point(pCockpit->Get("dial_axis"), pModel->mDialAxis))
        {
            pModel->mDialTurn = static_cast<float>(pDialTurn->mNum);
        }
        for (const JVal& seat : pSeats->mArr)
        {
            std::array<float, 3> at;
            if (point(&seat, at.data()))
            {
                pModel->mSeats.push_back(at);
            }
        }
        return;
    }
}

// Fills the model's joints from the file's first skin, and each joint's rest transform from the node tree.
static void ReadSkin(const Gltf* pGltf, Model* pModel)
{
    const JVal* pSkins = pGltf->pRoot->Get("skins");
    const JVal* pNodes = pGltf->pRoot->Get("nodes");
    if (!pSkins || pSkins->mArr.empty() || !pNodes)
    {
        return;
    }
    const JVal& skin = pSkins->mArr[0];
    const JVal* pJoints = skin.Get("joints");
    if (!pJoints)
    {
        return;
    }
    // Which node is whose parent, for the pose walk.
    std::vector<int> parent(pNodes->mArr.size(), -1);
    for (size_t i = 0; i < pNodes->mArr.size(); i++)
    {
        if (const JVal* pChildren = pNodes->mArr[i].Get("children"))
        {
            for (size_t c = 0; c < pChildren->mArr.size(); c++)
            {
                const int child = static_cast<int>(pChildren->mArr[c].mNum);
                if (child >= 0 && static_cast<size_t>(child) < parent.size())
                {
                    parent[child] = static_cast<int>(i);
                }
            }
        }
    }
    std::vector<float> inverseBind;
    if (const JVal* pIbm = skin.Get("inverseBindMatrices"))
    {
        pGltf->ReadFloats(static_cast<size_t>(pIbm->mNum), 16, &inverseBind);
    }

    // A joint's parent is the nearest joint above it: intermediate nodes are folded into the rest transform.
    std::map<int, int> jointOfNode;
    for (size_t j = 0; j < pJoints->mArr.size(); j++)
    {
        jointOfNode[static_cast<int>(pJoints->mArr[j].mNum)] = static_cast<int>(j);
    }
    for (size_t j = 0; j < pJoints->mArr.size(); j++)
    {
        const int nodeIndex = static_cast<int>(pJoints->mArr[j].mNum);
        Joint joint;
        memset(&joint, 0, sizeof(joint));
        joint.mParent = -1;
        const JVal& node = pNodes->mArr[static_cast<size_t>(nodeIndex)];
        const JVal* pName = node.Get("name");
        snprintf(joint.mName, sizeof(joint.mName), "%s", pName && pName->mType == JVal::STR ? pName->mStr.c_str() : "");
        // Walk up until another joint is met; every node on the way contributes its transform.
        float rest[16];
        Identity(rest);
        int walker = nodeIndex;
        int guard = 0;
        while (walker >= 0 && guard++ < 64)
        {
            float local[16];
            NodeTransform(pNodes->mArr[static_cast<size_t>(walker)], local);
            float combined[16];
            Multiply(local, rest, combined);
            memcpy(rest, combined, sizeof(rest));
            const int above = parent[static_cast<size_t>(walker)];
            const std::map<int, int>::iterator found = jointOfNode.find(above);
            if (above < 0)
            {
                break;
            }
            if (found != jointOfNode.end())
            {
                joint.mParent = found->second;
                break;
            }
            walker = above;
        }
        memcpy(joint.mRest, rest, sizeof(rest));
        if (inverseBind.size() >= (j + 1) * 16)
        {
            memcpy(joint.mInverseBind, &inverseBind[j * 16], 16 * sizeof(float));
        }
        else
        {
            Identity(joint.mInverseBind);
        }
        joint.mPart = JointParts(joint.mName);
        pModel->mJoints.push_back(joint);
    }
}

// Every "*.glb" under the models folder (the categories live in subdirectories), as paths relative to it, sorted so
// the model index is stable between runs.
// The model list written beside the models at build time ("cars/car_000.glb" per line): the only listing an APK's
// assets can have, since there is no directory to walk inside the package. Also the fallback anywhere the folder
// cannot be listed.
static int ReadGlbIndex(const char* modelsDir, std::vector<std::string>* pOut, int maxNames)
{
    char path[1200];
    snprintf(path, sizeof(path), "%s/index.txt", modelsDir);
    std::vector<unsigned char> text;
    const char* pError = nullptr;
    if (!ReadFileBytes(path, &text, &pError, 8))
    {
        return 0;
    }
    int count = 0;
    size_t start = 0;
    while (start < text.size() && count < maxNames)
    {
        size_t end = start;
        while (end < text.size() && text[end] != '\n')
        {
            end++;
        }
        size_t len = end - start;
        while (len > 0 && (text[start + len - 1] == '\r' || text[start + len - 1] == ' '))
        {
            len--;
        }
        if (len > 4 && text[start + len - 4] == '.' && text[start + len - 3] == 'g' &&
            text[start + len - 2] == 'l' && text[start + len - 1] == 'b')
        {
            pOut->push_back(std::string(reinterpret_cast<const char*>(&text[start]), len));
            count++;
        }
        start = end + 1;
    }
    return count;
}

static int ListGlb(const char* modelsDir, std::vector<std::string>* pOut, int maxNames)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    // REG2_3D_MODELINDEX=1 exercises the package path (the index instead of a folder walk) on the desktop, which is
    // how the Android asset layout is tested without a device.
    static const bool sForceIndex = getenv("REG2_3D_MODELINDEX") != nullptr;
    if (PortAssetPack::IsPackPath(modelsDir))
    {
        // The pack's table is the listing.
        std::vector<std::string> inPack;
        PortAssetPack::List(modelsDir, &inPack);
        int count = 0;
        for (const std::string& name : inPack)
        {
            if (count < maxNames && name.size() > 4 && name.compare(name.size() - 4, 4, ".glb") == 0)
            {
                pOut->push_back(name);
                count++;
            }
        }
        return count;
    }
    const fs::path root(modelsDir);
    if (sForceIndex || !fs::is_directory(root, ec))
    {
        return ReadGlbIndex(modelsDir, pOut, maxNames);
    }
    std::vector<std::string> found;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec))
    {
        if (ec)
        {
            ec.clear();
            continue;
        }
        std::error_code fileError;
        if (!it->is_regular_file(fileError) || fileError)
        {
            continue;
        }
        if (it->path().extension() == ".glb")
        {
            const fs::path relative = fs::relative(it->path(), root, fileError);
            if (!fileError)
            {
                found.push_back(relative.generic_string());
            }
        }
    }
    if (found.empty())
    {
        return ReadGlbIndex(modelsDir, pOut, maxNames);
    }
    std::sort(found.begin(), found.end());
    int count = 0;
    for (const std::string& name : found)
    {
        if (count >= maxNames)
        {
            break;
        }
        pOut->push_back(name);
        count++;
    }
    return count;
}

int LoadAll(const char* addonsModelsDir, std::vector<Model>* pModels, int* pFailed)
{
    if (pFailed)
    {
        *pFailed = 0;
    }
    if (!addonsModelsDir || !pModels)
    {
        return 0;
    }

    std::vector<std::string> names;
    const int count = ListGlb(addonsModelsDir, &names, 512);
    // A file is a job of its own: the cores share them out, and the models keep the order of the names.
    std::vector<Model> models(static_cast<size_t>(count));
    std::vector<unsigned char> sound(static_cast<size_t>(count), 0);
    std::atomic<int> next{0};
    const auto work = [&] {
        for (int i = next++; i < count; i = next++)
        {
            char path[1200];
            snprintf(path, sizeof(path), "%s/%s", addonsModelsDir, names[i].c_str());
            Model& model = models[static_cast<size_t>(i)];
            if (Load(path, &model))
            {
                const std::string fileName = std::filesystem::path(names[i]).filename().string();
                TagFromFileName(fileName.c_str(), &model);
                sound[static_cast<size_t>(i)] = 1;
            }
        }
    };
    const char* pThreads = getenv("REG2_3D_LOADTHREADS");
    const int wanted = pThreads && *pThreads ? atoi(pThreads) : std::min(SDL_GetNumLogicalCPUCores(), 8);
    std::vector<std::thread> helpers;
    for (int t = 1; t < std::min(wanted, count); t++)
    {
        helpers.emplace_back(work);
    }
    work();
    for (std::thread& helper : helpers)
    {
        helper.join();
    }
    int loaded = 0;
    pModels->reserve(pModels->size() + models.size());
    for (size_t i = 0; i < models.size(); i++)
    {
        if (sound[i])
        {
            pModels->push_back(std::move(models[i]));
            loaded++;
        }
        else if (pFailed)
        {
            (*pFailed)++;
        }
    }
    return loaded;
}

void LoadAtStartup(const char* dataFolder)
{
    sModels.clear();
    if (!dataFolder)
    {
        return;
    }

    // Either "<game>/addons/models" or "<game>/data/../addons/models": the caller passes the game folder,
    // but a data folder is what half the port hands around, so both are tried. The folder's own two come first: what
    // lies beside it may belong to another copy of the game.
    char candidate[1024];
    const char* tries[4];
    int n = 0;
    snprintf(candidate, sizeof(candidate), "%s/addons/models", dataFolder);
    tries[n++] = candidate;
    static char second[1024];
    snprintf(second, sizeof(second), "%s/assets/models", dataFolder);
    tries[n++] = second;
    static char third[1024];
    snprintf(third, sizeof(third), "%s/../addons/models", dataFolder);
    tries[n++] = third;
    static char fourth[1024];
    snprintf(fourth, sizeof(fourth), "%s/../assets/models", dataFolder);
    tries[n++] = fourth;

    int failed = 0;
    int loaded = 0;
    for (int i = 0; i < n && !loaded; i++)
    {
        loaded = LoadAll(tries[i], &sModels, &failed);
        if (loaded)
        {
            // "<addons>/models" with the last part dropped: the sheets live in "<addons>/atlases".
            snprintf(sAddonsDir, sizeof(sAddonsDir), "%s", tries[i]);
            char* pSlash = strrchr(sAddonsDir, '/');
            if (pSlash)
            {
                *pSlash = 0;
            }
        }
    }

    if (!loaded)
    {
        fprintf(stderr, "[models3d] no .glb under addons/models or assets/models: the game keeps its sprites\n");
        return;
    }

    long long tris = Triangles();
    fprintf(stderr, "[models3d] %d models, %lld triangles, %d failed\n", loaded, tris, failed);
}

int LoadFromPack()
{
    sModels.clear();
    if (!PortAssetPack::Available())
    {
        return 0;
    }
    char models[64];
    snprintf(models, sizeof(models), "%s/models", PortAssetPack::kRoot);
    int failed = 0;
    const int loaded = LoadAll(models, &sModels, &failed);
    if (loaded)
    {
        // The sheets are read from "<addons>/atlases": "pak:/atlases".
        snprintf(sAddonsDir, sizeof(sAddonsDir), "%s", PortAssetPack::kRoot);
        fprintf(stderr, "[models3d] %d models, %lld triangles, %d failed, from %s\n", loaded, Triangles(), failed,
                PortAssetPack::Path());
    }
    return loaded;
}

int SearchAndLoad(const char* root, int maxDepth)
{
    namespace fs = std::filesystem;
    if (!root)
    {
        return 0;
    }
#if defined(__ANDROID__)
    // The package's assets are not a folder on disk: SDL's IO reads them straight from the APK, so the place the
    // APK keeps them is probed directly and the walk below stays as it is. SDL_IOFromFile hands a relative path to
    // AAssetManager_open, which takes it relative to the APK's assets/ folder — the package keeps ours one level
    // deeper (APK: assets/assets/models), so the asset path is "assets/models". LoadAtStartup(".") builds
    // "./assets/models" and SDL drops the leading "./"; the old "assets" root asked the manager for
    // "assets/assets/models", which does not exist in the package.
    LoadAtStartup(".");
    if (Count() > 0)
    {
        return Count();
    }
#endif
    std::error_code ec;
    const fs::path start(root);
    if (!fs::is_directory(start, ec))
    {
        return 0;
    }
    // Breadth first, so a shallow hit wins: the game folder's own addons before some copy buried three levels down.
    std::vector<std::pair<fs::path, int> > queue;
    queue.emplace_back(start, 0);
    int visited = 0;
    for (size_t head = 0; head < queue.size() && visited < 2000; head++)
    {
        const fs::path dir = queue[head].first;
        const int depth = queue[head].second;
        visited++;
        std::error_code nameError;
        const std::string folder = dir.filename().string();
        if ((folder == "addons" || folder == "assets") && fs::is_directory(dir / "models", nameError))
        {
            // LoadAtStartup takes the folder that holds "addons" or the runtime "assets".
            LoadAtStartup(dir.parent_path().string().c_str());
            if (Count() > 0)
            {
                return Count();
            }
        }
        if (depth >= maxDepth)
        {
            continue;
        }
        for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, nameError), end;
             it != end; it.increment(nameError))
        {
            if (nameError)
            {
                nameError.clear();
                break;
            }
            std::error_code typeError;
            if (fs::is_directory(it->path(), typeError))
            {
                queue.emplace_back(it->path(), depth + 1);
            }
        }
    }
    return 0;
}

const char* AddonsDirectory()
{
    return sAddonsDir[0] ? sAddonsDir : nullptr;
}

const Model* Get(int index)
{
    if (index < 0 || static_cast<size_t>(index) >= sModels.size())
    {
        return nullptr;
    }
    return &sModels[static_cast<size_t>(index)];
}

static int Find(int kind, int number)
{
    for (size_t i = 0; i < sModels.size(); i++)
    {
        if (sModels[i].mKind == kind && sModels[i].mNumber == number)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int FindCar(int carModel)
{
    return Find(0, carModel);
}

int FindPed(int graphicType)
{
    return Find(1, graphicType);
}

int FindTree(int variant)
{
    return Find(4, variant);
}

int FindBush(int variant)
{
    return Find(5, variant);
}

int FindObject(int spriteIndex)
{
    return Find(2, spriteIndex);
}

int FindWeapon(int variant)
{
    return Find(6, variant);
}

int FindPedByOrdinal(int ordinal)
{
    int seen = 0;
    for (size_t i = 0; i < sModels.size(); i++)
    {
        if (sModels[i].mKind == 1)
        {
            if (seen == ordinal)
            {
                return static_cast<int>(i);
            }
            seen++;
        }
    }
    return -1;
}

UploadMeter& Uploads()
{
    static UploadMeter sMeter;
    return sMeter;
}

int Count()
{
    return static_cast<int>(sModels.size());
}

long long Triangles()
{
    long long tris = 0;
    for (size_t i = 0; i < sModels.size(); i++)
    {
        for (size_t m = 0; m < sModels[i].mMeshes.size(); m++)
        {
            tris += static_cast<long long>(sModels[i].mMeshes[m].mIdx.size() / 3);
        }
    }
    return tris;
}
} // namespace PortModels3D
