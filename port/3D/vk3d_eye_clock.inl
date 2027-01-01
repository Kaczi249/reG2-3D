// What a headset's frame costs the card (turn 1165): two timestamps round every shot of it, added up without waiting for
// them, a few frames late. The renderer's own stamps (REG2_3D_VKGPU) are for the log and need a switch. Included by
// vk3d.cpp.
struct EyeClock
{
    static const uint32_t kShots = 24; // of several frames: the mirror and two eyes each
    VkQueryPool mPool = VK_NULL_HANDLE;
    bool mTried = false, mOn = false;
    uint32_t mWritten = 0, mRead = 0; // shots so far
    unsigned mFrame = 0, mSumOf = 0, mFrameOf[kShots] = {};
    double mSum = 0.0;   // milliseconds of the frame being added up

    // The number of the shot that begins, -1 when it is not measured.
    int Begin(VkCommandBuffer commands)
    {
        if (!mOn || !Ready() || mWritten - mRead >= kShots)
        {
            return -1;
        }
        const uint32_t slot = mWritten % kShots;
        mFrameOf[slot] = mFrame;
        sVk.vkCmdResetQueryPool(commands, mPool, slot * 2, 2);
        sVk.vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, mPool, slot * 2);
        return static_cast<int>(slot);
    }

    void End(VkCommandBuffer commands, int slot)
    {
        if (slot >= 0)
        {
            sVk.vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, mPool, static_cast<uint32_t>(slot) * 2 + 1);
            mWritten++;
        }
    }

    // Both eyes of a frame are on their way: the last frame the card has finished, in milliseconds, 0 without a new one.
    float Frame()
    {
        mOn = true;
        mFrame++;
        float done = 0.0f;
        while (mPool && mRead < mWritten)
        {
            const uint32_t slot = mRead % kShots;
            unsigned long long at[2] = {};
            // The slot was last read a whole round of shots ago, and its queries are reset before they are written.
            if (sVk.vkGetQueryPoolResults(sDevice, mPool, slot * 2, 2, sizeof(at), at, sizeof(at[0]), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
            {
                break;
            }
            if (mFrameOf[slot] != mSumOf)
            {
                done = static_cast<float>(mSum);
                mSum = 0.0;
                mSumOf = mFrameOf[slot];
            }
            mSum += at[1] > at[0] ? static_cast<double>(at[1] - at[0]) * static_cast<double>(sGpuPeriodNs) * 1e-6 : 0.0;
            mRead++;
        }
        return done;
    }

    bool Ready()
    {
        if (!mTried)
        {
            mTried = true;
            VkQueryPoolCreateInfo info = {};
            info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
            info.queryType = VK_QUERY_TYPE_TIMESTAMP;
            info.queryCount = kShots * 2;
            if (sGpuTimestampBits == 0 || sGpuPeriodNs <= 0.0f || sVk.vkCreateQueryPool(sDevice, &info, nullptr, &mPool) != VK_SUCCESS)
            {
                mPool = VK_NULL_HANDLE;
            }
        }
        return mPool != VK_NULL_HANDLE;
    }

    void Destroy()
    {
        if (mPool)
        {
            sVk.vkDestroyQueryPool(sDevice, mPool, nullptr);
        }
        *this = EyeClock();
    }
};
