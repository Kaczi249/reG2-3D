// Turn 1089: the clouds of the Vulkan path, two compute passes (included by vk3d.cpp): their shadow on the ground ahead
// of the colour pass (vulkan3d/cloud_map.comp.glsl, read by every lit pixel) and the clouds of the sky in a picture of
// a third of the frame (vulkan3d/sky_clouds.comp.glsl, laid over the sky by sky_front.frag). Since turn 1154 the second
// comes after the opaque world, whose depth tells it where no sky is seen. The OpenGL path does the same with two small
// framebuffers (pass3d.cpp, DrawClouds and DrawCloudMap).
struct CloudPass
{
    static const unsigned int kMapSize = 512;
    VkImage mImage[2] = {}; // 0 the shadow map, 1 the sky's clouds
    GpuMemory mMemory[2] = {};
    VkImageView mView[2] = {};
    VkSampler mSampler = VK_NULL_HANDLE;
    VkSampler mNearest = VK_NULL_HANDLE; // the scene's depth
    VkDescriptorSetLayout mWriteLayout = VK_NULL_HANDLE; // 0 the frame, 1 2 the two pictures as images, 3 the depth
    VkDescriptorSetLayout mReadLayout = VK_NULL_HANDLE;  // 3 4 the two pictures as textures
    VkPipelineLayout mLayout = VK_NULL_HANDLE;
    VkPipeline mPipeline[2] = {};
    VkDescriptorPool mPool = VK_NULL_HANDLE;
    VkDescriptorSet mWriteSet[2] = {}, mReadSet = VK_NULL_HANDLE; // the last shot may still be with the card
    int mNow = 0;                                                   // this shot's write set
    unsigned int mWidth = 0, mHeight = 0;
    bool mFresh = true;
    float mAt[2] = {};
    float mDrawn[5] = {-1e9f, 0.0f, 0.0f, 0.0f, 0.0f};

    void Destroy()
    {
        for (int i = 0; i < 2; i++)
        {
            if (mPipeline[i]) { sVk.vkDestroyPipeline(sDevice, mPipeline[i], nullptr); }
            if (mView[i]) { sVk.vkDestroyImageView(sDevice, mView[i], nullptr); }
            if (mImage[i]) { sVk.vkDestroyImage(sDevice, mImage[i], nullptr); }
            if (mMemory[i]) { FreeMemory(mMemory[i]); }
        }
        if (mPool) { sVk.vkDestroyDescriptorPool(sDevice, mPool, nullptr); }
        if (mLayout) { sVk.vkDestroyPipelineLayout(sDevice, mLayout, nullptr); }
        if (mWriteLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mWriteLayout, nullptr); }
        if (mReadLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mReadLayout, nullptr); }
        if (mSampler) { sVk.vkDestroySampler(sDevice, mSampler, nullptr); }
        if (mNearest) { sVk.vkDestroySampler(sDevice, mNearest, nullptr); }
    }

    // `sceneDepth`: the world's depth as a colour picture (R32_SFLOAT), what the clouds of the sky are cut by.
    bool Create(int width, int height, float scale, VkImageView sceneDepth)
    {
        mWidth = static_cast<unsigned int>(static_cast<float>(width) * scale) + 1;
        mHeight = static_cast<unsigned int>(static_cast<float>(height) * scale) + 1;
        const VkImageUsageFlags usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        if (!CreateImage(kMapSize, kMapSize, VK_FORMAT_R8G8B8A8_UNORM, usage, VK_IMAGE_ASPECT_COLOR_BIT, &mImage[0],
                         &mMemory[0], &mView[0]) ||
            !CreateImage(mWidth, mHeight, VK_FORMAT_R16G16B16A16_SFLOAT, usage, VK_IMAGE_ASPECT_COLOR_BIT, &mImage[1],
                         &mMemory[1], &mView[1]))
        {
            Log("the clouds' images failed");
            return false;
        }
        VkSamplerCreateInfo samplerInfo = {};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.addressModeU = samplerInfo.addressModeV = samplerInfo.addressModeW =
            VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VkSamplerCreateInfo nearestInfo = samplerInfo;
        nearestInfo.magFilter = nearestInfo.minFilter = VK_FILTER_NEAREST;
        VkDescriptorSetLayoutBinding write[4] = {}, read[2] = {};
        for (uint32_t i = 0; i < 4; i++)
        {
            write[i].binding = i;
            write[i].descriptorType = i == 0   ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                      : i == 3 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                                               : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            write[i].descriptorCount = 1;
            write[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        for (uint32_t i = 0; i < 2; i++)
        {
            read[i].binding = 3 + i;
            read[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            read[i].descriptorCount = 1;
            read[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo writeInfo = {};
        writeInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        writeInfo.bindingCount = 4;
        writeInfo.pBindings = write;
        VkDescriptorSetLayoutCreateInfo readInfo = writeInfo;
        readInfo.bindingCount = 2;
        readInfo.pBindings = read;
        VkDescriptorPoolSize sizes[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4},
                                         {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4}};
        VkDescriptorPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 3;
        poolInfo.poolSizeCount = 3;
        poolInfo.pPoolSizes = sizes;
        if (sVk.vkCreateSampler(sDevice, &samplerInfo, nullptr, &mSampler) != VK_SUCCESS ||
            sVk.vkCreateSampler(sDevice, &nearestInfo, nullptr, &mNearest) != VK_SUCCESS ||
            sVk.vkCreateDescriptorSetLayout(sDevice, &writeInfo, nullptr, &mWriteLayout) != VK_SUCCESS ||
            sVk.vkCreateDescriptorSetLayout(sDevice, &readInfo, nullptr, &mReadLayout) != VK_SUCCESS ||
            sVk.vkCreateDescriptorPool(sDevice, &poolInfo, nullptr, &mPool) != VK_SUCCESS)
        {
            Log("the clouds' layouts failed");
            return false;
        }
        const VkDescriptorSetLayout layouts[3] = {mWriteLayout, mReadLayout, mWriteLayout};
        VkDescriptorSet sets[3] = {};
        VkDescriptorSetAllocateInfo allocate = {};
        allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate.descriptorPool = mPool;
        allocate.descriptorSetCount = 3;
        allocate.pSetLayouts = layouts;
        const VkPushConstantRange push = {VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(SkyPush)};
        VkPipelineLayoutCreateInfo layoutInfo = {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &mWriteLayout;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &push;
        if (sVk.vkAllocateDescriptorSets(sDevice, &allocate, sets) != VK_SUCCESS ||
            sVk.vkCreatePipelineLayout(sDevice, &layoutInfo, nullptr, &mLayout) != VK_SUCCESS)
        {
            Log("the clouds' sets failed");
            return false;
        }
        mWriteSet[0] = sets[0];
        mWriteSet[1] = sets[2];
        mReadSet = sets[1];
        const char* names[2] = {"cloud_map.comp", "sky_clouds.comp"};
        for (int i = 0; i < 2; i++)
        {
            const VkShaderModule module =
                i == 0 ? ShaderModule(names[i], kCloudMapCompSpv) : ShaderModule(names[i], kSkyCloudsCompSpv);
            VkComputePipelineCreateInfo info = {};
            info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            info.flags = VK_PIPELINE_CREATE_DISPATCH_BASE_BIT; // DispatchPart
            info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            info.stage.module = module;
            info.stage.pName = "main";
            info.layout = mLayout;
            const bool made = module && sVk.vkCreateComputePipelines(sDevice, VK_NULL_HANDLE, 1, &info, nullptr,
                                                                     &mPipeline[i]) == VK_SUCCESS;
            PortShader::TallyNote("vulkan", (std::string("pipeline ") + names[i]).c_str(), made);
            if (module) { sVk.vkDestroyShaderModule(sDevice, module, nullptr); }
            if (!made)
            {
                mPipeline[i] = VK_NULL_HANDLE;
                Log("the clouds' pipeline failed");
                return false;
            }
        }
        VkDescriptorImageInfo images[2];
        VkWriteDescriptorSet writes[8] = {};
        for (int i = 0; i < 2; i++)
        {
            images[i] = {mSampler, mView[i], VK_IMAGE_LAYOUT_GENERAL};
            for (int s = 0; s < 2; s++)
            {
                VkWriteDescriptorSet& w = writes[2 * i + s];
                w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                w.dstSet = sets[s];
                w.dstBinding = static_cast<uint32_t>((s ? 3 : 1) + i);
                w.descriptorCount = 1;
                w.descriptorType = s ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
                w.pImageInfo = &images[i];
            }
        }
        const VkDescriptorImageInfo depth = {mNearest, sceneDepth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        writes[4] = writes[3];
        writes[4].dstSet = mWriteSet[0];
        writes[4].dstBinding = 3;
        writes[4].pImageInfo = &depth;
        for (int i = 0; i < 3; i++)
        {
            writes[5 + i] = writes[2 * i]; // the other write set: the two pictures and the depth
            writes[5 + i].dstSet = mWriteSet[1];
        }
        sVk.vkUpdateDescriptorSets(sDevice, 8, writes, 0, nullptr);
        return true;
    }

    // Decides whether the shadow map of an earlier shot still serves, and points the frame's row at the map that will be
    // read. The rows: 4 the sun, 8 the clouds' clock and cover, 31 where the map is wanted.
    bool Stale(float rows[PortPass3D::kWorldFrameRows][4])
    {
        if (rows[31][3] < 0.5f || rows[4][2] < 0.06f || rows[8][3] < 0.03f)
        {
            return false; // not read
        }
        const float now[5] = {rows[8][2], rows[4][0], rows[4][1], rows[4][2], rows[8][3]};
        const float slack[5] = {1.0f / 30.0f, 0.001f, 0.001f, 0.001f, 0.002f};
        bool stale = fabsf(rows[31][0] - mAt[0]) > 24.0f || fabsf(rows[31][1] - mAt[1]) > 24.0f;
        for (int i = 0; i < 5; i++)
        {
            stale = stale || fabsf(now[i] - mDrawn[i]) >= slack[i];
        }
        if (stale)
        {
            memcpy(mDrawn, now, sizeof(mDrawn));
            mAt[0] = rows[31][0];
            mAt[1] = rows[31][1];
        }
        rows[31][0] = mAt[0];
        rows[31][1] = mAt[1];
        return stale;
    }

    // The two pictures in the layout the read set names them in, before the first draw that has the set bound.
    void LayOut(VkCommandBuffer cmd)
    {
        if (mFresh)
        {
            mFresh = false;
            for (int i = 0; i < 2; i++)
            {
                CmdTransition(cmd, mImage[i], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED,
                              VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0,
                              VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);
            }
        }
    }

    // Ahead of the colour pass. It also names the frame's rows for RecordSky: a set may not change once a command has it.
    void RecordMap(VkCommandBuffer cmd, VkBuffer frame, bool map)
    {
        LayOut(cmd);
        const VkDescriptorBufferInfo buffer = {frame, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet write = {};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        mNow = 1 - mNow;
        write.dstSet = mWriteSet[mNow];
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.pBufferInfo = &buffer;
        sVk.vkUpdateDescriptorSets(sDevice, 1, &write, 0, nullptr);
        if (map)
        {
            Dispatch(cmd, 0, nullptr, {{0, 0}, {static_cast<uint32_t>(kMapSize), static_cast<uint32_t>(kMapSize)}});
        }
    }

    // Between the opaque world and the sky, outside a render pass; the scene's depth is ready to be read.
    void RecordSky(VkCommandBuffer cmd, const SkyPush& sky, const WorldParams& params)
    {
        Dispatch(cmd, 1, &sky, PartOf(params, static_cast<int>(mWidth), static_cast<int>(mHeight)));
    }

    void Dispatch(VkCommandBuffer cmd, int which, const SkyPush* pSky, const VkRect2D& part)
    {
        // The shot before this one may still be reading the picture.
        GatherPass::Barrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        sVk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLayout, 0, 1, &mWriteSet[mNow], 0, nullptr);
        sVk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mPipeline[which]);
        if (pSky)
        {
            sVk.vkCmdPushConstants(cmd, mLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(*pSky), pSky);
        }
        DispatchPart(cmd, part);
        GatherPass::Barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
};
