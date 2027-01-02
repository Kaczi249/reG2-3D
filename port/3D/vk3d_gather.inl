// Turn 1004: the light gather of the Vulkan 3D path — two compute dispatches between the world pass and the post pass
// (vulkan3d/gather.comp.glsl and blur.comp.glsl; the bodies are shader/gather.glsl and shader/blur.glsl, the ones the
// OpenGL path compiles). Included by vk3d.cpp inside its namespace: it works on the same function table and helpers.
// The four half-size pictures stay in VK_IMAGE_LAYOUT_GENERAL: each is written by one dispatch and read by the next
// pass, so only a memory barrier stands between them.
struct GatherPass
{
    // 0 frame, 1 colour, 2 far shadow, 3 near shadow, 4 depth, 5 6 outputs, 7 lights, 8 lamps, 9 the ray scene (only
    // where the device has ray queries)
    static const int kBindings = 9;
    // Turn 1089: 10 11 the half-size picture and distances its far-flung reads take (reduce.comp.glsl), 5 6 when they are
    // written.
    static const int kPictures = 6;
    VkImage mImage[kPictures] = {}; // surface, air as gathered; surface, air blurred; the half-size picture, its distances
    GpuMemory mMemory[kPictures] = {};
    VkImageView mView[kPictures] = {};
    VkDescriptorSetLayout mSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout mLayout = VK_NULL_HANDLE;
    VkPipeline mPipeline[4] = {}; // gather, blur, reduce, gather with rays (null without them)
    VkDescriptorPool mPool = VK_NULL_HANDLE;
    VkDescriptorSet mSets[6] = {};   // three to a shot, and the last shot may still be with the card
    VkDescriptorSet* mSet = mSets;   // this shot's
    unsigned int mWidth = 0, mHeight = 0;
    bool mTried = false;
    bool mFresh = true; // the images still have to be brought into their layout

    void Destroy()
    {
        for (int i = 0; i < kPictures; i++)
        {
            if (mView[i]) { sVk.vkDestroyImageView(sDevice, mView[i], nullptr); }
            if (mImage[i]) { sVk.vkDestroyImage(sDevice, mImage[i], nullptr); }
            if (mMemory[i]) { FreeMemory(mMemory[i]); }
        }
        for (int i = 0; i < 4; i++)
        {
            if (mPipeline[i]) { sVk.vkDestroyPipeline(sDevice, mPipeline[i], nullptr); }
            mPipeline[i] = VK_NULL_HANDLE;
        }
        if (mPool) { sVk.vkDestroyDescriptorPool(sDevice, mPool, nullptr); }
        if (mLayout) { sVk.vkDestroyPipelineLayout(sDevice, mLayout, nullptr); }
        if (mSetLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mSetLayout, nullptr); }
    }

    bool Ready() const { return mPipeline[0] && mPipeline[1] && mPipeline[2]; }

    // Built once per cached shot (the size is part of its key). A device that cannot build it gets a picture without
    // the gather, never no picture.
    // `cloudLayout`: the set the clouds' shadow map is read from (vk3d_clouds.inl).
    bool Ensure(int width, int height, VkDescriptorSetLayout cloudLayout)
    {
        if (mTried)
        {
            return Ready();
        }
        mTried = true;
        mWidth = static_cast<unsigned int>((width + 1) / 2);
        mHeight = static_cast<unsigned int>((height + 1) / 2);
        for (int i = 0; i < kPictures; i++)
        {
            if (!CreateImage(mWidth, mHeight, i == 5 ? VK_FORMAT_R32_SFLOAT : VK_FORMAT_R16G16B16A16_SFLOAT,
                             VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                             &mImage[i], &mMemory[i], &mView[i]))
            {
                Log("no light gather: its images failed");
                return false;
            }
        }
        VkDescriptorSetLayoutBinding bindings[kBindings + 3] = {};
        for (int i = 0; i < kBindings; i++)
        {
            bindings[i].binding = static_cast<uint32_t>(i);
            bindings[i].descriptorType = Type(i);
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo setInfo = {};
        setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        for (int i = 0; i < 2; i++)
        {
            bindings[kBindings + i] = bindings[1];
            bindings[kBindings + i].binding = static_cast<uint32_t>(10 + i);
        }
        setInfo.bindingCount = kBindings + 2;
#if defined(REG2_VK_RAYS)
        if (sRaysAvailable)
        {
            VkDescriptorSetLayoutBinding& scene = bindings[kBindings + 2];
            scene.binding = 9;
            scene.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
            scene.descriptorCount = 1;
            scene.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
            setInfo.bindingCount = kBindings + 3;
        }
#endif
        setInfo.pBindings = bindings;
        VkPushConstantRange push = {VK_SHADER_STAGE_COMPUTE_BIT, 0, PortPass3D::kGatherRows * 16};
        VkPipelineLayoutCreateInfo layoutInfo = {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 2;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &push;
        if (sVk.vkCreateDescriptorSetLayout(sDevice, &setInfo, nullptr, &mSetLayout) != VK_SUCCESS)
        {
            return false;
        }
        const VkDescriptorSetLayout pipelineSets[2] = {mSetLayout, cloudLayout};
        layoutInfo.pSetLayouts = pipelineSets;
        VkDescriptorPoolSize sizes[4] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 18},
                                         {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 36},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 12}};
        VkDescriptorPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 6;
        poolInfo.poolSizeCount = 3;
#if defined(REG2_VK_RAYS)
        if (sRaysAvailable)
        {
            sizes[3] = {VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 6};
            poolInfo.poolSizeCount = 4;
        }
#endif
        poolInfo.pPoolSizes = sizes;
        const VkDescriptorSetLayout layouts[6] = {mSetLayout, mSetLayout, mSetLayout, mSetLayout, mSetLayout, mSetLayout};
        VkDescriptorSetAllocateInfo allocate = {};
        allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate.descriptorSetCount = 6;
        allocate.pSetLayouts = layouts;
        if (sVk.vkCreatePipelineLayout(sDevice, &layoutInfo, nullptr, &mLayout) != VK_SUCCESS ||
            sVk.vkCreateDescriptorPool(sDevice, &poolInfo, nullptr, &mPool) != VK_SUCCESS)
        {
            return false;
        }
        allocate.descriptorPool = mPool;
        if (sVk.vkAllocateDescriptorSets(sDevice, &allocate, mSets) != VK_SUCCESS)
        {
            return false;
        }
        const char* names[4] = {"gather.comp", "blur.comp", "reduce.comp", "gather_rt.comp"};
        for (int i = 0; i < (sRaysAvailable ? 4 : 3); i++)
        {
            const VkShaderModule module = i == 0   ? ShaderModule(names[i], kGatherCompSpv)
                                          : i == 1 ? ShaderModule(names[i], kBlurCompSpv)
                                                   : i == 2 ? ShaderModule(names[i], kReduceCompSpv)
                                                   : ShaderModule(names[i], kGatherRtCompSpv);
            VkComputePipelineCreateInfo info = {};
            info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            info.flags = VK_PIPELINE_CREATE_DISPATCH_BASE_BIT; // DispatchPart
            info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            info.stage.module = module;
            info.stage.pName = "main";
            info.layout = mLayout;
            const bool made = module &&
                              sVk.vkCreateComputePipelines(sDevice, VK_NULL_HANDLE, 1, &info, nullptr, &mPipeline[i]) == VK_SUCCESS;
            PortShader::TallyNote("vulkan", (std::string("pipeline ") + names[i]).c_str(), made); // turn 1055
            if (!made)
            {
                mPipeline[i] = VK_NULL_HANDLE;
                Log(i == 3 ? "no rays in the light gather: the pipeline failed" : "no light gather: its pipeline failed");
            }
            if (module) { sVk.vkDestroyShaderModule(sDevice, module, nullptr); }
        }
        return Ready();
    }

    static VkDescriptorType Type(int binding)
    {
        return binding == 0 || binding >= 7 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
               : binding == 5 || binding == 6 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                                              : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    }

    struct Inputs
    {
        VkDescriptorBufferInfo mFrame, mDyn, mLamps;
        VkDescriptorImageInfo mColour, mDepth, mFar, mNear;
#if defined(REG2_VK_RAYS)
        VkAccelerationStructureKHR mScene = VK_NULL_HANDLE;
#endif
    };

    // Every shot: the light buffers grow and the shadow maps are swapped behind the cached shot's back.
    void Write(const Inputs& in, VkSampler nearest)
    {
        mSet = mSet == mSets ? mSets + 3 : mSets;
        VkDescriptorImageInfo out[kPictures];
        for (int i = 0; i < kPictures; i++)
        {
            out[i] = {nearest, mView[i], VK_IMAGE_LAYOUT_GENERAL};
        }
        for (int s = 0; s < 3; s++)
        {
            const VkDescriptorImageInfo* images[kBindings] = {
                nullptr, &in.mColour, s == 1 ? &out[0] : &in.mFar, s == 1 ? &out[1] : &in.mNear, &in.mDepth, &out[2 * s],
                &out[2 * s + 1], nullptr, nullptr};
            const VkDescriptorBufferInfo* buffers[kBindings] = {&in.mFrame, nullptr, nullptr,  nullptr, nullptr,
                                                                nullptr,    nullptr, &in.mDyn, &in.mLamps};
            VkWriteDescriptorSet writes[kBindings] = {};
            for (int i = 0; i < kBindings; i++)
            {
                writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[i].dstSet = mSet[s];
                writes[i].dstBinding = static_cast<uint32_t>(i);
                writes[i].descriptorCount = 1;
                writes[i].descriptorType = Type(i);
                writes[i].pImageInfo = images[i];
                writes[i].pBufferInfo = buffers[i];
            }
            sVk.vkUpdateDescriptorSets(sDevice, kBindings, writes, 0, nullptr);
            for (int i = 0; s < 2 && i < 2; i++)
            {
                VkWriteDescriptorSet half = writes[1];
                half.dstBinding = static_cast<uint32_t>(10 + i);
                half.pImageInfo = &out[4 + i];
                sVk.vkUpdateDescriptorSets(sDevice, 1, &half, 0, nullptr);
            }
        }
#if defined(REG2_VK_RAYS)
        if (in.mScene)
        {
            VkWriteDescriptorSetAccelerationStructureKHR scene = {};
            scene.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
            scene.accelerationStructureCount = 1;
            scene.pAccelerationStructures = &in.mScene;
            VkWriteDescriptorSet write = {};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.pNext = &scene;
            write.dstSet = mSet[0];
            write.dstBinding = 9;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
            sVk.vkUpdateDescriptorSets(sDevice, 1, &write, 0, nullptr);
        }
#endif
    }

    // The colour and the scene depth are already readable by a compute shader when this is recorded.
    void Record(VkCommandBuffer cmd, const float pRows[PortPass3D::kGatherRows][4], bool rays, VkDescriptorSet clouds, const WorldParams& params)
    {
        if (mFresh)
        {
            mFresh = false;
            for (int i = 0; i < kPictures; i++)
            {
                CmdTransition(cmd, mImage[i], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED,
                              VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0,
                              VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);
            }
        }
        // The shadow passes made their maps visible to the fragment stage only.
        Barrier(cmd, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        sVk.vkCmdPushConstants(cmd, mLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, PortPass3D::kGatherRows * 16, pRows);
        sVk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLayout, 1, 1, &clouds, 0, nullptr);
        for (int i : {2, 0, 1})
        {
            sVk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mPipeline[i == 0 && rays ? 3 : i]);
            sVk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLayout, 0, 1, &mSet[i], 0, nullptr);
            // The half-size copy is whole: the bloom and the bounce look far round themselves.
            const int wide = static_cast<int>(mWidth), tall = static_cast<int>(mHeight);
            DispatchPart(cmd, i == 2 ? VkRect2D{{0, 0}, {static_cast<uint32_t>(wide), static_cast<uint32_t>(tall)}} : PartOf(params, wide, tall));
            Barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                    i == 0 ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        }
    }

    static void Barrier(VkCommandBuffer cmd, VkPipelineStageFlags src, VkAccessFlags access, VkPipelineStageFlags dst)
    {
        VkMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = access;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        sVk.vkCmdPipelineBarrier(cmd, src, dst, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    }
};
