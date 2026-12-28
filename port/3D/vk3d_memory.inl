// Turn 1028: the device memory of vk3d.cpp, handed out in parts of larger blocks. The specification guarantees no more
// than 4096 live allocations (maxMemoryAllocationCount), and a level's tiles, their staging copies and the models' meshes
// took one each: 5600 at a level's start, so a driver with that limit never got the world up. A request over
// kMemoryPartMost, or one with a pNext chain (the exported, dedicated shared frame), has an allocation of its own.
// Host visible memory stays mapped for as long as it lives: two parts of a block cannot be mapped one by one.
struct MemoryBlock
{
    VkDeviceMemory mMemory = VK_NULL_HANDLE;
    unsigned int mType = 0;
    bool mImages = false; // images and buffers never share a block (bufferImageGranularity)
    unsigned char* mMapped = nullptr;
    std::map<VkDeviceSize, VkDeviceSize> mFree; // offset -> size, neighbours merged
};
struct MemoryPart
{
    VkDeviceMemory mMemory = VK_NULL_HANDLE;
    VkDeviceSize mOffset = 0;
    VkDeviceSize mSize = 0;
    unsigned char* mMapped = nullptr;
    MemoryBlock* mBlock = nullptr; // null: an allocation of its own
};
typedef MemoryPart* GpuMemory;

const VkDeviceSize kMemoryBlockSize = 32u << 20;
const VkDeviceSize kMemoryPartMost = 8u << 20;
std::vector<MemoryBlock*> sMemoryBlocks;

bool AllocateDeviceMemory(const VkMemoryAllocateInfo& info, VkDeviceMemory* pMemory, unsigned char** ppMapped)
{
    *ppMapped = nullptr;
    if (sVk.vkAllocateMemory(sDevice, &info, nullptr, pMemory) != VK_SUCCESS)
    {
        *pMemory = VK_NULL_HANDLE;
        return false;
    }
    if (sMemory.memoryTypes[info.memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
    {
        void* pMapped = nullptr;
        if (sVk.vkMapMemory(sDevice, *pMemory, 0, VK_WHOLE_SIZE, 0, &pMapped) != VK_SUCCESS)
        {
            sVk.vkFreeMemory(sDevice, *pMemory, nullptr);
            *pMemory = VK_NULL_HANDLE;
            return false;
        }
        *ppMapped = static_cast<unsigned char*>(pMapped);
    }
    return true;
}

// The first gap of the block that holds the request, cut out of its free list.
bool TakePart(MemoryBlock* pBlock, VkDeviceSize size, VkDeviceSize alignment, MemoryPart* pPart)
{
    for (std::map<VkDeviceSize, VkDeviceSize>::iterator it = pBlock->mFree.begin(); it != pBlock->mFree.end(); ++it)
    {
        const VkDeviceSize start = it->first, end = it->first + it->second;
        const VkDeviceSize at = (start + alignment - 1) / alignment * alignment;
        if (at + size > end)
        {
            continue;
        }
        pBlock->mFree.erase(it);
        if (at > start) { pBlock->mFree[start] = at - start; }
        if (at + size < end) { pBlock->mFree[at + size] = end - at - size; }
        pPart->mMemory = pBlock->mMemory;
        pPart->mOffset = at;
        pPart->mSize = size;
        pPart->mMapped = pBlock->mMapped ? pBlock->mMapped + at : nullptr;
        pPart->mBlock = pBlock;
        return true;
    }
    return false;
}

bool AllocateMemory(const VkMemoryRequirements& requirements, const VkMemoryAllocateInfo& info, bool image,
                    GpuMemory* pMemory)
{
    *pMemory = nullptr;
    const VkDeviceSize alignment = requirements.alignment > 0 ? requirements.alignment : 1;
    MemoryPart part;
    if (!info.pNext && requirements.size <= kMemoryPartMost)
    {
        for (size_t i = 0; i < sMemoryBlocks.size(); i++)
        {
            MemoryBlock* pBlock = sMemoryBlocks[i];
            if (pBlock->mType == info.memoryTypeIndex && pBlock->mImages == image &&
                TakePart(pBlock, requirements.size, alignment, &part))
            {
                *pMemory = new MemoryPart(part);
                return true;
            }
        }
        VkMemoryAllocateInfo blockInfo = info;
        blockInfo.allocationSize = kMemoryBlockSize;
        MemoryBlock block;
        if (AllocateDeviceMemory(blockInfo, &block.mMemory, &block.mMapped))
        {
            block.mType = info.memoryTypeIndex;
            block.mImages = image;
            block.mFree[0] = kMemoryBlockSize;
            sMemoryBlocks.push_back(new MemoryBlock(block));
            TakePart(sMemoryBlocks.back(), requirements.size, alignment, &part);
            *pMemory = new MemoryPart(part);
            return true;
        }
        // No room for a whole block: the request by itself may still fit.
    }
    if (!AllocateDeviceMemory(info, &part.mMemory, &part.mMapped))
    {
        return false;
    }
    part.mSize = info.allocationSize;
    *pMemory = new MemoryPart(part);
    return true;
}

void FreeMemory(GpuMemory memory)
{
    if (!memory)
    {
        return;
    }
    MemoryBlock* pBlock = memory->mBlock;
    if (!pBlock)
    {
        sVk.vkFreeMemory(sDevice, memory->mMemory, nullptr); // unmaps it too
        delete memory;
        return;
    }
    std::map<VkDeviceSize, VkDeviceSize>::iterator it = pBlock->mFree.emplace(memory->mOffset, memory->mSize).first;
    delete memory;
    std::map<VkDeviceSize, VkDeviceSize>::iterator next = std::next(it);
    if (next != pBlock->mFree.end() && it->first + it->second == next->first)
    {
        it->second += next->second;
        pBlock->mFree.erase(next);
    }
    if (it != pBlock->mFree.begin())
    {
        std::map<VkDeviceSize, VkDeviceSize>::iterator before = std::prev(it);
        if (before->first + before->second == it->first)
        {
            before->second += it->second;
            pBlock->mFree.erase(it);
        }
    }
    if (pBlock->mFree.size() != 1 || pBlock->mFree.begin()->second != kMemoryBlockSize)
    {
        return;
    }
    // Empty. One empty block of its kind stays, so an upload a frame does not allocate one a frame.
    for (size_t i = 0; i < sMemoryBlocks.size(); i++)
    {
        MemoryBlock* pOther = sMemoryBlocks[i];
        if (pOther != pBlock && pOther->mType == pBlock->mType && pOther->mImages == pBlock->mImages &&
            pOther->mFree.size() == 1 && pOther->mFree.begin()->second == kMemoryBlockSize)
        {
            sMemoryBlocks.erase(std::find(sMemoryBlocks.begin(), sMemoryBlocks.end(), pBlock));
            sVk.vkFreeMemory(sDevice, pBlock->mMemory, nullptr);
            delete pBlock;
            return;
        }
    }
}

// Before the device goes: whatever was not handed back goes with its block.
void DestroyMemoryBlocks()
{
    for (size_t i = 0; i < sMemoryBlocks.size(); i++)
    {
        sVk.vkFreeMemory(sDevice, sMemoryBlocks[i]->mMemory, nullptr);
        delete sMemoryBlocks[i];
    }
    sMemoryBlocks.clear();
}

VkResult BindImageMemory(VkImage image, GpuMemory memory)
{
    return sVk.vkBindImageMemory(sDevice, image, memory->mMemory, memory->mOffset);
}

VkResult BindBufferMemory(VkBuffer buffer, GpuMemory memory)
{
    return sVk.vkBindBufferMemory(sDevice, buffer, memory->mMemory, memory->mOffset);
}

VkResult MapMemory(GpuMemory memory, void** ppMapped)
{
    *ppMapped = memory->mMapped;
    return memory->mMapped ? VK_SUCCESS : VK_ERROR_MEMORY_MAP_FAILED;
}
