// The shadow casters of a Vulkan frame, gathered once and shared by the sun's near map and every lamp's tile. Part of
// models3d_draw.cpp (included before Draw()).
//
// A depth pass wants little of a model: where each mesh stands, how it is bent, and the sheet a leaf is cut out by. In
// Vulkan-only mode Draw() still worked the whole look of every mesh out for each of those passes (paint, glow, detail
// tiles, some fifty uniforms kept and copied again), and for the same bodies over and over. Here a body's records are
// written straight, at the first of these passes that holds it, and a later pass only names them
// (PortVkModels::AddCasterRef). Only the lamps' projection differs from the sun's (uShadowPass), so a body has at most
// two sets of records a frame.
//
// OpenGL never comes here, and the far sun map keeps Draw()'s walk: the reflection tracer reads the paint of its draws.
//
// WriteCasters holds the same choices as Draw()'s mesh loop does in a depth pass. REG2_3D_CASTERCHECK=1 runs both and
// logs any draw they do not agree on: run it after a change to what stands, bends or is left out there.
// REG2_3D_ONEWALK=0 goes back to a whole walk a pass (read per call, so the test API's `env` can flip it).
// A body past REG2_3D_PEDLOD cells (1.6, 0 = never) is drawn with its meshes' far lists.
static float PedLodReach()
{
    static const float sPedLod = [] {
        const char* pLod = getenv("REG2_3D_PEDLOD");
        return pLod && *pLod ? static_cast<float>(atof(pLod)) : 1.6f;
    }();
    return sPedLod;
}

#if defined(REG2_VK3D)
static_assert(PortVkModels::kCasterPasses == 2 + PortPass3D::kLampShadowSlots, "a list for each shadow pass");

struct CasterRange
{
    int mFirst = -1; // the body's first record, -1 before a pass of this kind has met it
    int mCount = 0;
};
struct CasterBody
{
    CasterRange mRange[2]; // the sun's records, the lamps' records
};
static std::vector<CasterBody> sCasterBodies; // one per instance
static unsigned int sCasterFrame;             // the captured frame they belong to
static unsigned int sCasterList;              // the instance list they belong to (sInstanceList)

static bool OneCasterWalk()
{
    if (!sModelSkipGl || !PortVkModels::Capturing() || sCarShadowDraw || CurrentLightPass() < 1)
    {
        return false;
    }
    const char* pSwitch = getenv("REG2_3D_ONEWALK");
    return !(pSwitch && *pSwitch && atoi(pSwitch) == 0);
}

// One body's records: its meshes and the weapon in its hand.
static void WriteCasters(const GLFuncs& gl, const Instance& instance, const GpuModel& gpu,
                         const PortModels3D::Model* pModel, float fade, bool lamp)
{
    PortVkModels::Draw draw = {};
    float(*r)[4] = draw.mRows;
    draw.mPass = CurrentLightPass();
    draw.mBoneIndex = -1;
    draw.mPoseKey = PoseKey(instance);
    for (int& texture : draw.mTextures)
    {
        texture = -1;
    }
    r[0][0] = instance.mX;
    r[0][1] = instance.mY;
    r[0][2] = instance.mZ;
    r[0][3] = instance.mScale;
    r[1][0] = instance.mAngle;
    r[1][2] = lamp ? 2.0f : 1.0f; // uShadowPass
    r[2][0] = instance.mTilt[0];
    r[2][1] = instance.mTilt[1];
    r[3][3] = fade;
    r[9][0] = instance.mWreck;
    const int sheet = SheetOf(instance.mModel);
    if (pModel && pModel->mKind != 1 && sheet >= 0 && sSheets[sheet].mLoaded && pModel->mHasUv &&
        !instance.mHasCarColours && !instance.mHasColours)
    {
        r[8][0] = sheet == 2 ? 2.0f : 1.0f; // uHasTexture: 2 = the leaves, cut out by the sheet's alpha
        draw.mTextures[0] = PortVkModels::FindTexture(sSheets[sheet].mId);
    }
    if (pModel && !pModel->mJoints.empty() && instance.mPose < 0)
    {
        MakePose(instance, pModel);
    }
    const Pose* pPose = instance.mPose >= 0 ? &sPoses[static_cast<size_t>(instance.mPose)] : nullptr;
    if (pPose)
    {
        r[2][3] = 1.0f; // uSkinned
        float bones[PortVkModels::kMaxBones * 16] = {};
        memcpy(bones, pPose->mBones, sizeof(float) * 16 * static_cast<size_t>(pPose->mBoneCount));
        draw.mBoneIndex = PortVkModels::AddDrawBones(bones);
    }
    // The corners the game's damage flags name (see Draw()): front left, front right, rear left, rear right.
    const unsigned bits = instance.mDamageBits;
    const float damage = instance.mDamage < 0.0f ? 0.0f : (instance.mDamage > 1.0f ? 1.0f : instance.mDamage);
    const float hit = 0.80f + 0.20f * damage;
    const float dent[4] = {(bits & (1u << 2)) ? hit : 0.0f, (bits & (1u << 3)) ? hit : 0.0f,
                           (bits & (1u << 1)) ? hit : 0.0f, (bits & (1u << 0)) ? hit : 0.0f};
    r[7][3] = pModel && pModel->mKind == 0 && (bits & (1u << 4)) ? 1.0f : 0.0f; // uCrack
    if (pModel && (bits & 0x1Fu))
    {
        r[5][0] = instance.mPlanWidth;
        r[5][1] = instance.mPlanHeight;
        for (const PortModels3D::Mesh& mesh : pModel->mMeshes)
        {
            r[5][2] = mesh.mMax[1] > r[5][2] ? mesh.mMax[1] : r[5][2];
        }
    }
    const PortPass3D::Vec3 eye = PortPass3D::GetCamera().mEye;
    const float ex = instance.mX - eye.mX, ey = instance.mY - eye.mY, ez = instance.mZ - eye.mZ;
    const float viewDist = sqrtf(ex * ex + ey * ey + ez * ez);
    const bool farLists = PedLodReach() > 0.0f && viewDist > PedLodReach();
    const float lodReach = LodReach();
    const int viewLevel = LodLevel(gpu, instance, lodReach, viewDist);
    const int lodLevel = ShadowLodLevel(gpu, viewLevel, lamp);
    const std::vector<GpuMesh>& meshes = LodMeshes(gpu, lodLevel);
    const bool shut = instance.mDoors[0] <= 0.0f && instance.mDoors[1] <= 0.0f && instance.mDoors[2] <= 0.0f &&
                      instance.mDoors[3] <= 0.0f;
    draw.mModel = instance.mModel;
    for (size_t m = 0; m < meshes.size(); m++)
    {
        const GpuMesh& range = meshes[m];
        if (!PedWears(instance, range.mPed) || range.mLook.mEmblem || range.mLook.mSet ||
            (pModel && LodDrops(gpu, pModel->mKind, lodLevel, range, lodReach, viewDist)) ||
            (range.mLook.mEnclosed && shut && viewDist > gpu.mRadius * instance.mScale))
        {
            continue;
        }
        draw.mMesh = lodLevel < 0 ? static_cast<int>(m) : LodCode(lodLevel, m);
        const bool farList = farLists && range.mFarCount > 0;
        draw.mIndexCount = farList ? range.mFarCount : range.mIndexCount;
        draw.mFirstIndex = farList ? range.mIndexCount : 0;
        r[1][3] = range.mLook.mCarGlass ? glassPush : 0.0f; // uShadowPush
        for (int c = 0; c < 4; c++)
        {
            r[4][c] = range.mLook.mWheel ? 0.0f : dent[c];
        }
        if (instance.mSprung)
        {
            const bool wheel = range.mLook.mWheel;
            r[0][2] = instance.mZ - (wheel ? instance.mHeave : 0.0f);
            r[2][0] = wheel ? instance.mWheelTilt[0] : instance.mTilt[0];
            r[2][1] = wheel ? instance.mWheelTilt[1] : instance.mTilt[1];
        }
        r[2][2] = r[3][1] = r[6][0] = r[6][1] = r[11][3] = 0.0f;
        if (range.mDoor >= 0)
        {
            const float open = instance.mDoors[range.mDoor & 3];
            if (range.mSlide)
            {
                r[3][1] = open;
                r[11][3] = range.mSlideCells;
            }
            else
            {
                const float swing = range.mSwing > 0.0f ? range.mSwing : 1.30f;
                r[3][1] = range.mRamp ? open * 1.5708f : open * range.mDoorSide * range.mTurn * swing;
                r[6][0] = range.mDoorHinge[0];
                r[6][1] = range.mDoorHinge[1];
                r[2][2] = range.mRamp ? 2.0f : (range.mLift ? 1.0f : -range.mFold);
            }
        }
        r[3][2] = range.mTurret ? instance.mTurretAngle : 0.0f;
        r[6][2] = range.mTurret ? range.mTurretPivot[0] : 0.0f;
        r[6][3] = range.mTurret ? range.mTurretPivot[1] : 0.0f;
        r[3][0] = 0.0f; // uAttach
        if (range.mSteering && instance.mSteering != 0.0f)
        {
            SteeringMatrix(*pModel, instance.mSteering, draw.mAttachMatrix);
            r[3][0] = 2.0f;
        }
        PortVkModels::AddDraw(draw);
    }
    const int weaponModel = pModel && pModel->mKind == 1 && instance.mWeaponModel >= 0 && pPose && !instance.mProne
                                ? PortModels3D::FindWeapon(instance.mWeaponModel)
                                : -1;
    if (weaponModel < 0)
    {
        return;
    }
    BuildModel(gl, weaponModel); // may grow sModels: `gpu` is not to be used from here on
    if (!PortModels3D::Get(weaponModel) || static_cast<size_t>(weaponModel) >= sModels.size())
    {
        return;
    }
    const GpuModel& weaponGpu = sModels[static_cast<size_t>(weaponModel)];
    r[1][3] = r[2][2] = r[3][1] = r[3][2] = r[7][3] = r[8][0] = r[9][0] = r[11][3] = 0.0f;
    const int weaponLevel = weaponGpu.mLods.empty() ? -1 : viewLevel;
    const std::vector<GpuMesh>& weaponMeshes = LodMeshes(weaponGpu, weaponLevel);
    memset(r[4], 0, sizeof(r[4]));
    memset(r[6], 0, sizeof(r[6]));
    r[3][0] = 1.0f;
    draw.mModel = weaponModel;
    draw.mFirstIndex = 0;
    for (int hand = 0; hand < (instance.mWeaponModel == 10 ? 2 : 1); hand++)
    {
        memcpy(draw.mAttachMatrix, hand == 0 ? pPose->mHand : pPose->mLeftHand, sizeof(draw.mAttachMatrix));
        for (int c = 0; hand == 1 && c < 4; c++)
        {
            draw.mAttachMatrix[c] = -draw.mAttachMatrix[c]; // the left pistol is the right one's mirror image
        }
        for (size_t m = 0; m < weaponMeshes.size(); m++)
        {
            draw.mMesh = weaponLevel < 0 ? static_cast<int>(m) : LodCode(weaponLevel, m);
            draw.mIndexCount = weaponMeshes[m].mIndexCount;
            PortVkModels::AddDraw(draw);
        }
    }
}

// The casters of the depth pass being drawn: everything of `centre`'s ball of `reach`, in the instances' order.
static void CaptureCasters(const GLFuncs& gl, const PortPass3D::Vec3& centre, float reach, bool lamp)
{
    if (!sReady)
    {
        return;
    }
    if (sCasterFrame != PortVkModels::FrameSerial() || sCasterList != sInstanceList ||
        sCasterBodies.size() != sInstances.size())
    {
        sCasterBodies.assign(sInstances.size(), CasterBody());
        sCasterFrame = PortVkModels::FrameSerial();
        sCasterList = sInstanceList;
    }
    const int pass = CurrentLightPass();
    for (size_t i = 0; i < sInstances.size(); i++)
    {
        const Instance& instance = sInstances[i];
        BuildModel(gl, instance.mModel);
        if (instance.mModel < 0 || static_cast<size_t>(instance.mModel) >= sModels.size() || instance.mHost >= 0)
        {
            continue;
        }
        const GpuModel& gpu = sModels[static_cast<size_t>(instance.mModel)];
        const float dx = instance.mX - centre.mX, dy = instance.mY - centre.mY, dz = instance.mZ - centre.mZ;
        const float ball = reach + gpu.mRadius * instance.mScale + 0.5f;
        const float fade = instance.mFade * instance.mSmoothFade;
        if (dx * dx + dy * dy + dz * dz > ball * ball || fade <= 0.0f)
        {
            continue;
        }
        CasterRange& range = sCasterBodies[i].mRange[lamp ? 1 : 0];
        if (range.mFirst >= 0)
        {
            for (int d = 0; d < range.mCount; d++)
            {
                PortVkModels::AddCasterRef(pass, range.mFirst + d);
            }
            continue;
        }
        range.mFirst = PortVkModels::CasterDrawCount();
        WriteCasters(gl, instance, gpu, PortModels3D::Get(instance.mModel), fade, lamp);
        range.mCount = PortVkModels::CasterDrawCount() - range.mFirst;
    }
}

// REG2_3D_CASTERCHECK=1: Draw() has just captured this pass its own way. The same pass again from the records, the two
// compared in everything the depth pass's shaders read, and the second one taken back out of the pass's list.
static void CheckCasters(const GLFuncs& gl, const PortPass3D::Vec3& centre, float reach, bool lamp)
{
    const int pass = CurrentLightPass();
    const size_t drawn = PortVkModels::CasterPassDraws(pass).size();
    CaptureCasters(gl, centre, reach, lamp);
    const std::vector<int>& list = PortVkModels::CasterPassDraws(pass);
    static unsigned int sPasses, sDraws, sWrong;
    static unsigned int sWalkers, sHeld, sDoors, sDented, sTurned; // that the kinds that bend were among them
    static int sLogged;
    const size_t gathered = list.size() - drawn;
    bool same = gathered == drawn;
    for (size_t i = 0; i < drawn && i < gathered; i++)
    {
        const PortVkModels::Draw& a = *PortVkModels::GetCasterDraw(list[i]);
        const PortVkModels::Draw& b = *PortVkModels::GetCasterDraw(list[drawn + i]);
        // Draw() sets uShadowPush only for a mesh with a material: one without gets what the mesh before it left there (a
        // car's window pane), here it is 0.
        const bool noMaterial = PortModels3DDraw::SourceMesh(a.mModel, a.mMesh)->mMaterial < 0;
        bool equal = a.mModel == b.mModel && a.mMesh == b.mMesh && a.mIndexCount == b.mIndexCount &&
                     a.mFirstIndex == b.mFirstIndex && a.mPoseKey == b.mPoseKey &&
                     memcmp(a.mRows, b.mRows, sizeof(float) * 7) == 0 &&
                     memcmp(a.mRows[2], b.mRows[2], sizeof(float) * 12) == 0 &&
                     (a.mRows[1][3] == b.mRows[1][3] || noMaterial) &&
                     a.mRows[6][0] == b.mRows[6][0] && a.mRows[6][1] == b.mRows[6][1] &&
                     a.mRows[6][2] == b.mRows[6][2] && a.mRows[6][3] == b.mRows[6][3] &&
                     a.mRows[7][3] == b.mRows[7][3] && a.mRows[8][0] == b.mRows[8][0] &&
                     a.mRows[9][0] == b.mRows[9][0] && a.mRows[11][3] == b.mRows[11][3];
        const float* d = a.mRows[4];
        if (d[0] + d[1] + d[2] + d[3] + a.mRows[7][3] > 0.01f)
        {
            equal = equal && memcmp(a.mRows[5], b.mRows[5], sizeof(float) * 3) == 0;
        }
        if (a.mRows[8][0] > 1.5f)
        {
            equal = equal && a.mTextures[0] == b.mTextures[0];
        }
        if (a.mRows[3][0] > 0.5f)
        {
            equal = equal && memcmp(a.mAttachMatrix, b.mAttachMatrix, sizeof(a.mAttachMatrix)) == 0;
        }
        else if (a.mRows[2][3] > 0.5f)
        {
            const PortModels3D::Model* pModel = PortModels3D::Get(a.mModel);
            const float* pA = PortVkModels::GetDrawBones(a.mBoneIndex);
            const float* pB = PortVkModels::GetDrawBones(b.mBoneIndex);
            const size_t joints = std::min<size_t>(pModel->mJoints.size(), PortVkModels::kMaxBones);
            equal = equal && pA && pB && memcmp(pA, pB, sizeof(float) * 16 * joints) == 0;
        }
        if (!equal && sLogged < 40)
        {
            sLogged++;
            fprintf(stderr, "[castercheck] pass %d draw %d: model %d mesh %d, gathered model %d mesh %d\n", pass,
                    static_cast<int>(i), a.mModel, a.mMesh, b.mModel, b.mMesh);
            for (int row = 0; row < 12; row++)
            {
                if (memcmp(a.mRows[row], b.mRows[row], sizeof(a.mRows[row])) != 0)
                {
                    fprintf(stderr, "[castercheck]   row %d: %g %g %g %g, gathered %g %g %g %g\n", row, a.mRows[row][0],
                            a.mRows[row][1], a.mRows[row][2], a.mRows[row][3], b.mRows[row][0], b.mRows[row][1],
                            b.mRows[row][2], b.mRows[row][3]);
                }
            }
        }
        sWalkers += a.mRows[2][3] > 0.5f && a.mRows[3][0] < 0.5f ? 1 : 0;
        sHeld += a.mRows[3][0] > 0.5f && a.mRows[3][0] < 1.5f ? 1 : 0;
        sDoors += a.mRows[3][1] != 0.0f ? 1 : 0;
        sDented += d[0] + d[1] + d[2] + d[3] + a.mRows[7][3] > 0.01f ? 1 : 0;
        sTurned += a.mRows[3][0] > 1.5f || a.mRows[3][2] != 0.0f ? 1 : 0;
        sWrong += equal ? 0 : 1;
        same = same && equal;
    }
    if (gathered != drawn)
    {
        sWrong++;
        fprintf(stderr, "[castercheck] pass %d: %d draws, gathered %d\n", pass, static_cast<int>(drawn),
                static_cast<int>(gathered));
    }
    PortVkModels::CutCasterPass(pass, drawn);
    sDraws += static_cast<unsigned int>(drawn);
    if (++sPasses % 200 == 0 || !same)
    {
        fprintf(stderr,
                "[castercheck] %u passes, %u draws (%u of walkers, %u held weapons, %u open doors, %u dented, %u wheels "
                "and turrets), %u wrong\n",
                sPasses, sDraws, sWalkers, sHeld, sDoors, sDented, sTurned, sWrong);
    }
}
#endif
