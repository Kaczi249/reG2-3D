// The headset's picture behind the open menu (vulkan3d/eye_blur.comp.glsl): copied to half its size, filtered down to a
// sixteenth and up again, and drawn over the picture from there. Made when first asked for. Included by vk3d.cpp.
struct EyeBlur
{
    static const int kSteps = PortPass3D::kEyeBlurSteps;
    static const int kSets = 2 * (kSteps - 1); // down 1..3 to 2..4, then up 4..2 to 3..1
    struct Push
    {
        float mTexel[4];
        int32_t mTo[4];
    };
    VkImage mImage[kSteps] = {};
    GpuMemory mMemory[kSteps] = {};
    VkImageView mView[kSteps] = {};
    VkSampler mLinear = VK_NULL_HANDLE;
    VkDescriptorSetLayout mSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout mLayout = VK_NULL_HANDLE;
    VkPipeline mPipeline = VK_NULL_HANDLE;
    VkDescriptorPool mPool = VK_NULL_HANDLE;
    VkDescriptorSet mSet[kSets] = {};
    bool mTried = false;

    void Destroy()
    {
        for (int i = 0; i < kSteps; i++)
        {
            if (mView[i]) { sVk.vkDestroyImageView(sDevice, mView[i], nullptr); }
            if (mImage[i]) { sVk.vkDestroyImage(sDevice, mImage[i], nullptr); }
            if (mMemory[i]) { FreeMemory(mMemory[i]); }
        }
        if (mPipeline) { sVk.vkDestroyPipeline(sDevice, mPipeline, nullptr); }
        if (mPool) { sVk.vkDestroyDescriptorPool(sDevice, mPool, nullptr); }
        if (mLayout) { sVk.vkDestroyPipelineLayout(sDevice, mLayout, nullptr); }
        if (mSetLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mSetLayout, nullptr); }
        if (mLinear) { sVk.vkDestroySampler(sDevice, mLinear, nullptr); }
    }

    static VkDescriptorType Type(uint32_t binding)
    {
        return binding ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    }

    // Which picture a set reads and which it writes, counted from the half.
    static void Way(int set, int* pFrom, int* pTo)
    {
        const bool down = set < kSteps - 1;
        *pFrom = down ? set : 2 * (kSteps - 1) - set;
        *pTo = down ? set + 1 : *pFrom - 1;
    }

    bool Create(int width, int height)
    {
        for (int i = 0; i < kSteps; i++)
        {
            if (!CreateImage(static_cast<unsigned int>(PortPass3D::EyeBlurSide(width, i + 1)), static_cast<unsigned int>(PortPass3D::EyeBlurSide(height, i + 1)),
                             VK_FORMAT_R16G16B16A16_SFLOAT,
                             VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
                             VK_IMAGE_ASPECT_COLOR_BIT, &mImage[i], &mMemory[i], &mView[i]))
            {
                return false;
            }
        }
        VkSamplerCreateInfo sampler = {};
        sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
        VkDescriptorSetLayoutBinding bindings[2] = {};
        for (uint32_t i = 0; i < 2; i++)
        {
            bindings[i].binding = i;
            bindings[i].descriptorType = Type(i);
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo setInfo = {};
        setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        setInfo.bindingCount = 2;
        setInfo.pBindings = bindings;
        if (sVk.vkCreateSampler(sDevice, &sampler, nullptr, &mLinear) != VK_SUCCESS ||
            sVk.vkCreateDescriptorSetLayout(sDevice, &setInfo, nullptr, &mSetLayout) != VK_SUCCESS)
        {
            return false;
        }
        const VkPushConstantRange range = {VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
        VkPipelineLayoutCreateInfo layoutInfo = {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &mSetLayout;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &range;
        const VkDescriptorPoolSize sizes[2] = {{Type(0), kSets}, {Type(1), kSets}};
        VkDescriptorPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = kSets;
        poolInfo.poolSizeCount = 2;
        poolInfo.pPoolSizes = sizes;
        VkDescriptorSetLayout layouts[kSets];
        for (VkDescriptorSetLayout& layout : layouts)
        {
            layout = mSetLayout;
        }
        if (sVk.vkCreatePipelineLayout(sDevice, &layoutInfo, nullptr, &mLayout) != VK_SUCCESS ||
            sVk.vkCreateDescriptorPool(sDevice, &poolInfo, nullptr, &mPool) != VK_SUCCESS)
        {
            return false;
        }
        VkDescriptorSetAllocateInfo allocate = {};
        allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate.descriptorPool = mPool;
        allocate.descriptorSetCount = kSets;
        allocate.pSetLayouts = layouts;
        if (sVk.vkAllocateDescriptorSets(sDevice, &allocate, mSet) != VK_SUCCESS)
        {
            return false;
        }
        for (int i = 0; i < kSets; i++)
        {
            int from = 0, to = 0;
            Way(i, &from, &to);
            const VkDescriptorImageInfo images[2] = {{mLinear, mView[from], VK_IMAGE_LAYOUT_GENERAL}, {VK_NULL_HANDLE, mView[to], VK_IMAGE_LAYOUT_GENERAL}};
            VkWriteDescriptorSet writes[2] = {};
            for (uint32_t k = 0; k < 2; k++)
            {
                writes[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[k].dstSet = mSet[i];
                writes[k].dstBinding = k;
                writes[k].descriptorCount = 1;
                writes[k].descriptorType = Type(k);
                writes[k].pImageInfo = &images[k];
            }
            sVk.vkUpdateDescriptorSets(sDevice, 2, writes, 0, nullptr);
        }
        return TaaPass::Program("eye_blur.comp", ShaderModule("eye_blur.comp", kEyeBlurCompSpv), mLayout, &mPipeline);
    }

    // `picture` comes and goes as a transfer source. `steps`: to what part of its size it is filtered down, a half for each.
    void Record(VkCommandBuffer cmd, VkImage picture, int width, int height, int steps)
    {
        if (!mTried)
        {
            mTried = true;
            if (!Create(width, height))
            {
                Log("no blur behind the menu: its pictures or program failed");
                mPipeline = VK_NULL_HANDLE;
            }
        }
        if (!mPipeline || steps <= 0)
        {
            return;
        }
        steps = steps > kSteps ? kSteps : steps;
        const VkAccessFlags both = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        const auto copy = [&](VkImage from, int fromStep, VkImage to, int toStep) {
            VkImageBlit blit = {};
            blit.srcSubresource.aspectMask = blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blit.srcSubresource.layerCount = blit.dstSubresource.layerCount = 1;
            blit.srcOffsets[1] = {PortPass3D::EyeBlurSide(width, fromStep), PortPass3D::EyeBlurSide(height, fromStep), 1};
            blit.dstOffsets[1] = {PortPass3D::EyeBlurSide(width, toStep), PortPass3D::EyeBlurSide(height, toStep), 1};
            sVk.vkCmdBlitImage(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        };
        CmdTransition(cmd, mImage[0], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
        copy(picture, 0, mImage[0], 1);
        CmdTransition(cmd, mImage[0], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, both);
        for (int i = 1; i < steps; i++)
        {
            CmdTransition(cmd, mImage[i], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                          VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, both);
        }
        sVk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mPipeline);
        for (int i = 0; i < kSets; i++)
        {
            int from = 0, to = 0;
            Way(i, &from, &to);
            if (from >= steps || to >= steps)
            {
                continue; // smaller than this blur goes
            }
            const int w = PortPass3D::EyeBlurSide(width, to + 1), h = PortPass3D::EyeBlurSide(height, to + 1);
            const Push push = {{1.0f / static_cast<float>(PortPass3D::EyeBlurSide(width, from + 1)), 1.0f / static_cast<float>(PortPass3D::EyeBlurSide(height, from + 1)), 0.0f, 0.0f},
                               {w, h, to < from ? 1 : 0, 0}};
            sVk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLayout, 0, 1, &mSet[i], 0, nullptr);
            sVk.vkCmdPushConstants(cmd, mLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
            sVk.vkCmdDispatch(cmd, static_cast<uint32_t>(w + 7) / 8, static_cast<uint32_t>(h + 7) / 8, 1);
            CmdTransition(cmd, mImage[to], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                          VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, both, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, both);
        }
        CmdTransition(cmd, mImage[0], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, both, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
        CmdTransition(cmd, picture, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
        copy(mImage[0], 1, picture, 0);
        CmdTransition(cmd, picture, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    }
};
