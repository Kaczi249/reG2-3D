// Temporal anti-aliasing and upscaling in Vulkan (shader/taa.glsl, vulkan3d/taa.comp.glsl): two half-float pictures of the
// output's size that take turns as the history and the new picture. Included by vk3d.cpp.
struct TaaPass
{
    VkImage mImage[2] = {};
    GpuMemory mMemory[2] = {};
    VkImageView mView[2] = {};
    // The gather laid over the target first (join.comp.glsl), where there is one.
    VkImage mJoined = VK_NULL_HANDLE;
    GpuMemory mJoinedMemory = VK_NULL_HANDLE;
    VkImageView mJoinedView = VK_NULL_HANDLE;
    VkDescriptorSetLayout mJoinSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout mJoinLayout = VK_NULL_HANDLE;
    VkPipeline mJoin = VK_NULL_HANDLE;
    VkDescriptorSet mJoinSet[2] = {}; // these and the rows go with mNow: two shots may be with the card
    unsigned int mTargetWidth = 0, mTargetHeight = 0;
    VkSampler mLinear = VK_NULL_HANDLE, mNearest = VK_NULL_HANDLE;
    VkBuffer mRows[2] = {};
    GpuMemory mRowsMemory[2] = {};
    VkDescriptorSetLayout mSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout mLayout = VK_NULL_HANDLE;
    VkPipeline mPipeline = VK_NULL_HANDLE;
    VkDescriptorPool mPool = VK_NULL_HANDLE;
    VkDescriptorSet mSet[2] = {};
    unsigned int mWidth = 0, mHeight = 0;
    int mNow = 0; // the picture this shot writes
    bool mTried = false, mFresh = true;

    void Destroy()
    {
        for (int i = 0; i < 2; i++)
        {
            if (mView[i]) { sVk.vkDestroyImageView(sDevice, mView[i], nullptr); }
            if (mImage[i]) { sVk.vkDestroyImage(sDevice, mImage[i], nullptr); }
            if (mMemory[i]) { FreeMemory(mMemory[i]); }
        }
        if (mJoinedView) { sVk.vkDestroyImageView(sDevice, mJoinedView, nullptr); }
        if (mJoined) { sVk.vkDestroyImage(sDevice, mJoined, nullptr); }
        if (mJoinedMemory) { FreeMemory(mJoinedMemory); }
        if (mJoin) { sVk.vkDestroyPipeline(sDevice, mJoin, nullptr); }
        if (mJoinLayout) { sVk.vkDestroyPipelineLayout(sDevice, mJoinLayout, nullptr); }
        if (mJoinSetLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mJoinSetLayout, nullptr); }
        for (int i = 0; i < 2; i++)
        {
            if (mRows[i]) { sVk.vkDestroyBuffer(sDevice, mRows[i], nullptr); }
            if (mRowsMemory[i]) { FreeMemory(mRowsMemory[i]); }
        }
        if (mPipeline) { sVk.vkDestroyPipeline(sDevice, mPipeline, nullptr); }
        if (mPool) { sVk.vkDestroyDescriptorPool(sDevice, mPool, nullptr); }
        if (mLayout) { sVk.vkDestroyPipelineLayout(sDevice, mLayout, nullptr); }
        if (mSetLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mSetLayout, nullptr); }
        if (mLinear) { sVk.vkDestroySampler(sDevice, mLinear, nullptr); }
        if (mNearest) { sVk.vkDestroySampler(sDevice, mNearest, nullptr); }
    }

    bool Ready() const { return mPipeline != VK_NULL_HANDLE; }

    // Built once per cached shot, like the gather: both sizes are part of the shot's key.
    bool Ensure(int targetWidth, int targetHeight, int width, int height)
    {
        if (mTried)
        {
            return Ready();
        }
        mTried = true;
        mTargetWidth = static_cast<unsigned int>(targetWidth);
        mTargetHeight = static_cast<unsigned int>(targetHeight);
        mWidth = static_cast<unsigned int>(width);
        mHeight = static_cast<unsigned int>(height);
        const bool made = Create();
        if (!made)
        {
            Log("no temporal anti-aliasing: its pictures or program failed");
        }
        return made;
    }

    bool Create()
    {
        for (int i = 0; i < 2; i++)
        {
            if (!CreateImage(mWidth, mHeight, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                             VK_IMAGE_ASPECT_COLOR_BIT, &mImage[i], &mMemory[i], &mView[i]))
            {
                return false;
            }
        }
        if (!CreateImage(mTargetWidth, mTargetHeight, VK_FORMAT_R16G16B16A16_SFLOAT,
                         VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT, &mJoined, &mJoinedMemory,
                         &mJoinedView))
        {
            return false;
        }
        VkSamplerCreateInfo sampler = {};
        sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if (sVk.vkCreateSampler(sDevice, &sampler, nullptr, &mNearest) != VK_SUCCESS)
        {
            return false;
        }
        sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
        if (sVk.vkCreateSampler(sDevice, &sampler, nullptr, &mLinear) != VK_SUCCESS ||
            !CreateHostBuffer(sizeof(float) * 4 * PortPass3D::kTaaRows, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &mRows[0], &mRowsMemory[0]) ||
            !CreateHostBuffer(sizeof(float) * 4 * PortPass3D::kTaaRows, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &mRows[1], &mRowsMemory[1]))
        {
            return false;
        }
        VkDescriptorSetLayoutBinding bindings[5] = {};
        for (uint32_t i = 0; i < 5; i++)
        {
            bindings[i].binding = i;
            bindings[i].descriptorType = Type(i);
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo setInfo = {};
        setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        setInfo.bindingCount = 5;
        setInfo.pBindings = bindings;
        if (sVk.vkCreateDescriptorSetLayout(sDevice, &setInfo, nullptr, &mSetLayout) != VK_SUCCESS)
        {
            return false;
        }
        VkPipelineLayoutCreateInfo layoutInfo = {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &mSetLayout;
        const VkDescriptorPoolSize sizes[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4},
                                               {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16},
                                               {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4}};
        VkDescriptorPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 4;
        poolInfo.poolSizeCount = 3;
        poolInfo.pPoolSizes = sizes;
        if (sVk.vkCreatePipelineLayout(sDevice, &layoutInfo, nullptr, &mLayout) != VK_SUCCESS ||
            sVk.vkCreateDescriptorPool(sDevice, &poolInfo, nullptr, &mPool) != VK_SUCCESS)
        {
            return false;
        }
        const VkDescriptorSetLayout layouts[2] = {mSetLayout, mSetLayout};
        VkDescriptorSetAllocateInfo allocate = {};
        allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate.descriptorPool = mPool;
        allocate.descriptorSetCount = 2;
        allocate.pSetLayouts = layouts;
        if (sVk.vkAllocateDescriptorSets(sDevice, &allocate, mSet) != VK_SUCCESS)
        {
            return false;
        }
        VkDescriptorSetLayoutBinding join[7] = {};
        for (uint32_t i = 0; i < 7; i++)
        {
            join[i] = bindings[0];
            join[i].binding = i;
            join[i].descriptorType = JoinType(i);
        }
        setInfo.bindingCount = 7;
        setInfo.pBindings = join;
        if (sVk.vkCreateDescriptorSetLayout(sDevice, &setInfo, nullptr, &mJoinSetLayout) != VK_SUCCESS)
        {
            return false;
        }
        layoutInfo.pSetLayouts = &mJoinSetLayout;
        const VkDescriptorSetLayout joinLayouts[2] = {mJoinSetLayout, mJoinSetLayout};
        allocate.pSetLayouts = joinLayouts;
        if (sVk.vkCreatePipelineLayout(sDevice, &layoutInfo, nullptr, &mJoinLayout) != VK_SUCCESS ||
            sVk.vkAllocateDescriptorSets(sDevice, &allocate, mJoinSet) != VK_SUCCESS)
        {
            return false;
        }
        return Program("join.comp", ShaderModule("join.comp", kJoinCompSpv), mJoinLayout, &mJoin) &&
               Program("taa.comp", ShaderModule("taa.comp", kTaaCompSpv), mLayout, &mPipeline);
    }

    static bool Program(const char* pName, VkShaderModule module, VkPipelineLayout layout, VkPipeline* pOut)
    {
        VkComputePipelineCreateInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        info.stage.module = module;
        info.stage.pName = "main";
        info.layout = layout;
        const bool made = module && sVk.vkCreateComputePipelines(sDevice, VK_NULL_HANDLE, 1, &info, nullptr, pOut) == VK_SUCCESS;
        if (!made) { *pOut = VK_NULL_HANDLE; }
        if (module) { sVk.vkDestroyShaderModule(sDevice, module, nullptr); }
        PortShader::TallyNote("vulkan", (std::string("pipeline ") + pName).c_str(), made);
        return made;
    }

    static VkDescriptorType Type(uint32_t binding)
    {
        return binding == 4   ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
               : binding == 3 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                              : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    }

    static VkDescriptorType JoinType(uint32_t binding)
    {
        return binding == 2   ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
               : binding == 6 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                              : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    }

    // Ahead of the recording: which picture this shot writes, so that the post pass's set can name it.
    void Turn() { mNow = 1 - mNow; }

    // The colour and the scene depth are readable by a compute shader when this is recorded.
    // `pGather`: the gather to lay over the colour first (null: none), `post` the post pass's block.
    bool Record(VkCommandBuffer cmd, VkImageView colour, VkImageView depth, const float pRows[PortPass3D::kTaaRows][4],
                const GatherPass* pGather, VkBuffer post)
    {
        float rows[PortPass3D::kTaaRows][4];
        memcpy(rows, pRows, sizeof(rows));
        if (mFresh)
        {
            rows[7][3] = 1.0f;
        }
        if (!UploadBuffer(mRows[mNow], mRowsMemory[mNow], rows, sizeof(rows)))
        {
            return false;
        }
        const VkDescriptorImageInfo images[4] = {{mNearest, pGather ? mJoinedView : colour,
                                                  pGather ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                                 {mNearest, depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                                 {mLinear, mView[1 - mNow], VK_IMAGE_LAYOUT_GENERAL},
                                                 {VK_NULL_HANDLE, mView[mNow], VK_IMAGE_LAYOUT_GENERAL}};
        const VkDescriptorBufferInfo buffer = {mRows[mNow], 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet writes[5] = {};
        for (uint32_t i = 0; i < 5; i++)
        {
            writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[i].dstSet = mSet[mNow];
            writes[i].dstBinding = i;
            writes[i].descriptorCount = 1;
            writes[i].descriptorType = Type(i);
            writes[i].pImageInfo = i < 4 ? &images[i] : nullptr;
            writes[i].pBufferInfo = i < 4 ? nullptr : &buffer;
        }
        sVk.vkUpdateDescriptorSets(sDevice, 5, writes, 0, nullptr);
        for (int i = 0; mFresh && i < 2; i++)
        {
            CmdTransition(cmd, mImage[i], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                          VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        }
        if (mFresh)
        {
            CmdTransition(cmd, mJoined, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);
        }
        mFresh = false;
        if (pGather)
        {
            const VkDescriptorImageInfo in[7] = {{mNearest, colour, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                                 {mNearest, depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                                 {},
                                                 {mNearest, pGather->mView[2], VK_IMAGE_LAYOUT_GENERAL},
                                                 {mNearest, pGather->mView[3], VK_IMAGE_LAYOUT_GENERAL},
                                                 {mNearest, pGather->mView[5], VK_IMAGE_LAYOUT_GENERAL},
                                                 {VK_NULL_HANDLE, mJoinedView, VK_IMAGE_LAYOUT_GENERAL}};
            const VkDescriptorBufferInfo frame = {post, 0, VK_WHOLE_SIZE};
            VkWriteDescriptorSet joins[7] = {};
            for (uint32_t i = 0; i < 7; i++)
            {
                joins[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                joins[i].dstSet = mJoinSet[mNow];
                joins[i].dstBinding = i;
                joins[i].descriptorCount = 1;
                joins[i].descriptorType = JoinType(i);
                joins[i].pImageInfo = i == 2 ? nullptr : &in[i];
                joins[i].pBufferInfo = i == 2 ? &frame : nullptr;
            }
            sVk.vkUpdateDescriptorSets(sDevice, 7, joins, 0, nullptr);
            GatherPass::Barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
            sVk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mJoin);
            sVk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mJoinLayout, 0, 1, &mJoinSet[mNow], 0, nullptr);
            sVk.vkCmdDispatch(cmd, (mTargetWidth + 7) / 8, (mTargetHeight + 7) / 8, 1);
            GatherPass::Barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        }
        sVk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mPipeline);
        sVk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLayout, 0, 1, &mSet[mNow], 0, nullptr);
        sVk.vkCmdDispatch(cmd, (mWidth + 7) / 8, (mHeight + 7) / 8, 1);
        GatherPass::Barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        return true;
    }
};
