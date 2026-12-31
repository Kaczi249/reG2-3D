// Turn 1011: PATH TRACING (GRAPHICS page, off by default) - the ray scene with everything that stands in the street, and
// the compute passes that trace the light through it (vulkan3d/trace_rt.comp.glsl) and make a quiet picture of it
// (trace_blur.comp.glsl). Included by vk3d.cpp inside its namespace, after the shot's meshes. With the option off nothing
// here is created and the frame is drawn by the very programs it had.
#if defined(REG2_VK_RAYS)
struct TraceScene
{
    std::vector<std::pair<const void*, unsigned int>> mCrowd; // the meshes mBent was built of, in order, and their sizes
    bool mKept = false;              // mBent may be refitted
    int mRefits = 0, mRefitted = 0;
    // The shader's Stuff: one mesh of a car or a person, std430.
    struct Stuff
    {
        float mColour[4];
        VkDeviceAddress mVertices, mIndices;
        uint32_t mStride, mPad[3];
    };
    struct Structure
    {
        RayScene::Buffer mStore;
        VkAccelerationStructureKHR mHandle = VK_NULL_HANDLE;
        VkDeviceSize mBytes = 0;
    };
    struct HostBuffer
    {
        VkBuffer mBuffer = VK_NULL_HANDLE;
        GpuMemory mMemory = VK_NULL_HANDLE;
        unsigned int mCapacity = 0;
    };
    struct RigidMesh
    {
        VkAccelerationStructureKHR mHandle = VK_NULL_HANDLE;
        VkDeviceAddress mAddress = 0;
    };
    struct Bent
    {
        const ShotMeshBuffers* mMesh;
        unsigned int mFirstVertex, mBlock, mBones;
    };
    static const unsigned int kBlockStride = 512;       // a model's rows and matrix in a dynamic slice
    static_assert(sizeof(PortVkModels::Block) <= kBlockStride, "a model's block fits its slice");
    static const unsigned int kChunk = 32u << 20;       // the rigid meshes' structures share memory by the chunk
    static const unsigned int kScratch = 48u << 20;     // builds of one frame; what does not fit waits for the next
    static const unsigned int kMostInstances = 16384;
    static const unsigned int kMostBent = 900000;       // triangles bent and built anew every frame
    // The world: its tiles as one array, which tile each triangle wears, the holed tiles' structures.
    unsigned int mGeneration = ~0u, mTileGeneration = ~0u, mPatchVersion = 0;
    VkImage mTileImage = VK_NULL_HANDLE;
    VkDeviceMemory mTileMemory = VK_NULL_HANDLE;
    VkImageView mTileView = VK_NULL_HANDLE;
    VkSampler mTileSampler = VK_NULL_HANDLE;
    RayScene::Buffer mHoledScratch[2];
    VkDeviceSize mHoledScratchBytes[2] = {};
    HostBuffer mWorld;
    Structure mHoled[2];
    // What moves.
    std::vector<RayScene::Buffer> mChunks;
    VkDeviceSize mChunkUsed = 0;
    std::unordered_map<unsigned long long, RigidMesh> mRigid;
    Structure mBent, mTop;
    RayScene::Buffer mBuildScratch, mBentScratch, mTopScratch, mBentVertices;
    VkDeviceSize mBentScratchBytes = 0, mTopScratchBytes = 0, mBentVertexBytes = 0;
    HostBuffer mStuff, mInstances, mBlocks, mBones;
    VkDescriptorSetLayout mSkinSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout mSkinLayout = VK_NULL_HANDLE;
    VkDescriptorPool mSkinPool = VK_NULL_HANDLE;
    VkDescriptorSet mSkinSet = VK_NULL_HANDLE;
    VkRenderPass mSkinPass = VK_NULL_HANDLE;
    VkFramebuffer mSkinTarget = VK_NULL_HANDLE;
    VkPipeline mSkinPipeline = VK_NULL_HANDLE;

    void Free(Structure* p)
    {
        if (p->mHandle) { sRayScene.mDestroy(sDevice, p->mHandle, nullptr); }
        sRayScene.Free(&p->mStore);
        *p = Structure();
    }
    static void Free(HostBuffer* p)
    {
        if (p->mBuffer) { sVk.vkDestroyBuffer(sDevice, p->mBuffer, nullptr); }
        if (p->mMemory) { FreeMemory(p->mMemory); }
        *p = HostBuffer();
    }
    void DropWorld()
    {
        Free(&mHoled[0]);
        Free(&mHoled[1]);
        Free(&mWorld);
        if (mTileView) { sVk.vkDestroyImageView(sDevice, mTileView, nullptr); }
        if (mTileImage) { sVk.vkDestroyImage(sDevice, mTileImage, nullptr); }
        if (mTileMemory) { sVk.vkFreeMemory(sDevice, mTileMemory, nullptr); }
        mTileView = VK_NULL_HANDLE;
        mTileImage = VK_NULL_HANDLE;
        mTileMemory = VK_NULL_HANDLE;
        mGeneration = mTileGeneration = ~0u;
    }
    void DropMeshes()
    {
        for (auto& it : mRigid)
        {
            if (it.second.mHandle) { sRayScene.mDestroy(sDevice, it.second.mHandle, nullptr); }
        }
        mRigid.clear();
        for (RayScene::Buffer& chunk : mChunks)
        {
            sRayScene.Free(&chunk);
        }
        mChunks.clear();
        mChunkUsed = 0;
    }
    void Destroy()
    {
        DropWorld();
        DropMeshes();
        Free(&mBent);
        Free(&mTop);
        for (RayScene::Buffer* p : {&mBuildScratch, &mBentScratch, &mTopScratch, &mBentVertices, &mHoledScratch[0], &mHoledScratch[1]})
        {
            sRayScene.Free(p);
        }
        for (HostBuffer* p : {&mStuff, &mInstances, &mBlocks, &mBones})
        {
            Free(p);
        }
        if (mTileSampler) { sVk.vkDestroySampler(sDevice, mTileSampler, nullptr); }
        if (mSkinPipeline) { sVk.vkDestroyPipeline(sDevice, mSkinPipeline, nullptr); }
        if (mSkinTarget) { sVk.vkDestroyFramebuffer(sDevice, mSkinTarget, nullptr); }
        if (mSkinPass) { sVk.vkDestroyRenderPass(sDevice, mSkinPass, nullptr); }
        if (mSkinPool) { sVk.vkDestroyDescriptorPool(sDevice, mSkinPool, nullptr); }
        if (mSkinLayout) { sVk.vkDestroyPipelineLayout(sDevice, mSkinLayout, nullptr); }
        if (mSkinSetLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mSkinSetLayout, nullptr); }
        *this = TraceScene();
    }

    // A buffer the processor fills every frame. The last frame that read it has been waited for; only the mirror's shot
    // may still run, and it reads none of these.
    static bool Fill(HostBuffer* p, const void* pData, size_t bytes, VkBufferUsageFlags usage)
    {
        const unsigned int want = static_cast<unsigned int>(bytes > 256 ? bytes : 256);
        if (p->mCapacity < want)
        {
            sVk.vkDeviceWaitIdle(sDevice);
            Free(p);
            if (!CreateHostBuffer(want + want / 2, usage, &p->mBuffer, &p->mMemory, kHostDeviceLocal))
            {
                return false;
            }
            p->mCapacity = want + want / 2;
        }
        return bytes == 0 || UploadBuffer(p->mBuffer, p->mMemory, pData, static_cast<unsigned int>(bytes));
    }
    static bool Grow(RayScene::Buffer* p, VkDeviceSize* pHave, VkDeviceSize want, VkBufferUsageFlags usage)
    {
        if (*pHave >= want)
        {
            return true;
        }
        sVk.vkDeviceWaitIdle(sDevice);
        sRayScene.Free(p);
        *pHave = 0;
        if (!sRayScene.Make(want + want / 2 + 256, usage, p))
        {
            return false;
        }
        *pHave = want + want / 2;
        return true;
    }
    static VkDeviceAddress Aligned(VkDeviceAddress at) { return (at + 255) & ~static_cast<VkDeviceAddress>(255); }

    static VkAccelerationStructureGeometryKHR Triangles(VkDeviceAddress vertices, VkDeviceSize stride, uint32_t last,
                                                        VkDeviceAddress indices, bool opaque)
    {
        VkAccelerationStructureGeometryKHR g = {};
        g.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
        g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        g.flags = opaque ? VK_GEOMETRY_OPAQUE_BIT_KHR : VK_GEOMETRY_NO_DUPLICATE_ANY_HIT_INVOCATION_BIT_KHR;
        g.geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        g.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        g.geometry.triangles.vertexData.deviceAddress = vertices;
        g.geometry.triangles.vertexStride = stride;
        g.geometry.triangles.maxVertex = last;
        g.geometry.triangles.indexType = indices ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_NONE_KHR;
        g.geometry.triangles.indexData.deviceAddress = indices;
        return g;
    }
    static VkAccelerationStructureBuildSizesInfoKHR SizeOf(VkAccelerationStructureBuildGeometryInfoKHR* pBuild,
                                                           VkAccelerationStructureTypeKHR type, bool fast,
                                                           const std::vector<VkAccelerationStructureGeometryKHR>& geometry,
                                                           const std::vector<VkAccelerationStructureBuildRangeInfoKHR>& ranges,
                                                           bool keeps = false)
    {
        std::vector<uint32_t> counts(ranges.size());
        for (size_t i = 0; i < ranges.size(); i++)
        {
            counts[i] = ranges[i].primitiveCount;
        }
        *pBuild = VkAccelerationStructureBuildGeometryInfoKHR();
        pBuild->sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
        pBuild->type = type;
        pBuild->flags = fast ? VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR
                             : VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        pBuild->flags |= keeps ? VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR : 0u;
        pBuild->mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        pBuild->geometryCount = static_cast<uint32_t>(geometry.size());
        pBuild->pGeometries = &geometry[0];
        VkAccelerationStructureBuildSizesInfoKHR sizes = {};
        sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
        sRayScene.mSizes(sDevice, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, pBuild, &counts[0], &sizes);
        return sizes;
    }
    static VkDeviceAddress AddressOf(VkAccelerationStructureKHR handle)
    {
        VkAccelerationStructureDeviceAddressInfoKHR where = {};
        where.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
        where.accelerationStructure = handle;
        return sRayScene.mAddressOf(sDevice, &where);
    }
    // One structure in its own store, made again only when it outgrows it.
    bool Build(VkCommandBuffer cmd, Structure* pOut, RayScene::Buffer* pScratch, VkDeviceSize* pScratchBytes,
               VkAccelerationStructureTypeKHR type, bool fast,
               const std::vector<VkAccelerationStructureGeometryKHR>& geometry,
               const std::vector<VkAccelerationStructureBuildRangeInfoKHR>& ranges, bool keeps = false, bool refit = false)
    {
        VkAccelerationStructureBuildGeometryInfoKHR build;
        const VkAccelerationStructureBuildSizesInfoKHR sizes = SizeOf(&build, type, fast, geometry, ranges, keeps);
        if (!pOut->mHandle || pOut->mBytes < sizes.accelerationStructureSize)
        {
            refit = false;
            sVk.vkDeviceWaitIdle(sDevice);
            Free(pOut);
            const VkDeviceSize bytes = sizes.accelerationStructureSize + (fast ? sizes.accelerationStructureSize / 2 : 0);
            if (!sRayScene.Make(bytes, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, &pOut->mStore))
            {
                return false;
            }
            VkAccelerationStructureCreateInfoKHR create = {};
            create.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
            create.buffer = pOut->mStore.mBuffer;
            create.size = bytes;
            create.type = type;
            if (sRayScene.mCreate(sDevice, &create, nullptr, &pOut->mHandle) != VK_SUCCESS)
            {
                pOut->mHandle = VK_NULL_HANDLE;
                return false;
            }
            pOut->mBytes = bytes;
        }
        if (refit)
        {
            build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR;
            build.srcAccelerationStructure = pOut->mHandle;
        }
        if (!Grow(pScratch, pScratchBytes, std::max(sizes.buildScratchSize, sizes.updateScratchSize), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT))
        {
            return false;
        }
        build.dstAccelerationStructure = pOut->mHandle;
        build.scratchData.deviceAddress = Aligned(pScratch->mAddress);
        const VkAccelerationStructureBuildRangeInfoKHR* pRanges = &ranges[0];
        sRayScene.mBuild(cmd, 1, &build, &pRanges);
        return true;
    }

    static void TileBarrier(VkCommandBuffer cmd, VkImage image, uint32_t mip, uint32_t mips, uint32_t layers,
                            VkImageLayout from, VkImageLayout to, VkAccessFlags src, VkAccessFlags dst,
                            VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage)
    {
        VkImageMemoryBarrier b = {};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcAccessMask = src;
        b.dstAccessMask = dst;
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, mip, mips, 0, layers};
        sVk.vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    }

    // The tiles in one array of 64x64 layers, copied from the world pass's own textures (without their borders).
    bool MakeTiles(VkCommandBuffer cmd)
    {
        const uint32_t layers = static_cast<uint32_t>(sWorldCache.mTiles.size()), mips = 7;
        VkPhysicalDeviceProperties properties = {};
        sVk.vkGetPhysicalDeviceProperties(sPhysical, &properties);
        if (layers == 0 || layers > properties.limits.maxImageArrayLayers)
        {
            return false;
        }
        VkImageCreateInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = VK_FORMAT_R8G8B8A8_UNORM;
        info.extent = {64, 64, 1};
        info.mipLevels = mips;
        info.arrayLayers = layers;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        if (sVk.vkCreateImage(sDevice, &info, nullptr, &mTileImage) != VK_SUCCESS)
        {
            return false;
        }
        VkMemoryRequirements need = {};
        sVk.vkGetImageMemoryRequirements(sDevice, mTileImage, &need);
        VkMemoryAllocateInfo allocate = {};
        allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocate.allocationSize = need.size;
        allocate.memoryTypeIndex = MemoryType(need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkImageViewCreateInfo view = {};
        view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view.image = mTileImage;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        view.format = info.format;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers};
        if (allocate.memoryTypeIndex == 0xFFFFFFFFu ||
            sVk.vkAllocateMemory(sDevice, &allocate, nullptr, &mTileMemory) != VK_SUCCESS ||
            sVk.vkBindImageMemory(sDevice, mTileImage, mTileMemory, 0) != VK_SUCCESS ||
            sVk.vkCreateImageView(sDevice, &view, nullptr, &mTileView) != VK_SUCCESS)
        {
            return false;
        }
        const VkPipelineStageFlags copy = VK_PIPELINE_STAGE_TRANSFER_BIT;
        const VkPipelineStageFlags shaders = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        TileBarrier(cmd, mTileImage, 0, mips, layers, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, copy);
        for (uint32_t i = 0; i < layers; i++)
        {
            const WorldTexture& tile = sWorldCache.mTiles[i];
            if (!tile.mImage)
            {
                continue;
            }
            CmdTransition(cmd, tile.mImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                          VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shaders, VK_ACCESS_SHADER_READ_BIT, copy,
                          VK_ACCESS_TRANSFER_READ_BIT);
            // Eight of eighty texels on every side belong to the neighbours; the water has no such border.
            const int border = tile.mWidth % 80 == 0 ? static_cast<int>(tile.mWidth) / 10 : 0;
            VkImageBlit blit = {};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            blit.srcOffsets[0] = {border, border, 0};
            blit.srcOffsets[1] = {static_cast<int>(tile.mWidth) - border, static_cast<int>(tile.mHeight) - border, 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, i, 1};
            blit.dstOffsets[1] = {64, 64, 1};
            sVk.vkCmdBlitImage(cmd, tile.mImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, mTileImage,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
            CmdTransition(cmd, tile.mImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, copy, VK_ACCESS_TRANSFER_READ_BIT, shaders,
                          VK_ACCESS_SHADER_READ_BIT);
        }
        for (uint32_t m = 1; m < mips; m++)
        {
            TileBarrier(cmd, mTileImage, m - 1, 1, layers, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, copy,
                        copy);
            VkImageBlit blit = {};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1, 0, layers};
            blit.srcOffsets[1] = {static_cast<int>(64u >> (m - 1)), static_cast<int>(64u >> (m - 1)), 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, layers};
            blit.dstOffsets[1] = {static_cast<int>(64u >> m), static_cast<int>(64u >> m), 1};
            sVk.vkCmdBlitImage(cmd, mTileImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, mTileImage,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        }
        TileBarrier(cmd, mTileImage, 0, mips - 1, layers, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, copy,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        TileBarrier(cmd, mTileImage, mips - 1, 1, layers, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, copy,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        if (!mTileSampler)
        {
            VkSamplerCreateInfo sampler = {};
            sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
            sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
            sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sampler.maxLod = VK_LOD_CLAMP_NONE;
            if (sVk.vkCreateSampler(sDevice, &sampler, nullptr, &mTileSampler) != VK_SUCCESS)
            {
                return false;
            }
        }
        return true;
    }

    bool EnsureWorld(VkCommandBuffer cmd, VkBuffer vertices)
    {
        if (!sRayScene.Ensure(cmd, vertices, sWorldBatches.mBatches, sWorldBatches.mFirst))
        {
            return false;
        }
        if (mGeneration == PortWorld3D::VulkanGeneration() && mPatchVersion == PortWorld3D::VulkanPatchVersion() &&
            mTileGeneration == sWorldCache.mGeneration)
        {
            return mTileView != VK_NULL_HANDLE;
        }
        sVk.vkDeviceWaitIdle(sDevice);
        DropWorld();
        const std::vector<PortWorld3D::VulkanBatch>& batches = sWorldBatches.mBatches;
        const std::vector<unsigned int>& first = sWorldBatches.mFirst;
        const VkDeviceAddress vertexAddress = sRayScene.AddressOf(vertices);
        std::vector<uint32_t> table(5, 0u);
        for (int part = 0; part < 4; part++)
        {
            table[static_cast<size_t>(part)] = static_cast<uint32_t>(table.size());
            if (part < 2)
            {
                table.insert(table.end(), sRayScene.mFirstTriangle[part].begin(), sRayScene.mFirstTriangle[part].end());
                continue;
            }
            std::vector<VkAccelerationStructureGeometryKHR> geometry;
            std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges;
            unsigned int end = ~0u;
            for (size_t i = 0; i < batches.size(); i++)
            {
                const PortWorld3D::VulkanBatch& batch = batches[i];
                if (batch.mVertexCount < 3 || !batch.mAlpha || batch.mWater || batch.mBake != (part == 3))
                {
                    continue;
                }
                const uint32_t count = static_cast<uint32_t>(batch.mVertexCount / 3);
                if (first[i] == end)
                {
                    ranges.back().primitiveCount += count;
                }
                else
                {
                    geometry.push_back(Triangles(vertexAddress + static_cast<VkDeviceAddress>(first[i]) *
                                                                     sizeof(PortWorld3D::VulkanVertex),
                                                 sizeof(PortWorld3D::VulkanVertex), 0, 0, false));
                    ranges.push_back({count, 0, 0, 0});
                    table.push_back(first[i] / 3);
                }
                end = first[i] + count * 3;
            }
            for (size_t i = 0; i < geometry.size(); i++)
            {
                geometry[i].geometry.triangles.maxVertex = ranges[i].primitiveCount * 3 - 1;
            }
            if (!geometry.empty() && !Build(cmd, &mHoled[part - 2], &mHoledScratch[part - 2], &mHoledScratchBytes[part - 2],
                                            VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, false, geometry, ranges))
            {
                return false;
            }
        }
        table[4] = static_cast<uint32_t>(table.size());
        table.resize(table.size() + sWorldBatches.mTotalVertices / 3 + 1, 0xFFFFFFFFu);
        for (size_t i = 0; i < batches.size(); i++)
        {
            for (int t = 0; t < batches[i].mVertexCount / 3; t++)
            {
                table[table[4] + first[i] / 3 + static_cast<unsigned int>(t)] = static_cast<uint32_t>(batches[i].mTexture);
            }
        }
        if (!Fill(&mWorld, &table[0], table.size() * sizeof(table[0]), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) || !MakeTiles(cmd))
        {
            return false;
        }
        mGeneration = PortWorld3D::VulkanGeneration();
        mPatchVersion = PortWorld3D::VulkanPatchVersion();
        mTileGeneration = sWorldCache.mGeneration;
        return true;
    }

    bool EnsureSkin()
    {
        if (mSkinPipeline)
        {
            return true;
        }
        VkDescriptorSetLayoutBinding bindings[3] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
                                                    {13, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
                                                    {15, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo setInfo = {};
        setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        setInfo.bindingCount = 3;
        setInfo.pBindings = bindings;
        VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 2}};
        VkDescriptorPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 1;
        poolInfo.poolSizeCount = 2;
        poolInfo.pPoolSizes = sizes;
        VkSubpassDescription subpass = {};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        VkRenderPassCreateInfo passInfo = {};
        passInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        passInfo.subpassCount = 1;
        passInfo.pSubpasses = &subpass;
        if (sVk.vkCreateDescriptorSetLayout(sDevice, &setInfo, nullptr, &mSkinSetLayout) != VK_SUCCESS ||
            sVk.vkCreateDescriptorPool(sDevice, &poolInfo, nullptr, &mSkinPool) != VK_SUCCESS ||
            sVk.vkCreateRenderPass(sDevice, &passInfo, nullptr, &mSkinPass) != VK_SUCCESS)
        {
            return false;
        }
        VkDescriptorSetAllocateInfo allocate = {};
        allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate.descriptorPool = mSkinPool;
        allocate.descriptorSetCount = 1;
        allocate.pSetLayouts = &mSkinSetLayout;
        VkFramebufferCreateInfo target = {};
        target.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        target.renderPass = mSkinPass;
        target.width = target.height = target.layers = 1;
        VkPushConstantRange push = {VK_SHADER_STAGE_VERTEX_BIT, 0, 12};
        VkPipelineLayoutCreateInfo layoutInfo = {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &mSkinSetLayout;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &push;
        const VkShaderModule vert = ShaderModule("trace_skin.vert", kTraceSkinVertSpv);
        if (!vert || sVk.vkAllocateDescriptorSets(sDevice, &allocate, &mSkinSet) != VK_SUCCESS ||
            sVk.vkCreateFramebuffer(sDevice, &target, nullptr, &mSkinTarget) != VK_SUCCESS ||
            sVk.vkCreatePipelineLayout(sDevice, &layoutInfo, nullptr, &mSkinLayout) != VK_SUCCESS)
        {
            return false;
        }
        VkPipelineShaderStageCreateInfo stage = {};
        stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
        stage.module = vert;
        stage.pName = "main";
        const uint32_t f = sizeof(float); // the model pass's vertex (BuildModelPipeline)
        VkVertexInputBindingDescription binding = {0, 16 * f, VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attributes[5] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
                                                           {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 3 * f},
                                                           {2, 0, VK_FORMAT_R32G32_SFLOAT, 6 * f},
                                                           {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 8 * f},
                                                           {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 12 * f}};
        VkPipelineVertexInputStateCreateInfo input = {};
        input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        input.vertexBindingDescriptionCount = 1;
        input.pVertexBindingDescriptions = &binding;
        input.vertexAttributeDescriptionCount = 5;
        input.pVertexAttributeDescriptions = attributes;
        VkPipelineInputAssemblyStateCreateInfo assembly = {};
        assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        VkPipelineRasterizationStateCreateInfo raster = {};
        raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        raster.rasterizerDiscardEnable = VK_TRUE;
        raster.lineWidth = 1.0f;
        VkGraphicsPipelineCreateInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        info.stageCount = 1;
        info.pStages = &stage;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pRasterizationState = &raster;
        info.layout = mSkinLayout;
        info.renderPass = mSkinPass;
        const VkResult made = sVk.vkCreateGraphicsPipelines(sDevice, VK_NULL_HANDLE, 1, &info, nullptr, &mSkinPipeline);
        sVk.vkDestroyShaderModule(sDevice, vert, nullptr);
        PortShader::TallyNote("vulkan", "pipeline trace_skin", made == VK_SUCCESS); // turn 1055
        if (made != VK_SUCCESS)
        {
            mSkinPipeline = VK_NULL_HANDLE;
        }
        return mSkinPipeline != VK_NULL_HANDLE;
    }

    // models.vert.glsl for a mesh that keeps its shape: a turret's turn, the lean on a ramp, a wreck's sag, the fall, the
    // size, the heading and the place. False for one the vertex stage bends (a walker, a held weapon, an open door, dents).
    static bool RigidPlace(const PortVkModels::Draw& draw, VkTransformMatrixKHR* pOut)
    {
        const float(*r)[4] = draw.mRows;
        const bool dented = r[5][2] > 0.0f && r[4][0] + r[4][1] + r[4][2] + r[4][3] + r[7][3] > 0.01f;
        if (r[2][3] > 0.5f || r[3][0] > 0.5f || fabsf(r[3][1]) > 0.0005f || dented)
        {
            return false;
        }
        const float turret = r[3][2], prone = r[1][1];
        float at[4][3]; // where the origin and the three axes' ends go
        for (int i = 0; i < 4; i++)
        {
            float x = i == 1 ? 1.0f : 0.0f, y = i == 2 ? 1.0f : 0.0f, z = i == 3 ? 1.0f : 0.0f;
            if (fabsf(turret) > 0.0005f)
            {
                const float c = cosf(turret), s = sinf(turret), dx = x - r[6][2], dz = z - r[6][3];
                x = r[6][2] + dx * c - dz * s;
                z = r[6][3] + dx * s + dz * c;
            }
            float b[3] = {x, -z, y};
            {
                const float ct = cosf(r[2][0]), st = sinf(r[2][0]), cr = cosf(r[2][1]), sr = sinf(r[2][1]);
                const float by = b[1] * ct - b[2] * st, bz = b[1] * st + b[2] * ct;
                b[1] = by;
                b[2] = -b[0] * sr + bz * cr;
                b[0] = b[0] * cr + bz * sr;
            }
            b[2] *= 1.0f - 0.17f * r[9][0];
            if (fabsf(prone) > 0.001f)
            {
                const float c = cosf(prone), s = sinf(prone);
                float lift = prone > 0.0f ? 0.052f * s - 0.004f * c
                                          : std::max(-0.020f * s - 0.004f * c, -0.052f * s - 0.240f * c);
                lift = std::max(lift, 0.0f);
                const float by = b[1] * c + b[2] * s;
                b[2] = -b[1] * s + b[2] * c + lift;
                b[1] = by;
            }
            const float c = cosf(r[1][0]), s = sinf(r[1][0]), k = r[0][3];
            at[i][0] = (b[0] * c + b[1] * s) * k + r[0][0];
            at[i][1] = (-b[0] * s + b[1] * c) * k + r[0][1];
            at[i][2] = b[2] * k + r[0][2];
        }
        for (int row = 0; row < 3; row++)
        {
            for (int c = 0; c < 3; c++)
            {
                pOut->matrix[row][c] = at[c + 1][row] - at[0][row];
            }
            pOut->matrix[row][3] = at[0][row];
        }
        return true;
    }

    // Everything of this frame: the bent meshes written and built, the rigid ones placed, the top level over it all.
    bool Record(VkCommandBuffer cmd, VkBuffer frame)
    {
        if (!EnsureSkin())
        {
            return false;
        }
        // The far sun map's casters: what stands about, in the picture or not. Without a sun map, what the picture holds.
        std::vector<const PortVkModels::Draw*> draws;
        for (int i = 0; i < PortVkModels::CasterDrawCount(); i++)
        {
            const PortVkModels::Draw* pDraw = PortVkModels::GetCasterDraw(i);
            if (pDraw && pDraw->mPass == 0) { draws.push_back(pDraw); }
        }
        const int seen = draws.empty() ? PortVkModels::DrawCount() : 0;
        for (int i = 0; i < seen; i++)
        {
            if (const PortVkModels::Draw* pDraw = PortVkModels::GetDraw(i)) { draws.push_back(pDraw); }
        }
        std::vector<Stuff> stuff;
        std::vector<VkAccelerationStructureInstanceKHR> instances;
        std::vector<Bent> bent;
        std::vector<Stuff> bentStuff;
        std::vector<unsigned char> blocks, bones;
        std::unordered_map<int, unsigned int> boneSlot;
        const unsigned int boneStride = static_cast<unsigned int>((sizeof(PortVkModels::BoneBlock) + 255) / 256 * 256);
        bones.resize(boneStride, 0);
        std::vector<VkAccelerationStructureGeometryKHR> newGeometry;
        std::vector<VkAccelerationStructureBuildRangeInfoKHR> newRanges;
        std::vector<VkAccelerationStructureBuildGeometryInfoKHR> newBuilds;
        VkDeviceSize scratchUsed = 0;
        unsigned int bentVertices = 0, bentTriangles = 0;
        auto place = [&](VkAccelerationStructureKHR handle, VkDeviceAddress address, unsigned int custom, unsigned int mask) {
            if (!handle) { return; }
            VkAccelerationStructureInstanceKHR instance = {};
            instance.transform.matrix[0][0] = instance.transform.matrix[1][1] = instance.transform.matrix[2][2] = 1.0f;
            instance.instanceCustomIndex = custom & 0xFFFFFFu;
            instance.mask = mask;
            instance.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
            instance.accelerationStructureReference = address;
            instances.push_back(instance);
        };
        for (unsigned int part = 0; part < 4; part++)
        {
            const VkAccelerationStructureKHR handle = part < 2 ? sRayScene.mBottom[part] : mHoled[part - 2].mHandle;
            place(handle, handle ? AddressOf(handle) : 0, 0x800000u | part, 1u << part);
        }
        for (const PortVkModels::Draw* pDraw : draws)
        {
            const float(*r)[4] = pDraw->mRows;
            const ShotMeshBuffers* pMesh = pDraw->mIndexCount > 0 && instances.size() + 2 < kMostInstances
                                               ? ShotMeshFor(pDraw->mModel, pDraw->mMesh)
                                               : nullptr;
            if (!pMesh || r[3][3] < 0.5f)
            {
                continue;
            }
            Stuff thing = {};
            // The paint of a body that wears its sprite, the colour of the rest; a picture of its own is taken as grey.
            const float* pColour = r[8][1] > 0.5f ? r[13] : r[7];
            const float dim = r[8][1] <= 0.5f && r[8][0] > 0.5f ? 0.5f : 1.0f;
            for (int c = 0; c < 3; c++)
            {
                thing.mColour[c] = std::min(std::max(pColour[c] * dim, 0.0f), 1.0f);
            }
            thing.mVertices = sRayScene.AddressOf(pMesh->mVertex);
            thing.mIndices = sRayScene.AddressOf(pMesh->mIndex);
            thing.mStride = 16;
            VkAccelerationStructureInstanceKHR instance = {};
            if (RigidPlace(*pDraw, &instance.transform))
            {
                const unsigned long long key = (static_cast<unsigned long long>(static_cast<unsigned int>(pDraw->mModel)) << 32) |
                                               static_cast<unsigned int>(pDraw->mMesh);
                RigidMesh& mesh = mRigid[key];
                if (!mesh.mHandle)
                {
                    std::vector<VkAccelerationStructureGeometryKHR> geometry(
                        1, Triangles(thing.mVertices, 16 * sizeof(float), pMesh->mVertexCount - 1, thing.mIndices, true));
                    std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges(1);
                    ranges[0].primitiveCount = pMesh->mIndexCount / 3;
                    VkAccelerationStructureBuildGeometryInfoKHR build;
                    const VkAccelerationStructureBuildSizesInfoKHR sizes =
                        SizeOf(&build, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, false, geometry, ranges);
                    const VkDeviceSize bytes = Aligned(sizes.accelerationStructureSize), scratch = Aligned(sizes.buildScratchSize);
                    if (bytes > kChunk || scratchUsed + scratch + 256 > kScratch ||
                        (!mBuildScratch.mBuffer && !sRayScene.Make(kScratch, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &mBuildScratch)))
                    {
                        continue;
                    }
                    if (mChunks.empty() || mChunkUsed + bytes > kChunk)
                    {
                        RayScene::Buffer chunk;
                        if (!sRayScene.Make(kChunk, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, &chunk))
                        {
                            sRayScene.Free(&chunk);
                            continue;
                        }
                        mChunks.push_back(chunk);
                        mChunkUsed = 0;
                    }
                    VkAccelerationStructureCreateInfoKHR create = {};
                    create.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
                    create.buffer = mChunks.back().mBuffer;
                    create.offset = mChunkUsed;
                    create.size = sizes.accelerationStructureSize;
                    create.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
                    if (sRayScene.mCreate(sDevice, &create, nullptr, &mesh.mHandle) != VK_SUCCESS)
                    {
                        mesh.mHandle = VK_NULL_HANDLE;
                        continue;
                    }
                    mChunkUsed += bytes;
                    mesh.mAddress = AddressOf(mesh.mHandle);
                    build.dstAccelerationStructure = mesh.mHandle;
                    build.scratchData.deviceAddress = Aligned(mBuildScratch.mAddress) + scratchUsed;
                    scratchUsed += scratch;
                    newGeometry.push_back(geometry[0]);
                    newRanges.push_back(ranges[0]);
                    newBuilds.push_back(build);
                }
                instance.instanceCustomIndex = static_cast<uint32_t>(stuff.size()) & 0x7FFFFFu;
                instance.mask = 16u;
                instance.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
                instance.accelerationStructureReference = mesh.mAddress;
                instances.push_back(instance);
                stuff.push_back(thing);
                continue;
            }
            if (bentTriangles + pMesh->mIndexCount / 3 > kMostBent)
            {
                continue;
            }
            Bent one = {pMesh, bentVertices, static_cast<unsigned int>(bent.size()) * kBlockStride, 0};
            blocks.resize(blocks.size() + kBlockStride, 0);
            WriteModelBlock(&blocks[one.mBlock], *pDraw);
            if (pDraw->mBoneIndex >= 0)
            {
                auto slot = boneSlot.find(pDraw->mBoneIndex);
                if (slot == boneSlot.end())
                {
                    const float* pBones = PortVkModels::GetDrawBones(pDraw->mBoneIndex);
                    slot = boneSlot.emplace(pDraw->mBoneIndex, static_cast<unsigned int>(bones.size())).first;
                    bones.resize(bones.size() + boneStride, 0);
                    if (pBones) { WriteBoneBlock(&bones[slot->second], pBones); }
                }
                one.mBones = slot->second;
            }
            bent.push_back(one);
            thing.mStride = 3;
            bentStuff.push_back(thing);
            bentVertices += pMesh->mVertexCount;
            bentTriangles += pMesh->mIndexCount / 3;
        }
        const VkPipelineStageFlags builds = VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        const VkPipelineStageFlags compute = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        if (!newBuilds.empty())
        {
            std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> pRanges(newBuilds.size());
            for (size_t i = 0; i < newBuilds.size(); i++)
            {
                newBuilds[i].pGeometries = &newGeometry[i];
                pRanges[i] = &newRanges[i];
            }
            sRayScene.mBuild(cmd, static_cast<uint32_t>(newBuilds.size()), &newBuilds[0], &pRanges[0]);
        }
        if (!bent.empty())
        {
            if (!Grow(&mBentVertices, &mBentVertexBytes, static_cast<VkDeviceSize>(bentVertices) * 12,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR) ||
                !Fill(&mBlocks, &blocks[0], blocks.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) ||
                !Fill(&mBones, &bones[0], bones.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT))
            {
                return false;
            }
            const VkDescriptorBufferInfo infos[3] = {{frame, 0, VK_WHOLE_SIZE},
                                                     {mBlocks.mBuffer, 0, sizeof(PortVkModels::Block)},
                                                     {mBones.mBuffer, 0, sizeof(PortVkModels::BoneBlock)}};
            VkWriteDescriptorSet writes[3] = {};
            for (uint32_t i = 0; i < 3; i++)
            {
                writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[i].dstSet = mSkinSet;
                writes[i].dstBinding = i == 0 ? 0 : i == 1 ? 13 : 15;
                writes[i].descriptorCount = 1;
                writes[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
                writes[i].pBufferInfo = &infos[i];
            }
            sVk.vkUpdateDescriptorSets(sDevice, 3, writes, 0, nullptr);
            VkRenderPassBeginInfo begin = {};
            begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
            begin.renderPass = mSkinPass;
            begin.framebuffer = mSkinTarget;
            begin.renderArea.extent = {1, 1};
            sVk.vkCmdBeginRenderPass(cmd, &begin, VK_SUBPASS_CONTENTS_INLINE);
            sVk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mSkinPipeline);
            std::vector<VkAccelerationStructureGeometryKHR> geometry;
            std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges;
            for (size_t i = 0; i < bent.size(); i++)
            {
                const uint32_t offsets[2] = {bent[i].mBlock, bent[i].mBones};
                sVk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mSkinLayout, 0, 1, &mSkinSet, 2, offsets);
                const VkDeviceSize none = 0;
                sVk.vkCmdBindVertexBuffers(cmd, 0, 1, &bent[i].mMesh->mVertex, &none);
                uint32_t rows[3];
                memcpy(rows, &mBentVertices.mAddress, 8);
                rows[2] = bent[i].mFirstVertex;
                sVk.vkCmdPushConstants(cmd, mSkinLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 12, rows);
                sVk.vkCmdDraw(cmd, bent[i].mMesh->mVertexCount, 1, 0, 0);
                const VkDeviceAddress at = mBentVertices.mAddress + static_cast<VkDeviceAddress>(bent[i].mFirstVertex) * 12;
                bentStuff[i].mVertices = at;
                geometry.push_back(Triangles(at, 12, bent[i].mMesh->mVertexCount - 1, bentStuff[i].mIndices, true));
                ranges.push_back({bent[i].mMesh->mIndexCount / 3, 0, 0, 0});
            }
            sVk.vkCmdEndRenderPass(cmd);
            RayScene::Barrier(cmd, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, builds | compute,
                              VK_ACCESS_SHADER_READ_BIT);
            // Turn 1130: the same meshes in the same order as last frame only moved, so their tree is fitted to where they are
            // now; it is built anew when the crowd changes and every eighth frame, or it would grow loose.
            std::vector<std::pair<const void*, unsigned int>> crowd(bent.size() * 2);
            for (size_t i = 0; i < bent.size(); i++)
            {
                crowd[i * 2] = {bent[i].mMesh, bent[i].mMesh->mIndexCount};
                crowd[i * 2 + 1] = {bent[i].mMesh, bent[i].mMesh->mVertexCount};
            }
            const char* pRefit = getenv("REG2_3D_PATHREFIT");
            const bool keeps = !(pRefit && *pRefit && atoi(pRefit) == 0);
            const bool refit = keeps && mKept && crowd == mCrowd && ++mRefits < 8;
            mKept = keeps;
            mCrowd.swap(crowd);
            mRefits = refit ? mRefits : 0;
            mRefitted += refit ? 1 : 0;
            if (!Build(cmd, &mBent, &mBentScratch, &mBentScratchBytes, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, true,
                       geometry, ranges, keeps, refit))
            {
                return false;
            }
            place(mBent.mHandle, AddressOf(mBent.mHandle), static_cast<unsigned int>(stuff.size()), 16u);
            stuff.insert(stuff.end(), bentStuff.begin(), bentStuff.end());
        }
        if (stuff.empty()) { stuff.push_back(Stuff()); }
        if (instances.empty() || !Fill(&mStuff, &stuff[0], stuff.size() * sizeof(Stuff), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) ||
            !Fill(&mInstances, &instances[0], instances.size() * sizeof(instances[0]),
                  VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT))
        {
            return false;
        }
        RayScene::Barrier(cmd, builds, VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, builds,
                          VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR);
        std::vector<VkAccelerationStructureGeometryKHR> geometry(1);
        geometry[0] = VkAccelerationStructureGeometryKHR();
        geometry[0].sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
        geometry[0].geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        geometry[0].geometry.instances = VkAccelerationStructureGeometryInstancesDataKHR();
        geometry[0].geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
        geometry[0].geometry.instances.data.deviceAddress = sRayScene.AddressOf(mInstances.mBuffer);
        std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges(1);
        ranges[0].primitiveCount = static_cast<uint32_t>(instances.size());
        if (!Build(cmd, &mTop, &mTopScratch, &mTopScratchBytes, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, true, geometry,
                   ranges))
        {
            return false;
        }
        RayScene::Barrier(cmd, builds, VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, compute,
                          VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_SHADER_READ_BIT);
        static int sSaid;
        if (getenv("REG2_3D_VKGPU") && sSaid++ % 60 == 0)
        {
            fprintf(stderr, "[vk3d] traced scene: %d refits, ", std::exchange(mRefitted, 0));
            fprintf(stderr, "%zu draws, %zu instances, %zu new meshes, %zu bent (%u triangles), %zu MB of meshes\n",
                    draws.size(), instances.size(), newBuilds.size(), bent.size(), bentTriangles, mChunks.size() * (kChunk >> 20));
        }
        return true;
    }
};
TraceScene sTraceScene;

void DestroyTracedScene() { sTraceScene.Destroy(); }

// One cached shot's pictures and programs.
struct TracePass
{
    enum { kRaw, kRawB, kLamps, kMirror, kPlace0, kPlace1, kNow0, kNow1, kNowB0, kNowB1, kTmp, kTmpB, kImages };
    static const int kBindings = 25;
    VkImage mImage[kImages] = {}, mArt = VK_NULL_HANDLE, mNormal = VK_NULL_HANDLE;
    GpuMemory mMemory[kImages] = {}, mArtMemory = VK_NULL_HANDLE, mNormalMemory = VK_NULL_HANDLE;
    VkImageView mView[kImages] = {}, mArtView = VK_NULL_HANDLE, mNormalView = VK_NULL_HANDLE;
    VkDescriptorSetLayout mSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout mLayout = VK_NULL_HANDLE;
    VkDescriptorPool mPool = VK_NULL_HANDLE;
    VkDescriptorSet mSet = VK_NULL_HANDLE;
    VkPipeline mPipeline[2] = {}; // trace, blur
    unsigned int mWidth = 0, mHeight = 0, mFrames = 0;
    float mPast[4][4] = {}; // the last frame's camera, as the shaders take it

    void Destroy()
    {
        for (int i = 0; i < kImages; i++)
        {
            if (mView[i]) { sVk.vkDestroyImageView(sDevice, mView[i], nullptr); }
            if (mImage[i]) { sVk.vkDestroyImage(sDevice, mImage[i], nullptr); }
            if (mMemory[i]) { FreeMemory(mMemory[i]); }
        }
        if (mArtView) { sVk.vkDestroyImageView(sDevice, mArtView, nullptr); }
        if (mArt) { sVk.vkDestroyImage(sDevice, mArt, nullptr); }
        if (mArtMemory) { FreeMemory(mArtMemory); }
        if (mNormalView) { sVk.vkDestroyImageView(sDevice, mNormalView, nullptr); }
        if (mNormal) { sVk.vkDestroyImage(sDevice, mNormal, nullptr); }
        if (mNormalMemory) { FreeMemory(mNormalMemory); }
        for (VkPipeline pipeline : mPipeline)
        {
            if (pipeline) { sVk.vkDestroyPipeline(sDevice, pipeline, nullptr); }
        }
        if (mPool) { sVk.vkDestroyDescriptorPool(sDevice, mPool, nullptr); }
        if (mLayout) { sVk.vkDestroyPipelineLayout(sDevice, mLayout, nullptr); }
        if (mSetLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mSetLayout, nullptr); }
    }

    static VkDescriptorType Type(int binding)
    {
        switch (binding)
        {
            case 0: case 7: case 8: return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            case 9: return VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
            case 10: case 11: return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            default: return binding < 12 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        }
    }

    // The two extra pictures of the world pass, then everything of its own.
    bool Create(int width, int height)
    {
        mWidth = static_cast<unsigned int>(width);
        mHeight = static_cast<unsigned int>(height);
        const VkImageUsageFlags drawn = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        if (!CreateImage(mWidth, mHeight, VK_FORMAT_R8G8B8A8_UNORM, drawn, VK_IMAGE_ASPECT_COLOR_BIT, &mArt, &mArtMemory, &mArtView) ||
            !CreateImage(mWidth, mHeight, VK_FORMAT_R16G16B16A16_SFLOAT, drawn, VK_IMAGE_ASPECT_COLOR_BIT, &mNormal, &mNormalMemory,
                         &mNormalView))
        {
            return false;
        }
        for (int i = 0; i < kImages; i++)
        {
            if (!CreateImage(mWidth, mHeight, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                             &mImage[i], &mMemory[i], &mView[i]))
            {
                return false;
            }
        }
        VkDescriptorSetLayoutBinding bindings[kBindings] = {};
        for (int i = 0; i < kBindings; i++)
        {
            bindings[i] = {static_cast<uint32_t>(i), Type(i), 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        }
        VkDescriptorSetLayoutCreateInfo setInfo = {};
        setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        setInfo.bindingCount = kBindings;
        setInfo.pBindings = bindings;
        const VkDescriptorPoolSize sizes[5] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 3},
                                               {VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1},
                                               {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2},
                                               {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6},
                                               {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 13}};
        VkDescriptorPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 1;
        poolInfo.poolSizeCount = 5;
        poolInfo.pPoolSizes = sizes;
        if (sVk.vkCreateDescriptorSetLayout(sDevice, &setInfo, nullptr, &mSetLayout) != VK_SUCCESS ||
            sVk.vkCreateDescriptorPool(sDevice, &poolInfo, nullptr, &mPool) != VK_SUCCESS)
        {
            return false;
        }
        VkPushConstantRange push = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 80};
        VkPipelineLayoutCreateInfo layoutInfo = {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &mSetLayout;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &push;
        VkDescriptorSetAllocateInfo allocate = {};
        allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate.descriptorPool = mPool;
        allocate.descriptorSetCount = 1;
        allocate.pSetLayouts = &mSetLayout;
        if (sVk.vkCreatePipelineLayout(sDevice, &layoutInfo, nullptr, &mLayout) != VK_SUCCESS ||
            sVk.vkAllocateDescriptorSets(sDevice, &allocate, &mSet) != VK_SUCCESS)
        {
            return false;
        }
        for (int i = 0; i < 2; i++)
        {
            const VkShaderModule module = i == 0 ? ShaderModule("trace_rt.comp", kTraceRtCompSpv)
                                                 : ShaderModule("trace_blur.comp", kTraceBlurCompSpv);
            VkComputePipelineCreateInfo info = {};
            info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            info.stage.module = module;
            info.stage.pName = "main";
            info.layout = mLayout;
            const bool made = module && sVk.vkCreateComputePipelines(sDevice, VK_NULL_HANDLE, 1, &info, nullptr,
                                                                     &mPipeline[i]) == VK_SUCCESS;
            if (module) { sVk.vkDestroyShaderModule(sDevice, module, nullptr); }
            PortShader::TallyNote("vulkan", i == 0 ? "pipeline trace_rt" : "pipeline trace_blur", made); // turn 1055
            if (!made)
            {
                mPipeline[i] = VK_NULL_HANDLE;
                return false;
            }
        }
        return true;
    }

    struct Inputs
    {
        VkBuffer mFrame, mDyn, mLamps, mVertices;
        VkDescriptorImageInfo mDepth, mAoSides, mAoUp;
        VkSampler mNearest;
        VkImage mColour;
        VkImageView mColourView;
    };

    // The colour comes in as the world pass left it (transfer source) and leaves readable by the gather and the post pass.
    // False: the light could not be traced, and the picture has none.
    bool Record(VkCommandBuffer cmd, const Inputs& in, const float frame[PortPass3D::kWorldFrameRows][4], bool fromAbove)
    {
        const VkPipelineStageFlags compute = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        const VkPipelineStageFlags drawn = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        if (!sTraceScene.EnsureWorld(cmd, in.mVertices) || !sTraceScene.Record(cmd, in.mFrame))
        {
            return false;
        }
        for (int i = 0; mFrames == 0 && i < kImages; i++)
        {
            CmdTransition(cmd, mImage[i], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, compute, VK_ACCESS_SHADER_WRITE_BIT);
        }
        for (VkImage image : {mArt, mNormal})
        {
            CmdTransition(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, drawn, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, compute,
                          VK_ACCESS_SHADER_READ_BIT);
        }
        CmdTransition(cmd, in.mColour, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      VK_IMAGE_LAYOUT_GENERAL, drawn, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, compute,
                      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        const int now = static_cast<int>(mFrames & 1u);
        auto stamp = [&](uint32_t index) {
            if (sGpuTimeOn && sGpuPool) { sVk.vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, sGpuPool, index); }
        };
        stamp(8);
        const VkImageLayout readable = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo images[kBindings] = {};
        images[1] = in.mDepth;
        images[2] = {in.mNearest, mArtView, readable};
        images[3] = {in.mNearest, mNormalView, readable};
        images[4] = {sTraceScene.mTileSampler, sTraceScene.mTileView, readable};
        images[5] = in.mAoSides;
        images[6] = in.mAoUp;
        const int own[kBindings - 12] = {kRaw,        kRawB,           kLamps,     kMirror,     kPlace0 + now, kNow1 - now, kNowB1 - now,
                                         kPlace1 - now, kNow0 + now, kNowB0 + now, -1, kTmp, kTmpB};
        for (int i = 12; i < kBindings; i++)
        {
            images[i] = {VK_NULL_HANDLE, own[i - 12] < 0 ? in.mColourView : mView[own[i - 12]], VK_IMAGE_LAYOUT_GENERAL};
        }
        VkDescriptorBufferInfo buffers[12] = {};
        buffers[0] = {in.mFrame, 0, VK_WHOLE_SIZE};
        buffers[7] = {in.mDyn, 0, VK_WHOLE_SIZE};
        buffers[8] = {in.mLamps, 0, VK_WHOLE_SIZE};
        buffers[10] = {sTraceScene.mStuff.mBuffer, 0, VK_WHOLE_SIZE};
        buffers[11] = {sTraceScene.mWorld.mBuffer, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSetAccelerationStructureKHR scene = {};
        scene.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
        scene.accelerationStructureCount = 1;
        scene.pAccelerationStructures = &sTraceScene.mTop.mHandle;
        VkWriteDescriptorSet writes[kBindings] = {};
        for (int i = 0; i < kBindings; i++)
        {
            writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[i].dstSet = mSet;
            writes[i].dstBinding = static_cast<uint32_t>(i);
            writes[i].descriptorCount = 1;
            writes[i].descriptorType = Type(i);
            writes[i].pImageInfo = &images[i];
            writes[i].pBufferInfo = i < 12 ? &buffers[i] : nullptr;
            writes[i].pNext = i == 9 ? &scene : nullptr;
        }
        sVk.vkUpdateDescriptorSets(sDevice, kBindings, writes, 0, nullptr);

        struct Rows
        {
            uint32_t mWhat[4];
            float mPast[4][4];
        } rows = {};
        const VkDeviceAddress vertices = sRayScene.AddressOf(in.mVertices);
        memcpy(rows.mWhat, &vertices, sizeof(vertices));
        rows.mWhat[2] = mFrames;
        rows.mWhat[3] = fromAbove ? 1u | 4u | 16u : 31u; // from above the faces only the 3D view adds are not there
        memcpy(rows.mPast, mPast, sizeof(mPast));
        static const int sBounces = [] {
            const char* pEnv = getenv("REG2_3D_PATHBOUNCES");
            const int n = pEnv && *pEnv ? atoi(pEnv) : 2;
            return n < 1 ? 1 : n > 8 ? 8 : n;
        }();
        const char* pLook = getenv("REG2_3D_PATHVIEW");
        rows.mPast[0][3] = static_cast<float>(sBounces);
        rows.mPast[1][3] = static_cast<float>(mWidth);
        rows.mPast[2][3] = static_cast<float>(mHeight);
        rows.mPast[3][3] = pLook ? static_cast<float>(atoi(pLook)) : 0.0f;
        sVk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLayout, 0, 1, &mSet, 0, nullptr);
        // Turn 1130: the light from round the corner by a quarter of the pixels a frame, a different one each time; the sun's
        // and the lamps' shadows and the mirrors stay everyone's own. REG2_3D_PATHQUARTER=0 traces them all, as before.
        const char* pQuarter = getenv("REG2_3D_PATHQUARTER");
        const bool quarter = !(pQuarter && *pQuarter && atoi(pQuarter) == 0);
        const uint32_t mask = rows.mWhat[3];
        rows.mWhat[3] = mask | (quarter ? 64u : 0u);
        for (int step = -1; step <= 6; step++)
        {
            if (step <= 0) { sVk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mPipeline[step + 1]); }
            if (step >= 0)
            {
                rows.mWhat[0] = mFrames == 0 ? 1u : 0u; // nothing gathered yet
                rows.mWhat[1] = quarter ? 1u : 0u;
                rows.mWhat[3] = static_cast<uint32_t>(step);
            }
            sVk.vkCmdPushConstants(cmd, mLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(rows), &rows);
            sVk.vkCmdDispatch(cmd, (mWidth + 7) / 8, (mHeight + 7) / 8, 1);
            RayScene::Barrier(cmd, compute, VK_ACCESS_SHADER_WRITE_BIT, compute, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
            if (step == -1 && quarter)
            {
                rows.mWhat[3] = mask | 32u;
                sVk.vkCmdPushConstants(cmd, mLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(rows), &rows);
                sVk.vkCmdDispatch(cmd, (mWidth / 2 + 8) / 8, (mHeight / 2 + 8) / 8, 1);
                RayScene::Barrier(cmd, compute, VK_ACCESS_SHADER_WRITE_BIT, compute, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
            }
            if (step == -1) { stamp(9); }
        }
        stamp(10);
        CmdTransition(cmd, in.mColour, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_GENERAL, readable, compute,
                      VK_ACCESS_SHADER_WRITE_BIT, compute | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        // This camera is the next frame's past: the right and up rows over the half extents of the view.
        const float tanY = frame[1][3], tanX = tanY * frame[2][3];
        for (int c = 0; c < 3; c++)
        {
            mPast[0][c] = frame[0][c];
            mPast[1][c] = frame[1][c] / tanX;
            mPast[2][c] = frame[2][c] / tanY;
            mPast[3][c] = frame[3][c];
        }
        mFrames++;
        return true;
    }
};
#else
struct TracePass
{
    void Destroy() {}
};
void DestroyTracedScene() {}
#endif

void DestroyTracePass(TracePass* pPass)
{
    if (pPass)
    {
        pPass->Destroy();
        delete pPass;
    }
}
