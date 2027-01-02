// Coarse copies of the models, made by the game itself. Part of models3d_draw.cpp (included before BuildModel()).
//
// A car's outside has 20 000 to 25 000 triangles in some 17 meshes, and at eight cells on the LOW tier it is 50 pixels
// long. Each level lays a grid over the model and keeps one vertex to a grid cell and mesh; a triangle that falls into
// one or two cells is gone. A cabin behind glass is left out, and a shut door joins the mesh of the body it is a piece of, so
// a car takes about half the draws as well.
//
// REG2_3D_LOD=<cells>: where the second level starts; the first starts at half of that, the next ones at twice and four
// times. "auto", or nothing set: from where a grid cell is about a pixel of the picture (18 cells at 1080 lines). 0 = off.
// Turn 1151: the first level is new, and a body, whose grid is half as wide, changes at half these distances: before, a
// pedestrian twenty steps off was still drawn with 40 000 triangles on sixty lines of the picture.
//
// Threads work the copies out while the level loads (7 to 11 ms for a car, 75 for the bodies' models), so the far cars of
// the first frame need no fine mesh at all; until a model's are there, it is drawn as it is. A copy's mesh has a number of its own (LodCode), by which Vulkan asks for it.
const float kLodCell[kLodLevels] = {0.01f, 0.02f, 0.04f, 0.08f}; // the grid's cells, of a map cell

const int kLodCode = 1024;                                // no model has as many meshes

static int LodCode(int level, size_t mesh)
{
    return (level + 1) * kLodCode + static_cast<int>(mesh);
}

struct LodPart
{
    size_t mOf; // the model's mesh whose look it has
    PortModels3D::Mesh mMesh;
};
struct LodSource
{
    std::vector<LodPart> mParts[kLodLevels];
    std::atomic<bool> mReady{false};
};
static std::unique_ptr<LodSource[]> sLodSources; // one per model
static int sLodModels;
static std::atomic<bool> sLodStopping{false};
static std::vector<std::thread> sLodThreads;
static std::atomic<int> sLodNext{0}, sLodLeft{0};
static int sLodCount;

// Joined at a clean exit, as the sprites' worker is (PrepareStop).
struct LodStop
{
    ~LodStop()
    {
        sLodStopping = true;
        for (std::thread& thread : sLodThreads)
        {
            thread.join();
        }
    }
};
static LodStop sLodStop;

// Where the second level of a car or a prop starts, 0 = never. Read per pass, so the test API's `env` can flip it.
static float LodReach()
{
    const char* pReach = PORT_ENV("REG2_3D_LOD");
    if (pReach && *pReach && strcmp(pReach, "auto") != 0)
    {
        return static_cast<float>(atof(pReach));
    }
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    if (PortVR::Wanted() || !camera.mValid || camera.mTanHalfFov <= 0.0f)
    {
        return 0.0f;
    }
    // A cell of the map is this many pixels high at a distance of one cell.
    const float pixels = static_cast<float>(PortPass3D::FrameHeight()) * PortPass3D::RenderScale() / (2.0f * camera.mTanHalfFov);
    return pixels * kLodCell[1] / 1.1f;
}

// How far off a car's windows can still be looked through (REG2_3D_CLEARGLASS, 0 = never).
static float GlassReach()
{
    const char* pReach = PORT_ENV("REG2_3D_CLEARGLASS");
    const float reach = pReach && *pReach ? static_cast<float>(atof(pReach)) : 15.0f;
    return PortDeviceTier::Relief() ? fminf(reach, 2.0f) : reach;
}

// The copy a body is drawn with, -1 for the model itself: the same in the picture and in every shadow map. Not a car
// with a door open, whose doors are a part of its body there, and not one whose cabin can be seen.
static int LodLevel(const GpuModel& gpu, const Instance& instance, float reach, float dist)
{
    const float half = reach * (gpu.mLodBody ? 0.25f : 0.5f);
    if (gpu.mLods.empty() || reach <= 0.0f || dist < half || instance.mEyeInside || instance.mDoors[0] > 0.0f ||
        instance.mDoors[1] > 0.0f || instance.mDoors[2] > 0.0f || instance.mDoors[3] > 0.0f ||
        (gpu.mHasCabin && dist < GlassReach()))
    {
        return -1;
    }
    return dist < half * 2.0f ? 0 : (dist < half * 4.0f ? 1 : (dist < half * 8.0f ? 2 : 3));
}

// Turn 1151: the copy that stands for a pedestrian in a shadow map, however near he is: three of four triangles of a street
// full of people went into the maps, whose texels are wider than what those triangles draw. The first copy lies within
// 0.004 cells of the fine body and the second within 0.008, under the depth the sun's (0.011) and the lamps' (0.020)
// look-ups allow for (core.glsl), so nobody shades himself. What he holds keeps the copy of the picture.
// REG2_3D_SHADOWLOD=0: the picture's copy in every map.
static int ShadowLodLevel(const GpuModel& gpu, int level, bool lamp)
{
    const char* pSwitch = PORT_ENV("REG2_3D_SHADOWLOD");
    if (gpu.mLods.empty() || !gpu.mLodBody || (pSwitch && *pSwitch == '0'))
    {
        return level;
    }
    return std::max(level, lamp ? 1 : 0);
}

static const std::vector<GpuMesh>& LodMeshes(const GpuModel& gpu, int level)
{
    return level < 0 || gpu.mLods.empty() ? gpu.mMeshes : gpu.mLods[static_cast<size_t>(level)].mMeshes;
}

// Of a coarse copy, a patch of a body under a dozen triangles from twice the reach on (not hair or skin), and the lesser parts of a prop
// from eight times the reach: a pixel or two each, and a draw call each.
static bool LodDrops(const GpuModel& gpu, int kind, int level, const GpuMesh& range, float reach, float dist)
{
    return level >= 2 && ((kind == 1 && level >= 3 && range.mIndexCount < 36 && range.mPed.mHair < 0 && range.mPed.mSlot != 2) ||
                          (kind == 2 && dist > reach * 8.0f &&
                           range.mIndexCount < gpu.mLods[static_cast<size_t>(level)].mMaxIndexCount / 3));
}

static Vertex VertexOf(const PortModels3D::Mesh& mesh, size_t v)
{
    Vertex vertex;
    vertex.mPos[0] = mesh.mPos[v * 3 + 0];
    vertex.mPos[1] = mesh.mPos[v * 3 + 1];
    vertex.mPos[2] = mesh.mPos[v * 3 + 2];
    vertex.mNrm[0] = mesh.mNrm.size() > v * 3 + 2 ? mesh.mNrm[v * 3 + 0] : 0.0f;
    vertex.mNrm[1] = mesh.mNrm.size() > v * 3 + 2 ? mesh.mNrm[v * 3 + 1] : 0.0f;
    vertex.mNrm[2] = mesh.mNrm.size() > v * 3 + 2 ? mesh.mNrm[v * 3 + 2] : 1.0f;
    vertex.mUv[0] = mesh.mUv.size() > v * 2 + 1 ? mesh.mUv[v * 2 + 0] : 0.0f;
    vertex.mUv[1] = mesh.mUv.size() > v * 2 + 1 ? mesh.mUv[v * 2 + 1] : 0.0f;
    for (int k = 0; k < 4; k++)
    {
        const size_t index = v * 4 + k;
        vertex.mJoints[k] = mesh.mJoints.size() > index ? static_cast<float>(mesh.mJoints[index]) : -1.0f;
        vertex.mWeights[k] = mesh.mWeights.size() > index ? mesh.mWeights[index] : 0.0f;
    }
    return vertex;
}

// Turn 1213: what goes to the card. The floats of Vertex are 64 bytes, and a card that shares its memory with the processor (a
// laptop's, a phone's) reads every one of them for every shadow map again: 40 bytes carry a body, the same to the eye. The
// shader sees the same numbers, the card turns them back into floats. A car's paint keeps its dents and tones in the joints
// and the weights (models.vert.glsl), so a field that does not fit the small form stays as it is.
struct PackedLayout
{
    bool mJoints = true;  // four signed bytes
    bool mWeights = true; // four 16-bit shares of 1
    size_t Stride() const
    {
        return 28u + (mJoints ? 4u : 16u) + (mWeights ? 8u : 16u);
    }
};

static PackedLayout LayoutOf(const std::vector<Vertex>& vertices)
{
    PackedLayout layout;
    for (const Vertex& v : vertices)
    {
        for (int k = 0; k < 4; k++)
        {
            layout.mJoints = layout.mJoints && v.mJoints[k] >= -1.0f && v.mJoints[k] <= 127.0f && v.mJoints[k] == floorf(v.mJoints[k]);
            layout.mWeights = layout.mWeights && v.mWeights[k] >= 0.0f && v.mWeights[k] <= 1.0f;
        }
    }
    return layout;
}

static std::vector<unsigned char> PackVertices(const std::vector<Vertex>& vertices, const PackedLayout& layout)
{
    std::vector<unsigned char> bytes(vertices.size() * layout.Stride());
    unsigned char* p = bytes.data();
    const auto put = [&p](const void* pData, size_t size) {
        memcpy(p, pData, size);
        p += size;
    };
    for (const Vertex& v : vertices)
    {
        put(v.mPos, sizeof(v.mPos));
        const float length = sqrtf(v.mNrm[0] * v.mNrm[0] + v.mNrm[1] * v.mNrm[1] + v.mNrm[2] * v.mNrm[2]);
        const float scale = 32767.0f / fmaxf(length, 1.0f); // (the length is a shade of 0 to 1: models.vert.glsl)
        const int16_t normal[4] = {static_cast<int16_t>(lroundf(v.mNrm[0] * scale)), static_cast<int16_t>(lroundf(v.mNrm[1] * scale)),
                                   static_cast<int16_t>(lroundf(v.mNrm[2] * scale)), 0};
        put(normal, sizeof(normal));
        put(v.mUv, sizeof(v.mUv));
        if (layout.mJoints)
        {
            int8_t joints[4];
            for (int k = 0; k < 4; k++)
            {
                joints[k] = static_cast<int8_t>(v.mJoints[k]);
            }
            put(joints, sizeof(joints));
        }
        else
        {
            put(v.mJoints, sizeof(v.mJoints));
        }
        if (layout.mWeights)
        {
            uint16_t weights[4];
            for (int k = 0; k < 4; k++)
            {
                weights[k] = static_cast<uint16_t>(lroundf(v.mWeights[k] * 65535.0f));
            }
            put(weights, sizeof(weights));
        }
        else
        {
            put(v.mWeights, sizeof(v.mWeights));
        }
    }
    return bytes;
}

static GLuint UploadMesh(const GLFuncs& gl, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices)
{
    GLuint vao = 0;
    gl.glGenVertexArrays(1, &vao);
    gl.glBindVertexArray(vao);
    GLuint buffers[2] = {0, 0};
    gl.glGenBuffers(2, buffers);
    gl.glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    const PackedLayout layout = LayoutOf(vertices);
    const std::vector<unsigned char> bytes = PackVertices(vertices, layout);
    gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytes.size()), bytes.data(), GL_STATIC_DRAW);
    size_t offset = 0;
    const auto field = [&](GLuint index, GLint count, GLenum type, GLboolean unit, size_t size) {
        gl.glEnableVertexAttribArray(index);
        gl.glVertexAttribPointer(index, count, type, unit, static_cast<GLsizei>(layout.Stride()), reinterpret_cast<const void*>(offset));
        offset += size;
    };
    field(0, 3, GL_FLOAT, GL_FALSE, 12);
    field(1, 3, GL_SHORT, GL_TRUE, 8);
    field(2, 2, GL_FLOAT, GL_FALSE, 8);
    field(3, 4, layout.mJoints ? GL_BYTE : GL_FLOAT, GL_FALSE, layout.mJoints ? 4 : 16);
    field(4, 4, layout.mWeights ? GL_UNSIGNED_SHORT : GL_FLOAT, layout.mWeights ? GL_TRUE : GL_FALSE, layout.mWeights ? 8 : 16);
    gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
    gl.glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(uint32_t)), &indices[0],
                    GL_STATIC_DRAW);
    return vao;
}

// Snaps a mesh to the grid. The place is one for all vertices of a cell, so a crease or a uv seam, where vertices are
// doubled, stays shut; the normal and the uv are kept apart for each of the six ways a surface can face.
static void ClusterMesh(const std::vector<Vertex>& in, const std::vector<uint32_t>& idx, float cell, bool skinned,
                        std::vector<Vertex>* pOut, std::vector<uint32_t>* pIdx)
{
    std::unordered_map<uint64_t, uint32_t> places, corners;
    std::vector<uint32_t> placeOf(in.size()), cornerOf(in.size());
    struct Sum
    {
        float mPos[3] = {0.0f, 0.0f, 0.0f};
        float mCount = 0.0f;
        uint32_t mBest = 0;
        float mBestDist = 1e9f;
    };
    std::vector<Sum> sums;
    for (size_t v = 0; v < in.size(); v++)
    {
        // The bone with the most weight keeps an arm apart from the body it hangs beside. (A car's paint has its dents
        // in these fields.)
        int bone = 0;
        for (int k = 1; skinned && k < 4; k++)
        {
            bone = in[v].mWeights[k] > in[v].mWeights[bone] ? k : bone;
        }
        uint64_t key = skinned ? static_cast<uint64_t>(static_cast<int>(in[v].mJoints[bone]) + 1) & 0xFF : 0;
        for (int a = 0; a < 3; a++)
        {
            key = (key << 17) | (static_cast<uint64_t>(static_cast<int64_t>(floorf(in[v].mPos[a] / cell)) + 65536) & 0x1FFFF);
        }
        const uint32_t place = places.emplace(key, static_cast<uint32_t>(sums.size())).first->second;
        if (place == sums.size())
        {
            sums.emplace_back();
        }
        placeOf[v] = place;
        for (int a = 0; a < 3; a++)
        {
            sums[place].mPos[a] += in[v].mPos[a];
        }
        sums[place].mCount += 1.0f;
    }
    // The vertex nearest to the middle of its cell's vertices stands for them all.
    for (size_t v = 0; v < in.size(); v++)
    {
        Sum& sum = sums[placeOf[v]];
        float dist = 0.0f;
        for (int a = 0; a < 3; a++)
        {
            const float d = in[v].mPos[a] - sum.mPos[a] / sum.mCount;
            dist += d * d;
        }
        if (dist < sum.mBestDist)
        {
            sum.mBestDist = dist;
            sum.mBest = static_cast<uint32_t>(v);
        }
    }
    for (size_t v = 0; v < in.size(); v++)
    {
        const float* n = in[v].mNrm;
        const int axis = fabsf(n[0]) > fabsf(n[1]) ? (fabsf(n[0]) > fabsf(n[2]) ? 0 : 2) : (fabsf(n[1]) > fabsf(n[2]) ? 1 : 2);
        const uint64_t key = static_cast<uint64_t>(placeOf[v]) * 6 + static_cast<uint64_t>(axis * 2 + (n[axis] < 0.0f ? 1 : 0));
        const uint32_t corner = corners.emplace(key, static_cast<uint32_t>(pOut->size())).first->second;
        if (corner == pOut->size())
        {
            Vertex vertex = in[v];
            const Vertex& best = in[sums[placeOf[v]].mBest];
            memcpy(vertex.mPos, best.mPos, sizeof(vertex.mPos));
            memcpy(vertex.mJoints, best.mJoints, sizeof(vertex.mJoints));
            memcpy(vertex.mWeights, best.mWeights, sizeof(vertex.mWeights));
            pOut->push_back(vertex);
        }
        cornerOf[v] = corner;
    }
    std::unordered_set<uint64_t> seen;
    for (size_t i = 0; i + 2 < idx.size(); i += 3)
    {
        uint64_t p[3] = {placeOf[idx[i]], placeOf[idx[i + 1]], placeOf[idx[i + 2]]};
        if (p[0] == p[1] || p[1] == p[2] || p[0] == p[2])
        {
            continue;
        }
        // The same three places the same way round: a second skin on the first.
        const int first = p[0] < p[1] ? (p[0] < p[2] ? 0 : 2) : (p[1] < p[2] ? 1 : 2);
        const uint64_t key = (p[first] << 42) ^ (p[(first + 1) % 3] << 21) ^ p[(first + 2) % 3];
        if (seen.insert(key).second)
        {
            for (int k = 0; k < 3; k++)
            {
                pIdx->push_back(cornerOf[idx[i + static_cast<size_t>(k)]]);
            }
        }
    }
}

// How far a layer of a body is lifted off what is under it, in grid cells.
static float CoverLift(const std::string& name)
{
    static const char* const kSkin[] = {"skin", "lip", "brow", "eye", "iris", "pupil", "tattoo", "mark", "mannequin"};
    static const char* const kHead[] = {"ped_hair", "ped_cap", "balaclava", "helmet", "mask", "loony_head"};
    for (const char* pPart : kSkin)
    {
        if (name.find(pPart) != std::string::npos)
        {
            return 0.0f;
        }
    }
    for (const char* pPart : kHead)
    {
        if (name.find(pPart) != std::string::npos)
        {
            return 0.6f;
        }
    }
    return 0.25f;
}

// The copies of one model, on the worker's thread: it reads the model's file data alone.
static void MakeLods(const PortModels3D::Model& model, LodSource* pOut)
{
    const std::vector<PortModels3D::Mesh>& meshes = model.mMeshes;
    auto nameOf = [&](size_t m) {
        const int material = meshes[m].mMaterial;
        return material >= 0 && static_cast<size_t>(material) < model.mMaterials.size()
                   ? std::string(model.mMaterials[static_cast<size_t>(material)].mName)
                   : std::string();
    };
    // The mesh each one is drawn with: a door's panel, glass or trim with the body's own of the same material.
    std::vector<size_t> home(meshes.size());
    for (size_t m = 0; m < home.size(); m++)
    {
        home[m] = m;
        const std::string name = nameOf(m);
        const size_t door = name.find("_door_");
        for (size_t b = 0; model.mKind == 0 && door != std::string::npos && b < home.size(); b++)
        {
            if (nameOf(b) == name.substr(0, door))
            {
                home[m] = b;
                break;
            }
        }
    }
    for (size_t m = 0; m < home.size() && !sLodStopping; m++)
    {
        const int material = meshes[m].mMaterial;
        const bool seen = material < 0 || static_cast<size_t>(material) >= model.mMaterials.size() ||
                          !ComputeGpuLook(model.mKind, &model.mMaterials[static_cast<size_t>(material)]).mEnclosed;
        // (nor the tubes on a dashboard, which are drawn for the player's own car alone, Look::mSet)
        const bool set = !seen ? false : material >= 0 && static_cast<size_t>(material) < model.mMaterials.size() &&
                                             ComputeGpuLook(model.mKind, &model.mMaterials[static_cast<size_t>(material)]).mSet;
        if (home[m] != m || !seen || set)
        {
            continue;
        }
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        for (size_t part = 0; part < home.size(); part++)
        {
            if (home[part] != m)
            {
                continue;
            }
            const uint32_t base = static_cast<uint32_t>(vertices.size());
            for (size_t v = 0; v < meshes[part].mPos.size() / 3; v++)
            {
                vertices.push_back(VertexOf(meshes[part], v));
            }
            for (uint32_t i : meshes[part].mFarIdx.empty() ? meshes[part].mIdx : meshes[part].mFarIdx)
            {
                indices.push_back(base + i);
            }
        }
        for (int level = 0; level < kLodLevels; level++)
        {
            std::vector<Vertex> coarse;
            LodPart part;
            part.mOf = m;
            PortModels3D::Mesh& mesh = part.mMesh;
            // A body is thin and in layers: half the grid, and what covers it a part of a grid cell further out, or the
            // skin comes through the clothes and the skull through the hair.
            const float cell = kLodCell[level] * (model.mKind == 1 ? 0.5f : 1.0f);
            ClusterMesh(vertices, indices, cell, model.mKind == 1, &coarse, &mesh.mIdx);
            const float lift = model.mKind == 1 ? cell * CoverLift(nameOf(m)) : 0.0f;
            for (Vertex& v : coarse)
            {
                const float length = sqrtf(v.mNrm[0] * v.mNrm[0] + v.mNrm[1] * v.mNrm[1] + v.mNrm[2] * v.mNrm[2]);
                for (int a = 0; a < 3 && length > 0.0f; a++)
                {
                    v.mPos[a] += v.mNrm[a] / length * lift;
                }
            }
            if (mesh.mIdx.empty())
            {
                continue; // smaller than a grid cell: nothing to see from there
            }
            if (nameOf(m).find("glass") == std::string::npos)
            {
                PortMeshOrder::ForVertexCache(mesh.mIdx, coarse.size()); // turn 1213
            }
            mesh.mMaterial = meshes[m].mMaterial;
            for (int a = 0; a < 3; a++)
            {
                mesh.mMin[a] = 1e9f;
                mesh.mMax[a] = -1e9f;
            }
            for (const Vertex& v : coarse)
            {
                mesh.mPos.insert(mesh.mPos.end(), v.mPos, v.mPos + 3);
                mesh.mNrm.insert(mesh.mNrm.end(), v.mNrm, v.mNrm + 3);
                mesh.mUv.insert(mesh.mUv.end(), v.mUv, v.mUv + 2);
                for (int k = 0; k < 4 && !meshes[m].mJoints.empty(); k++)
                {
                    mesh.mJoints.push_back(static_cast<int>(v.mJoints[k]));
                    mesh.mWeights.push_back(v.mWeights[k]);
                }
                for (int a = 0; a < 3; a++)
                {
                    mesh.mMin[a] = std::min(mesh.mMin[a], v.mPos[a]);
                    mesh.mMax[a] = std::max(mesh.mMax[a], v.mPos[a]);
                }
            }
            pOut->mParts[level].push_back(std::move(part));
        }
    }
}

static void LodWorkerMain()
{
    const Uint64 start = SDL_GetTicksNS();
    for (int m = sLodNext++; m < sLodModels && !sLodStopping; m = sLodNext++)
    {
        if (const PortModels3D::Model* pModel = PortModels3D::Get(m))
        {
            MakeLods(*pModel, &sLodSources[static_cast<size_t>(m)]);
            sLodSources[static_cast<size_t>(m)].mReady.store(!sLodStopping, std::memory_order_release);
        }
    }
    if (--sLodLeft == 0 && !sLodStopping)
    {
        fprintf(stderr, "[models3d] coarse copies of %d models in %.0f ms on %d threads\n", sLodModels,
                static_cast<double>(SDL_GetTicksNS() - start) * 1e-6, sLodCount);
    }
}

// Starts the workers: from the level's loading screen, or at the first model that is built. Half the cores, four at most.
static void StartLods()
{
    static bool sAsked;
    if (sAsked) // Turn 1151: before the environment is read: this is asked for every model of every pass
    {
        return;
    }
    const char* pReach = getenv("REG2_3D_LOD");
    if (PortVR::Wanted() || (pReach && *pReach && strcmp(pReach, "auto") != 0 && atof(pReach) <= 0.0))
    {
        return;
    }
    sAsked = true;
    sLodModels = PortModels3D::Count();
    sLodSources.reset(new LodSource[static_cast<size_t>(sLodModels)]);
    const int threads = std::min(std::max(SDL_GetNumLogicalCPUCores() / 2, 1), 4);
    sLodLeft = sLodCount = threads;
    sLodThreads.reserve(static_cast<size_t>(threads));
    for (int t = 0; t < threads; t++)
    {
        sLodThreads.emplace_back(LodWorkerMain);
    }
}

// Turn 1215: one mesh after another out of one pair of buffers, so a body is one bind and the meshes of its shadow one draw.
// They are made before the first draw of any of them, apart for the two sorts of a model's meshes: the cabin of a car nobody
// comes near never takes any of the card's memory, and with Vulkan drawing the picture no mesh does. A mesh whose vertices do
// not fit the small form (LayoutOf) stands apart too. All the fine lists come first, then the far ones: either run on.
static GLuint MeshVao(const GLFuncs& gl, const std::vector<GpuMesh>& meshes, size_t mesh, int model, int level)
{
    if (meshes[mesh].mVao)
    {
        return meshes[mesh].mVao;
    }
    const auto codeOf = [level](size_t m) { return level < 0 ? static_cast<int>(m) : LodCode(level, m); };
    const Uint64 start = SDL_GetTicksNS();
    struct Part
    {
        size_t mMesh;
        const PortModels3D::Mesh* mSource;
        std::vector<Vertex> mVertices;
        PackedLayout mLayout;
    };
    std::vector<Part> parts;
    size_t own = 0;
    for (size_t m = 0; m < meshes.size(); m++)
    {
        const PortModels3D::Mesh* pMesh = SourceMesh(model, codeOf(m));
        if (meshes[m].mVao || !pMesh || meshes[m].mLook.mCabin != meshes[mesh].mLook.mCabin)
        {
            continue;
        }
        Part part = {m, pMesh, {}, {}};
        part.mVertices.reserve(pMesh->mPos.size() / 3);
        for (size_t v = 0; v < pMesh->mPos.size() / 3; v++)
        {
            part.mVertices.push_back(VertexOf(*pMesh, v));
        }
        part.mLayout = LayoutOf(part.mVertices);
        own = m == mesh ? parts.size() : own;
        parts.push_back(std::move(part));
    }
    if (parts.empty() || parts[own].mMesh != mesh)
    {
        return 0;
    }
    const PackedLayout layout = parts[own].mLayout;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    for (int list = 0; list < 2; list++)
    {
        uint32_t base = 0;
        for (const Part& part : parts)
        {
            if (part.mLayout.mJoints != layout.mJoints || part.mLayout.mWeights != layout.mWeights)
            {
                continue;
            }
            const std::vector<uint32_t>& from = list == 0 ? part.mSource->mIdx : part.mSource->mFarIdx;
            (list == 0 ? meshes[part.mMesh].mFirstIndex : meshes[part.mMesh].mFirstFar) = static_cast<int>(indices.size());
            for (const uint32_t index : from)
            {
                indices.push_back(base + index);
            }
            if (list == 0)
            {
                vertices.insert(vertices.end(), part.mVertices.begin(), part.mVertices.end());
            }
            base += static_cast<uint32_t>(part.mVertices.size());
        }
    }
    if (indices.empty())
    {
        return 0;
    }
    FlushMeshDraws(gl);
    const GLuint vao = UploadMesh(gl, vertices, indices);
    sMeshDraws.mBound = vao;
    PortModels3D::UploadMeter& meter = PortModels3D::Uploads();
    for (const Part& part : parts)
    {
        if (part.mLayout.mJoints == layout.mJoints && part.mLayout.mWeights == layout.mWeights)
        {
            meshes[part.mMesh].mVao = vao;
            meter.mMeshes++;
        }
    }
    meter.mBytes += static_cast<long long>(vertices.size() * layout.Stride() + indices.size() * sizeof(uint32_t));
    meter.mMs += static_cast<double>(SDL_GetTicksNS() - start) * 1e-6;
    return vao;
}

// Hands a built model its copies once the worker has them.
static void TakeLods(GpuModel& gpu, int model)
{
    if (!gpu.mLods.empty() || !gpu.mBuilt || model >= sLodModels ||
        !sLodSources[static_cast<size_t>(model)].mReady.load(std::memory_order_acquire))
    {
        return;
    }
    const PortModels3D::Model* pModel = PortModels3D::Get(model);
    gpu.mLodBody = pModel && pModel->mKind == 1;
    gpu.mLods.resize(static_cast<size_t>(kLodLevels));
    for (int level = 0; level < kLodLevels; level++)
    {
        ModelLod& lod = gpu.mLods[static_cast<size_t>(level)];
        lod.mMaxIndexCount = 0;
        for (const LodPart& part : sLodSources[static_cast<size_t>(model)].mParts[level])
        {
            GpuMesh range = gpu.mMeshes[std::min(part.mOf, gpu.mMeshes.size() - 1)];
            range.mDoor = -1;
            range.mFarCount = 0;
            range.mIndexCount = static_cast<int>(part.mMesh.mIdx.size());
            range.mVao = 0;
            lod.mMaxIndexCount = std::max(lod.mMaxIndexCount, range.mIndexCount);
            lod.mMeshes.push_back(range);
        }
        if (sStatsOn && pModel)
        {
            int triangles = 0, fine = 0;
            for (const GpuMesh& range : lod.mMeshes)
            {
                triangles += range.mIndexCount / 3;
            }
            for (const GpuMesh& range : gpu.mMeshes)
            {
                fine += range.mIndexCount / 3;
            }
            fprintf(stderr, "[models3d] kind %d number %d: copy %d has %d of %d triangles\n", pModel->mKind, pModel->mNumber, level,
                    triangles, fine);
        }
    }
}
