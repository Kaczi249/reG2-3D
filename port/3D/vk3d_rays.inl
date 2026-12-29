// Turn 1004: the static world as a ray tracing scene, for the light gather's ray queries (vulkan3d/gather_rays.glsl).
// Built on the GPU straight from the world pass's own vertex buffer, once per bake: one bottom level for the level the
// game draws and one for the faces only the 3D view adds (the top-down picture leaves them out: the instance masks 1
// and 2). Tiles with holes and the water let the light through, so they stay out. Included by vk3d.cpp inside its
// namespace. A device without the extensions, or a build that fails, leaves mTop null and the gather its screen-space
// form.
#if defined(VK_KHR_ray_query) && !defined(__ANDROID__)
#define REG2_VK_RAYS 1
const char* const kRayExtensions[] = {
    VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME, VK_KHR_RAY_QUERY_EXTENSION_NAME,
    VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME, VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME,
    VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME, VK_KHR_SPIRV_1_4_EXTENSION_NAME,
    VK_KHR_SHADER_FLOAT_CONTROLS_EXTENSION_NAME};
const unsigned int kRayExtensionCount = sizeof(kRayExtensions) / sizeof(kRayExtensions[0]);

struct RayScene
{
    struct Buffer
    {
        VkBuffer mBuffer = VK_NULL_HANDLE;
        GpuMemory mMemory = VK_NULL_HANDLE;
        VkDeviceAddress mAddress = 0;
    };
    PFN_vkCreateAccelerationStructureKHR mCreate = nullptr;
    PFN_vkDestroyAccelerationStructureKHR mDestroy = nullptr;
    PFN_vkCmdBuildAccelerationStructuresKHR mBuild = nullptr;
    PFN_vkGetAccelerationStructureBuildSizesKHR mSizes = nullptr;
    PFN_vkGetAccelerationStructureDeviceAddressKHR mAddressOf = nullptr;
    PFN_vkGetBufferDeviceAddressKHR mBufferAddress = nullptr;
    VkAccelerationStructureKHR mBottom[2] = {};
    VkAccelerationStructureKHR mTop = VK_NULL_HANDLE;
    Buffer mStore[3], mScratch[3], mInstances;
    unsigned int mGeneration = ~0u;
    unsigned int mPatchVersion = 0; // the patches of the bake it was built with (PortWorld3D::Patch)
    std::vector<uint32_t> mFirstTriangle[2]; // turn 1011: where each part's geometries begin in the vertex buffer

    bool Load()
    {
        auto get = [](const char* pName) { return sVk.vkGetDeviceProcAddr(sDevice, pName); };
        mCreate = reinterpret_cast<PFN_vkCreateAccelerationStructureKHR>(get("vkCreateAccelerationStructureKHR"));
        mDestroy = reinterpret_cast<PFN_vkDestroyAccelerationStructureKHR>(get("vkDestroyAccelerationStructureKHR"));
        mBuild = reinterpret_cast<PFN_vkCmdBuildAccelerationStructuresKHR>(get("vkCmdBuildAccelerationStructuresKHR"));
        mSizes = reinterpret_cast<PFN_vkGetAccelerationStructureBuildSizesKHR>(
            get("vkGetAccelerationStructureBuildSizesKHR"));
        mAddressOf = reinterpret_cast<PFN_vkGetAccelerationStructureDeviceAddressKHR>(
            get("vkGetAccelerationStructureDeviceAddressKHR"));
        mBufferAddress = reinterpret_cast<PFN_vkGetBufferDeviceAddressKHR>(get("vkGetBufferDeviceAddressKHR"));
        return mCreate && mDestroy && mBuild && mSizes && mAddressOf && mBufferAddress;
    }

    VkDeviceAddress AddressOf(VkBuffer buffer) const
    {
        VkBufferDeviceAddressInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
        info.buffer = buffer;
        return mBufferAddress(sDevice, &info);
    }

    void Free(Buffer* pBuffer)
    {
        if (pBuffer->mBuffer) { sVk.vkDestroyBuffer(sDevice, pBuffer->mBuffer, nullptr); }
        if (pBuffer->mMemory) { FreeMemory(pBuffer->mMemory); }
        *pBuffer = Buffer();
    }

    bool Make(VkDeviceSize bytes, VkBufferUsageFlags usage, Buffer* pOut)
    {
        VkBufferCreateInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = bytes;
        info.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        if (sVk.vkCreateBuffer(sDevice, &info, nullptr, &pOut->mBuffer) != VK_SUCCESS)
        {
            return false;
        }
        VkMemoryRequirements need = {};
        sVk.vkGetBufferMemoryRequirements(sDevice, pOut->mBuffer, &need);
        VkMemoryAllocateFlagsInfo flags = {};
        flags.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
        flags.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        VkMemoryAllocateInfo allocate = {};
        allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocate.pNext = &flags;
        allocate.allocationSize = need.size;
        allocate.memoryTypeIndex = MemoryType(need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (allocate.memoryTypeIndex == 0xFFFFFFFFu ||
            !AllocateMemory(need, allocate, false, &pOut->mMemory) ||
            BindBufferMemory(pOut->mBuffer, pOut->mMemory) != VK_SUCCESS)
        {
            return false;
        }
        pOut->mAddress = AddressOf(pOut->mBuffer);
        return true;
    }

    // The device is idle or gone from the old scene's shots when this runs (as with the world's vertex buffer).
    void Destroy()
    {
        for (int i = 0; i < 2; i++)
        {
            if (mBottom[i]) { mDestroy(sDevice, mBottom[i], nullptr); }
            mBottom[i] = VK_NULL_HANDLE;
        }
        if (mTop) { mDestroy(sDevice, mTop, nullptr); }
        mTop = VK_NULL_HANDLE;
        for (int i = 0; i < 3; i++)
        {
            Free(&mStore[i]);
            Free(&mScratch[i]);
        }
        Free(&mInstances);
        mGeneration = ~0u;
    }

    // One structure: its size, its buffers, its build recorded into `cmd`.
    bool Record(VkCommandBuffer cmd, int slot, VkAccelerationStructureTypeKHR type,
                const std::vector<VkAccelerationStructureGeometryKHR>& geometry,
                const std::vector<VkAccelerationStructureBuildRangeInfoKHR>& ranges, VkAccelerationStructureKHR* pOut)
    {
        std::vector<uint32_t> counts(ranges.size());
        for (size_t i = 0; i < ranges.size(); i++)
        {
            counts[i] = ranges[i].primitiveCount;
        }
        VkAccelerationStructureBuildGeometryInfoKHR build = {};
        build.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
        build.type = type;
        build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        build.geometryCount = static_cast<uint32_t>(geometry.size());
        build.pGeometries = &geometry[0];
        VkAccelerationStructureBuildSizesInfoKHR sizes = {};
        sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
        mSizes(sDevice, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &build, &counts[0], &sizes);
        // 256 is the largest scratch alignment a device may ask for.
        if (!Make(sizes.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
                  &mStore[slot]) ||
            !Make(sizes.buildScratchSize + 256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &mScratch[slot]))
        {
            return false;
        }
        VkAccelerationStructureCreateInfoKHR create = {};
        create.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
        create.buffer = mStore[slot].mBuffer;
        create.size = sizes.accelerationStructureSize;
        create.type = type;
        if (mCreate(sDevice, &create, nullptr, pOut) != VK_SUCCESS)
        {
            *pOut = VK_NULL_HANDLE;
            return false;
        }
        build.dstAccelerationStructure = *pOut;
        build.scratchData.deviceAddress = (mScratch[slot].mAddress + 255) & ~static_cast<VkDeviceAddress>(255);
        const VkAccelerationStructureBuildRangeInfoKHR* pRanges = &ranges[0];
        mBuild(cmd, 1, &build, &pRanges);
        return true;
    }

    static void Barrier(VkCommandBuffer cmd, VkPipelineStageFlags src, VkAccessFlags from, VkPipelineStageFlags dst,
                        VkAccessFlags to)
    {
        VkMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = from;
        barrier.dstAccessMask = to;
        sVk.vkCmdPipelineBarrier(cmd, src, dst, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    }

    bool Ensure(VkCommandBuffer cmd, VkBuffer vertices, const std::vector<PortWorld3D::VulkanBatch>& batches,
                const std::vector<unsigned int>& first)
    {
        const unsigned int generation = PortWorld3D::VulkanGeneration();
        if (mGeneration == generation && mPatchVersion == PortWorld3D::VulkanPatchVersion())
        {
            return mTop != VK_NULL_HANDLE; // built, or already found impossible for this bake
        }
        sVk.vkDeviceWaitIdle(sDevice);
        Destroy();
        mGeneration = generation;
        mPatchVersion = PortWorld3D::VulkanPatchVersion();
        const VkDeviceAddress vertexAddress = AddressOf(vertices);
        std::vector<VkAccelerationStructureInstanceKHR> instances;
        unsigned int triangles = 0;
        for (int part = 0; part < 2; part++)
        {
            std::vector<VkAccelerationStructureGeometryKHR> geometry;
            std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges;
            unsigned int end = ~0u;
            mFirstTriangle[part].clear();
            for (size_t i = 0; i < batches.size(); i++)
            {
                const PortWorld3D::VulkanBatch& batch = batches[i];
                if (batch.mVertexCount < 3 || batch.mAlpha || batch.mWater || batch.mBake != (part == 1))
                {
                    continue;
                }
                const uint32_t count = static_cast<uint32_t>(batch.mVertexCount / 3);
                triangles += count;
                if (first[i] == end)
                {
                    ranges.back().primitiveCount += count; // the batches lie one after another: one range
                }
                else
                {
                    VkAccelerationStructureGeometryKHR g = {};
                    g.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
                    g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
                    g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
                    g.geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
                    g.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
                    g.geometry.triangles.vertexData.deviceAddress =
                        vertexAddress + static_cast<VkDeviceAddress>(first[i]) * sizeof(PortWorld3D::VulkanVertex);
                    g.geometry.triangles.vertexStride = sizeof(PortWorld3D::VulkanVertex);
                    g.geometry.triangles.indexType = VK_INDEX_TYPE_NONE_KHR;
                    geometry.push_back(g);
                    mFirstTriangle[part].push_back(first[i] / 3);
                    VkAccelerationStructureBuildRangeInfoKHR range = {};
                    range.primitiveCount = count;
                    ranges.push_back(range);
                }
                end = first[i] + count * 3;
            }
            for (size_t i = 0; i < geometry.size(); i++)
            {
                geometry[i].geometry.triangles.maxVertex = ranges[i].primitiveCount * 3 - 1;
            }
            if (geometry.empty())
            {
                continue;
            }
            if (!Record(cmd, part, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, geometry, ranges, &mBottom[part]))
            {
                Log("no ray scene: its world part failed");
                return false;
            }
            VkAccelerationStructureDeviceAddressInfoKHR where = {};
            where.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
            where.accelerationStructure = mBottom[part];
            VkAccelerationStructureInstanceKHR instance = {};
            instance.transform.matrix[0][0] = instance.transform.matrix[1][1] = instance.transform.matrix[2][2] = 1.0f;
            instance.mask = part == 0 ? 1u : 2u;
            instance.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
            instance.accelerationStructureReference = mAddressOf(sDevice, &where);
            instances.push_back(instance);
        }
        if (instances.empty() ||
            !Make(instances.size() * sizeof(instances[0]),
                  VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  &mInstances))
        {
            return false;
        }
        const VkPipelineStageFlags builds = VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        sVk.vkCmdUpdateBuffer(cmd, mInstances.mBuffer, 0, instances.size() * sizeof(instances[0]), &instances[0]);
        Barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT | builds,
                VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, builds,
                VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_SHADER_READ_BIT);
        std::vector<VkAccelerationStructureGeometryKHR> geometry(1);
        geometry[0] = VkAccelerationStructureGeometryKHR();
        geometry[0].sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
        geometry[0].geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        geometry[0].geometry.instances = VkAccelerationStructureGeometryInstancesDataKHR();
        geometry[0].geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
        geometry[0].geometry.instances.data.deviceAddress = mInstances.mAddress;
        std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges(1);
        ranges[0] = VkAccelerationStructureBuildRangeInfoKHR();
        ranges[0].primitiveCount = static_cast<uint32_t>(instances.size());
        if (!Record(cmd, 2, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, geometry, ranges, &mTop))
        {
            Log("no ray scene: its top level failed");
            return false;
        }
        Barrier(cmd, builds, VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
        fprintf(stderr, "[vk3d] ray scene: %u triangles\n", triangles);
        return true;
    }
};
RayScene sRayScene;
#endif
bool sRaysAvailable; // the device was created with the ray query extensions
