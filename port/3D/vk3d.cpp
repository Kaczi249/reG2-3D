#include "log3d.hpp"
#include "packed_vertex.hpp"
#include "vk3d.hpp"
#include "env_switch.hpp"

// The Vulkan 3D backend (turn 278, docs-3d/VULKAN-3D.md). Stage 1: the instance/device/queue, the resource helpers
// the geometry passes will use, and the sky pass — the simplest of the 3D programs (one full screen triangle, no
// vertex buffer, no texture) — rendered from SPIR-V and read back as a PNG, so the Vulkan path can be checked
// against the GL one before the world and the models move over.
#include "pass3d.hpp"
#include "world3d.hpp"
#include "cull3d.hpp"
#include "scene_shader.hpp"
#include "shader_common.hpp"
// V2 (docs-3d/VULKAN-3D.md): the captured model draws and the retained model meshes they name.
#include "models3d.hpp"
#include "models3d_draw.hpp"
#include "particles3d.hpp"
#include "vk_models.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <unordered_map>
#include <string>
#include <utility>
#include <vector>
#if !defined(_WIN32)
#include <unistd.h>
#endif

// The entry points are all loaded through SDL's Vulkan support (SDL_Vulkan_LoadLibrary): no import library, no
// libvulkan link dependency, and a machine without a Vulkan driver just does not take this path.
#define VK_NO_PROTOTYPES
#if defined(_WIN32)
// Turn 334: the shared frame's Windows export (VK_KHR_external_memory_win32, vkGetMemoryWin32HandleKHR) needs the
// platform structs, which vulkan.h only declares with this macro and windows.h in place.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif
#include <vulkan/vulkan.h>

#include "vk3d_shaders.hpp"

namespace PortVk3D
{
void FlushDeferredWait(); // defined with the shots
void WaitForCard();
namespace
{
#define REG2_VK_INSTANCE_FUNCS(X)                          \
    X(PFN_vkCreateInstance, vkCreateInstance)              \
    X(PFN_vkEnumeratePhysicalDevices, vkEnumeratePhysicalDevices) \
    X(PFN_vkGetPhysicalDeviceProperties, vkGetPhysicalDeviceProperties) \
    X(PFN_vkGetPhysicalDeviceMemoryProperties, vkGetPhysicalDeviceMemoryProperties) \
    X(PFN_vkGetPhysicalDeviceFeatures, vkGetPhysicalDeviceFeatures) \
    X(PFN_vkGetPhysicalDeviceFormatProperties, vkGetPhysicalDeviceFormatProperties) \
    X(PFN_vkGetPhysicalDeviceQueueFamilyProperties, vkGetPhysicalDeviceQueueFamilyProperties) \
    X(PFN_vkEnumerateDeviceExtensionProperties, vkEnumerateDeviceExtensionProperties) \
    X(PFN_vkCreateDevice, vkCreateDevice)                  \
    X(PFN_vkDestroyInstance, vkDestroyInstance)            \
    X(PFN_vkGetDeviceProcAddr, vkGetDeviceProcAddr)

#define REG2_VK_DEVICE_FUNCS(X)                            \
    X(PFN_vkDestroyDevice, vkDestroyDevice)                \
    X(PFN_vkGetDeviceQueue, vkGetDeviceQueue)              \
    X(PFN_vkDeviceWaitIdle, vkDeviceWaitIdle)              \
    X(PFN_vkQueueSubmit, vkQueueSubmit)                    \
    X(PFN_vkQueueWaitIdle, vkQueueWaitIdle)                \
    X(PFN_vkCreateFence, vkCreateFence)                    \
    X(PFN_vkDestroyFence, vkDestroyFence)                  \
    X(PFN_vkResetFences, vkResetFences)                    \
    X(PFN_vkWaitForFences, vkWaitForFences)                \
    X(PFN_vkCreateCommandPool, vkCreateCommandPool)        \
    X(PFN_vkDestroyCommandPool, vkDestroyCommandPool)      \
    X(PFN_vkAllocateCommandBuffers, vkAllocateCommandBuffers) \
    X(PFN_vkFreeCommandBuffers, vkFreeCommandBuffers)      \
    X(PFN_vkBeginCommandBuffer, vkBeginCommandBuffer)      \
    X(PFN_vkEndCommandBuffer, vkEndCommandBuffer)          \
    X(PFN_vkResetCommandBuffer, vkResetCommandBuffer)      \
    X(PFN_vkCmdBeginRenderPass, vkCmdBeginRenderPass)      \
    X(PFN_vkCmdEndRenderPass, vkCmdEndRenderPass)          \
    X(PFN_vkCmdBindPipeline, vkCmdBindPipeline)            \
    X(PFN_vkCmdPushConstants, vkCmdPushConstants)          \
    X(PFN_vkCmdSetViewport, vkCmdSetViewport)              \
    X(PFN_vkCmdSetScissor, vkCmdSetScissor)                \
    X(PFN_vkCmdDraw, vkCmdDraw)                            \
    X(PFN_vkCmdPipelineBarrier, vkCmdPipelineBarrier)      \
    X(PFN_vkCmdCopyImageToBuffer, vkCmdCopyImageToBuffer)  \
    X(PFN_vkCmdCopyImage, vkCmdCopyImage)                  \
    X(PFN_vkCmdCopyBufferToImage, vkCmdCopyBufferToImage)  \
    X(PFN_vkCmdBlitImage, vkCmdBlitImage)                  \
    X(PFN_vkCmdBindDescriptorSets, vkCmdBindDescriptorSets) \
    X(PFN_vkCmdBindVertexBuffers, vkCmdBindVertexBuffers)  \
    X(PFN_vkCmdBindIndexBuffer, vkCmdBindIndexBuffer)      \
    X(PFN_vkCmdDrawIndexed, vkCmdDrawIndexed)              \
    X(PFN_vkUpdateDescriptorSets, vkUpdateDescriptorSets)  \
    X(PFN_vkCreateDescriptorSetLayout, vkCreateDescriptorSetLayout) \
    X(PFN_vkDestroyDescriptorSetLayout, vkDestroyDescriptorSetLayout) \
    X(PFN_vkCreateDescriptorPool, vkCreateDescriptorPool)  \
    X(PFN_vkDestroyDescriptorPool, vkDestroyDescriptorPool) \
    X(PFN_vkAllocateDescriptorSets, vkAllocateDescriptorSets) \
    X(PFN_vkResetDescriptorPool, vkResetDescriptorPool)    \
    X(PFN_vkCreateSampler, vkCreateSampler)                \
    X(PFN_vkDestroySampler, vkDestroySampler)              \
    X(PFN_vkCreateImage, vkCreateImage)                    \
    X(PFN_vkDestroyImage, vkDestroyImage)                  \
    X(PFN_vkGetImageMemoryRequirements, vkGetImageMemoryRequirements) \
    X(PFN_vkGetImageSubresourceLayout, vkGetImageSubresourceLayout) \
    X(PFN_vkCreateImageView, vkCreateImageView)            \
    X(PFN_vkDestroyImageView, vkDestroyImageView)          \
    X(PFN_vkCreateBuffer, vkCreateBuffer)                  \
    X(PFN_vkDestroyBuffer, vkDestroyBuffer)                \
    X(PFN_vkGetBufferMemoryRequirements, vkGetBufferMemoryRequirements) \
    X(PFN_vkAllocateMemory, vkAllocateMemory)              \
    X(PFN_vkFreeMemory, vkFreeMemory)                      \
    X(PFN_vkBindImageMemory, vkBindImageMemory)            \
    X(PFN_vkBindBufferMemory, vkBindBufferMemory)          \
    X(PFN_vkMapMemory, vkMapMemory)                        \
    X(PFN_vkUnmapMemory, vkUnmapMemory)                    \
    X(PFN_vkCreateRenderPass, vkCreateRenderPass)          \
    X(PFN_vkDestroyRenderPass, vkDestroyRenderPass)        \
    X(PFN_vkCreateFramebuffer, vkCreateFramebuffer)        \
    X(PFN_vkDestroyFramebuffer, vkDestroyFramebuffer)      \
    X(PFN_vkCreateShaderModule, vkCreateShaderModule)      \
    X(PFN_vkDestroyShaderModule, vkDestroyShaderModule)    \
    X(PFN_vkCreatePipelineLayout, vkCreatePipelineLayout)  \
    X(PFN_vkDestroyPipelineLayout, vkDestroyPipelineLayout) \
    X(PFN_vkCreateGraphicsPipelines, vkCreateGraphicsPipelines) \
    X(PFN_vkCreateComputePipelines, vkCreateComputePipelines) \
    X(PFN_vkCmdDispatch, vkCmdDispatch)                    \
    X(PFN_vkCmdDispatchBase, vkCmdDispatchBase)            \
    X(PFN_vkCmdUpdateBuffer, vkCmdUpdateBuffer)            \
    X(PFN_vkDestroyPipeline, vkDestroyPipeline)            \
    X(PFN_vkCreateQueryPool, vkCreateQueryPool)            \
    X(PFN_vkDestroyQueryPool, vkDestroyQueryPool)          \
    X(PFN_vkCmdResetQueryPool, vkCmdResetQueryPool)        \
    X(PFN_vkCmdWriteTimestamp, vkCmdWriteTimestamp)        \
    X(PFN_vkGetQueryPoolResults, vkGetQueryPoolResults)

struct Funcs
{
#define REG2_VK_DECLARE(type, name) type name = nullptr;
    REG2_VK_INSTANCE_FUNCS(REG2_VK_DECLARE)
    REG2_VK_DEVICE_FUNCS(REG2_VK_DECLARE)
#undef REG2_VK_DECLARE
};

Funcs sVk;
// Turn 321: the shared frame's export entry point (VK_KHR_external_memory_fd) — optional, loaded on its own so a
// device without the extension still runs the readback path.
PFN_vkGetMemoryFdKHR sVkGetMemoryFd = nullptr;
// VK_KHR_external_memory_fd was enabled on the device and its export entry point was found.
bool sExternalMemoryFd = false;
// VK_EXT_external_memory_dma_buf as well: the export then hands GL a dma-buf (what EGL imports), not an opaque fd.
bool sExternalMemoryDmaBuf = false;
// Turn 1086: a linear image can say so by its DRM modifier, the one way the standard has to share it as a dma-buf.
bool sDrmModifier = false;
#if defined(_WIN32)
// Turn 334: VK_KHR_external_memory_win32 — the export then hands GL an opaque HANDLE (GL_EXT_memory_object_win32).
bool sExternalMemoryWin32 = false;
PFN_vkGetMemoryWin32HandleKHR sVkGetMemoryWin32Handle = nullptr;
#endif
// The last shot copied its picture into the shared frame (as opposed to the readback buffer).
bool sSharedFrameWritten = false;
// Turn 479: a shot may be submitted and not waited for (WorldParams::mDeferWait): the frame path's. The staging buffers of
// its uploads are freed by whoever waits for it. Entries destroyed, caches changed and a teardown wait first.
// Turn 1217: with two lanes of everything the processor writes for a shot (ShotLane) the frame path sends a frame to the
// card before it waits for the one ahead of it (BeginFrame). sFrameLane is the lane of the frame being built.
bool sInFlight = false; // something was submitted that nobody has waited for
bool sUploadsInFlight = false; // and it reads staging buffers
int sFrameLane = 0;
VkFence sFrameFence[2] = {};
bool sFrameRuns[2] = {}; // the lane's fence is with the queue
VkInstance sInstance = VK_NULL_HANDLE;
VkPhysicalDevice sPhysical = VK_NULL_HANDLE;
VkDevice sDevice = VK_NULL_HANDLE;
VkQueue sQueue = VK_NULL_HANDLE;
VkCommandPool sPool = VK_NULL_HANDLE;
VkPhysicalDeviceMemoryProperties sMemory = {};
unsigned int sQueueFamily = 0;
// Turn 299: anisotropic filtering availability (the tile sampler follows the top-down view's filter option).
bool sAnisoAvailable = false;
float sMaxAnisotropy = 1.0f;
// Turn 479: REG2_3D_VKGPU=1 — GPU timestamps around the stages of one shot (shadow passes, colour pass, post pass,
// readback copy), printed per shot by REG2_3D_VULKANFRAMEDBG. The CPU-side "gpu" time of the shot log is the wait
// for everything the shot submitted, so this is the only way to tell the colour pass from the shadow passes from
// the post pass. Off unless the switch is set; the pool is created with the device and destroyed with it.
const int kGpuStamps = 11; // 8..10 (turn 1130): inside PATH TRACING, after its scene, its rays and its smoothing
// The stage names of the stamps (the order the shot writes them in, see WorldShotBody).
VkQueryPool sGpuPools[2] = {};             // one for each lane
VkQueryPool sGpuPool = VK_NULL_HANDLE; // the one of the frame being built
bool sGpuTimeOn = false;
float sGpuPeriodNs = 0.0f;
unsigned int sGpuTimestampBits = 0;
bool sTried = false;
bool sReady = false;

void Log(const char* pText)
{
    PortLog3D("[vk3d] %s\n", pText);
}

unsigned int MemoryType(unsigned int typeBits, VkMemoryPropertyFlags required)
{
    for (unsigned int i = 0; i < sMemory.memoryTypeCount; i++)
    {
        if ((typeBits & (1u << i)) && (sMemory.memoryTypes[i].propertyFlags & required) == required)
        {
            return i;
        }
    }
    return 0xFFFFFFFFu;
}

#include "vk3d_memory.inl"

// A device-local image with a view of it: the target every pass renders into.
// Turn 344: the per-shot lines ("world shadows: ...", "world: N draws ...") are off by default — a log line per shot
// costs more than the shot's own build on Windows with stderr redirected (measured ~7 ms a line here, which is what
// the "build" step timings of turns 331-343 were mostly made of). REG2_3D_VKLOG=1 (or REG2_3D_VULKANFRAMEDBG) turns
// them back on.
bool PerShotLog()
{
    static const bool sOn = getenv("REG2_3D_VKLOG") != nullptr || getenv("REG2_3D_VULKANFRAMEDBG") != nullptr;
    return sOn;
}

bool CreateImage(unsigned int width, unsigned int height, VkFormat format, VkImageUsageFlags usage,
                 VkImageAspectFlags aspect, VkImage* pImage, GpuMemory* pMemory, VkImageView* pView)
{
    VkImageCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent.width = width;
    info.extent.height = height;
    info.extent.depth = 1;
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (sVk.vkCreateImage(sDevice, &info, nullptr, pImage) != VK_SUCCESS)
    {
        return false;
    }
    VkMemoryRequirements requirements = {};
    sVk.vkGetImageMemoryRequirements(sDevice, *pImage, &requirements);
    VkMemoryAllocateInfo allocate = {};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.allocationSize = requirements.size;
    allocate.memoryTypeIndex = MemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (allocate.memoryTypeIndex == 0xFFFFFFFFu ||
        !AllocateMemory(requirements, allocate, true, pMemory))
    {
        return false;
    }
    if (BindImageMemory(*pImage, *pMemory) != VK_SUCCESS)
    {
        return false;
    }
    VkImageViewCreateInfo view = {};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = *pImage;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange.aspectMask = aspect;
    view.subresourceRange.levelCount = 1;
    view.subresourceRange.layerCount = 1;
    return sVk.vkCreateImageView(sDevice, &view, nullptr, pView) == VK_SUCCESS;
}

// A host-visible buffer the CPU can read after a copy.
bool CreateReadback(unsigned int bytes, VkBuffer* pBuffer, GpuMemory* pMemory)
{
    VkBufferCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = bytes;
    info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (sVk.vkCreateBuffer(sDevice, &info, nullptr, pBuffer) != VK_SUCCESS)
    {
        return false;
    }
    VkMemoryRequirements requirements = {};
    sVk.vkGetBufferMemoryRequirements(sDevice, *pBuffer, &requirements);
    VkMemoryAllocateInfo allocate = {};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.allocationSize = requirements.size;
    // Turn 307: the CPU reads this buffer every frame (14.7 MB at 2560x1440) and an uncached host heap costs 25-32 ms
    // of the shot. Prefer HOST_CACHED host memory; fall back to the plain host pair when the device has none.
    allocate.memoryTypeIndex = MemoryType(requirements.memoryTypeBits,
                                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT |
                                              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (allocate.memoryTypeIndex == 0xFFFFFFFFu)
    {
        allocate.memoryTypeIndex = MemoryType(
            requirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    if (getenv("REG2_3D_VULKANFRAMEDBG") && allocate.memoryTypeIndex < sMemory.memoryTypeCount)
    {
        const VkMemoryType& type = sMemory.memoryTypes[allocate.memoryTypeIndex];
        fprintf(stderr, "[vk3d] readback %u bytes, memory type %u (flags 0x%x), heap %u\n", bytes,
                allocate.memoryTypeIndex, static_cast<unsigned int>(type.propertyFlags), type.heapIndex);
    }
    if (allocate.memoryTypeIndex == 0xFFFFFFFFu ||
        !AllocateMemory(requirements, allocate, false, pMemory))
    {
        return false;
    }
    return BindBufferMemory(*pBuffer, *pMemory) == VK_SUCCESS;
}

// Turn 321: the shared frame — one linear RGBA8 image exported as an opaque fd, into which a shot copies its finished
// picture; the GL composite imports that fd as a texture (GL_EXT_memory_object_fd) instead of the CPU reading the
// pixels back and uploading them again. Rebuilt when the frame size changes, freed in Shutdown.
struct SharedFrameState
{
    bool mValid = false;
    int mWidth = 0;
    int mHeight = 0;
    int mFd = -1;
    // Turn 334 (Windows): the exported opaque HANDLE, owned here (GL imports a duplicate).
    void* mHandle = nullptr;
    unsigned long long mSize = 0;
    // Turn 538: the linear image's row pitch and first-byte offset (vkGetImageSubresourceLayout) — the EGL dma-buf
    // import needs the pitch and the plane offset, GL's memory-object import did not.
    unsigned long long mPitch = 0;
    unsigned long long mOffset = 0;
    VkImage mImage = VK_NULL_HANDLE;
    GpuMemory mMemory = VK_NULL_HANDLE;
};
// One for each lane (turn 1217): OpenGL shows the one while the card writes the other.
SharedFrameState sSharedFrames[2];

void DestroySharedFrame(SharedFrameState& frame)
{
    if (!sDevice)
    {
        return;
    }
#if defined(_WIN32)
    if (frame.mHandle)
    {
        CloseHandle(static_cast<HANDLE>(frame.mHandle));
    }
#else
    // An open descriptor keeps the picture's memory.
    if (frame.mFd >= 0)
    {
        close(frame.mFd);
    }
#endif
    if (frame.mImage)
    {
        sVk.vkDestroyImage(sDevice, frame.mImage, nullptr);
    }
    if (frame.mMemory)
    {
        FreeMemory(frame.mMemory);
    }
    frame = SharedFrameState();
}

// Builds the shared image for a frame size. False when the device has no VK_KHR_external_memory_fd, the driver
// refuses a linear image with those usages, or the export fails — the caller then reads the pixels back.
bool EnsureSharedFrame(SharedFrameState& frame, int width, int height)
{
    if (frame.mValid && frame.mWidth == width && frame.mHeight == height)
    {
        return true;
    }
    DestroySharedFrame(frame);
    if (width <= 0 || height <= 0)
    {
        return false;
    }
#if defined(_WIN32)
    if (!sExternalMemoryWin32 || !sVkGetMemoryWin32Handle)
    {
        return false;
    }
    const VkExternalMemoryHandleTypeFlagBits handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#else
    if (!sExternalMemoryFd || !sVkGetMemoryFd)
    {
        return false;
    }
    const VkExternalMemoryHandleTypeFlagBits handleType =
        sExternalMemoryDmaBuf ? VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT
                              : VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
#endif
    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = handleType;
    VkImageCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.pNext = &externalInfo;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = VK_FORMAT_R8G8B8A8_UNORM;
    info.extent.width = static_cast<unsigned int>(width);
    info.extent.height = static_cast<unsigned int>(height);
    info.extent.depth = 1;
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    // Linear tiling: it is the only layout GL can sample from an imported memory object (GL has no tiling concept),
    // and the image is only ever a copy destination here.
    info.tiling = VK_IMAGE_TILING_LINEAR;
    info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
#if !defined(_WIN32)
    const uint64_t linear = 0; // DRM_FORMAT_MOD_LINEAR, what the EGL import is told
    VkImageDrmFormatModifierListCreateInfoEXT modifiers = {};
    modifiers.sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_LIST_CREATE_INFO_EXT;
    modifiers.drmFormatModifierCount = 1;
    modifiers.pDrmFormatModifiers = &linear;
    bool byModifier = sDrmModifier && sExternalMemoryDmaBuf;
    if (byModifier)
    {
        externalInfo.pNext = &modifiers;
        info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
        byModifier = sVk.vkCreateImage(sDevice, &info, nullptr, &frame.mImage) == VK_SUCCESS;
        if (!byModifier)
        {
            frame.mImage = VK_NULL_HANDLE;
            externalInfo.pNext = nullptr;
            info.tiling = VK_IMAGE_TILING_LINEAR;
        }
    }
#endif
    if (!frame.mImage && sVk.vkCreateImage(sDevice, &info, nullptr, &frame.mImage) != VK_SUCCESS)
    {
        Log("shared frame image failed (linear external image refused)");
        DestroySharedFrame(frame);
        return false;
    }
    VkMemoryRequirements requirements = {};
    sVk.vkGetImageMemoryRequirements(sDevice, frame.mImage, &requirements);
    VkMemoryDedicatedAllocateInfo dedicated = {};
    dedicated.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    dedicated.image = frame.mImage;
    VkExportMemoryAllocateInfo exportInfo = {};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportInfo.handleTypes = handleType;
#if defined(_WIN32)
    // Turn 334: the memory is exported as an opaque HANDLE with full access, the handle GL_EXT_memory_object_win32
    // imports (pAttributes null: the handle is not inheritable and has the default security descriptor).
    VkExportMemoryWin32HandleInfoKHR exportWin32 = {};
    exportWin32.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_WIN32_HANDLE_INFO_KHR;
    exportWin32.pNext = &dedicated;
    exportWin32.pAttributes = nullptr;
    exportWin32.dwAccess = GENERIC_ALL;
    exportInfo.pNext = &exportWin32;
#else
    exportInfo.pNext = &dedicated;
#endif
    VkMemoryAllocateInfo allocate = {};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.pNext = &exportInfo;
    allocate.allocationSize = requirements.size;
    allocate.memoryTypeIndex = MemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (allocate.memoryTypeIndex == 0xFFFFFFFFu ||
        !AllocateMemory(requirements, allocate, true, &frame.mMemory) ||
        BindImageMemory(frame.mImage, frame.mMemory) != VK_SUCCESS)
    {
        Log("shared frame memory failed");
        DestroySharedFrame(frame);
        return false;
    }
#if defined(_WIN32)
    VkMemoryGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.memory = frame.mMemory->mMemory;
    handleInfo.handleType = handleType;
    HANDLE handle = nullptr;
    if (sVkGetMemoryWin32Handle(sDevice, &handleInfo, &handle) != VK_SUCCESS || !handle)
    {
        Log("shared frame handle export failed");
        DestroySharedFrame(frame);
        return false;
    }
    frame.mHandle = handle;
    frame.mSize = static_cast<unsigned long long>(requirements.size);
    frame.mWidth = width;
    frame.mHeight = height;
    frame.mValid = true;
    fprintf(stderr, "[vk3d] shared frame %dx%d, %llu bytes, handle %p (opaque win32)\n", width, height,
            frame.mSize, frame.mHandle);
    return true;
#else
    VkMemoryGetFdInfoKHR fdInfo = {};
    fdInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR;
    fdInfo.memory = frame.mMemory->mMemory;
    fdInfo.handleType = handleType;
    int fd = -1;
    if (sVkGetMemoryFd(sDevice, &fdInfo, &fd) != VK_SUCCESS || fd < 0)
    {
        Log("shared frame fd export failed");
        DestroySharedFrame(frame);
        return false;
    }
    frame.mFd = fd;
    frame.mSize = static_cast<unsigned long long>(requirements.size);
    frame.mWidth = width;
    frame.mHeight = height;
    frame.mValid = true;
    {
        // Turn 538: the linear image's own layout for the EGL dma-buf import (pitch and offset), logged with the size.
        VkImageSubresource subresource = {};
        subresource.aspectMask = byModifier ? VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT : VK_IMAGE_ASPECT_COLOR_BIT;
        VkSubresourceLayout layout = {};
        if (sVk.vkGetImageSubresourceLayout)
        {
            sVk.vkGetImageSubresourceLayout(sDevice, frame.mImage, &subresource, &layout);
            frame.mPitch = static_cast<unsigned long long>(layout.rowPitch);
            frame.mOffset = static_cast<unsigned long long>(layout.offset);
        }
    }
    {
        // Turn 538: what the exported descriptor really is (a dma-buf shows as /dmabuf in /proc) — the EGL
        // EGL_LINUX_DMA_BUF_EXT import only takes a dma-buf.
        char link[64] = {};
        char target[256] = {};
        snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
        const ssize_t n = readlink(link, target, sizeof(target) - 1);
        if (n > 0)
        {
            target[n] = 0;
            fprintf(stderr, "[vk3d] shared frame fd %d -> %s\n", fd, target);
        }
    }
    fprintf(stderr, "[vk3d] shared frame %dx%d, %llu bytes, pitch %llu offset %llu, fd %d (%s)\n", width, height,
            frame.mSize, frame.mPitch, frame.mOffset, fd,
            byModifier ? "dma-buf, linear by its modifier" : sExternalMemoryDmaBuf ? "dma-buf" : "opaque fd");
    return true;
#endif
}

// The water mirror target (V4 part 0): half the frame size, RGBA8, sampled with linear clamp — the GL reflection
// FBO's own settings. The reflection shot (WorldShot in mReflectionMode) renders into it and leaves it in
// SHADER_READ_ONLY_OPTIMAL; the colour pass samples it at binding 6 when WorldParams::mWithReflection is set. It
// lives with the device rather than with a shot so the two shots need not share their per-call objects.
VkImage sReflectImage = VK_NULL_HANDLE;
GpuMemory sReflectMemory = VK_NULL_HANDLE;
VkImageView sReflectView = VK_NULL_HANDLE;
VkSampler sReflectSampler = VK_NULL_HANDLE;
int sReflectWidth = 0;
int sReflectHeight = 0;

void DestroyReflectTarget()
{
    if (!sDevice)
    {
        return;
    }
    WaitForCard();
    if (sReflectSampler)
    {
        sVk.vkDestroySampler(sDevice, sReflectSampler, nullptr);
    }
    if (sReflectView)
    {
        sVk.vkDestroyImageView(sDevice, sReflectView, nullptr);
    }
    if (sReflectImage)
    {
        sVk.vkDestroyImage(sDevice, sReflectImage, nullptr);
    }
    if (sReflectMemory)
    {
        FreeMemory(sReflectMemory);
    }
    sReflectSampler = VK_NULL_HANDLE;
    sReflectView = VK_NULL_HANDLE;
    sReflectImage = VK_NULL_HANDLE;
    sReflectMemory = VK_NULL_HANDLE;
    sReflectWidth = 0;
    sReflectHeight = 0;
}

bool EnsureReflectTarget(int width, int height)
{
    if (sReflectImage && sReflectWidth == width && sReflectHeight == height)
    {
        return true;
    }
    DestroyReflectTarget();
    if (!CreateImage(static_cast<unsigned int>(width), static_cast<unsigned int>(height), VK_FORMAT_R8G8B8A8_UNORM,
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                     VK_IMAGE_ASPECT_COLOR_BIT, &sReflectImage, &sReflectMemory, &sReflectView))
    {
        Log("reflection target failed");
        DestroyReflectTarget();
        return false;
    }
    VkSamplerCreateInfo samplerInfo = {};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.maxLod = 0.0f;
    if (sVk.vkCreateSampler(sDevice, &samplerInfo, nullptr, &sReflectSampler) != VK_SUCCESS)
    {
        Log("reflection sampler failed");
        DestroyReflectTarget();
        return false;
    }
    sReflectWidth = width;
    sReflectHeight = height;
    return true;
}

// Turn 359: a SPIR-V file next to the binary (<exe>/shaders/<stage>.spv) is preferred over the embedded copy:
// dropping a recompiled .spv beside the game replaces a shader without a rebuild. The game ships without that folder
// and runs on the embedded modules (turn 1054; -DREG2_VK_RUNTIME_SHADERS=ON makes the build fill it).
// REG2_3D_VKSHADERS names another folder. A file that is missing or not a whole number of 32-bit words is reported
// once and the embedded copy is used.
const std::vector<unsigned int>* LoadShaderFile(const char* pName)
{
    static const std::string sDir = [] {
        if (const char* pEnv = getenv("REG2_3D_VKSHADERS"))
        {
            if (*pEnv)
            {
                return std::string(pEnv);
            }
        }
        std::string dir;
        if (const char* pBase = SDL_GetBasePath())
        {
            dir = pBase;
            if (!dir.empty() && dir[dir.size() - 1] != '/' && dir[dir.size() - 1] != '\\')
            {
                dir += '/';
            }
            dir += "shaders";
        }
        return dir;
    }();
    static std::map<std::string, std::vector<unsigned int> > sFiles;
    if (sDir.empty() || !pName || !*pName)
    {
        return nullptr;
    }
    const std::string key(pName);
    std::map<std::string, std::vector<unsigned int> >::iterator known = sFiles.find(key);
    if (known != sFiles.end())
    {
        return known->second.empty() ? nullptr : &known->second;
    }
    std::string path = sDir + "/" + key + ".spv";
    std::vector<unsigned int> words;
    if (FILE* pFile = fopen(path.c_str(), "rb"))
    {
        fseek(pFile, 0, SEEK_END);
        const long size = ftell(pFile);
        fseek(pFile, 0, SEEK_SET);
        if (size > 0 && (size % 4) == 0)
        {
            words.resize(static_cast<size_t>(size) / 4);
            if (fread(&words[0], 1, static_cast<size_t>(size), pFile) != static_cast<size_t>(size))
            {
                words.clear();
            }
        }
        fclose(pFile);
        if (words.empty())
        {
            PortLog3D("[vk3d] shader file %s is not a SPIR-V module, using the embedded copy\n", path.c_str());
        }
        else if (words[0] != 0x07230203u)
        {
            PortLog3D("[vk3d] shader file %s has no SPIR-V magic, using the embedded copy\n", path.c_str());
            words.clear();
        }
    }
    if (!words.empty())
    {
        static bool sLogged;
        if (!sLogged)
        {
            sLogged = true;
            fprintf(stderr, "[vk3d] shaders loaded from %s (embedded copies are the fallback)\n", sDir.c_str());
        }
    }
    std::map<std::string, std::vector<unsigned int> >::iterator inserted =
        sFiles.insert(std::make_pair(key, words)).first;
    return inserted->second.empty() ? nullptr : &inserted->second;
}

// Turn 1089: the specialization constants of core.glsl (0 the shadow kernel's radius, 1 the fog's layers), written into
// the module's words, so that no pipeline has to carry them.
void SetSpecConstants(std::vector<unsigned int>& words)
{
    const unsigned int values[2] = {static_cast<unsigned int>(PortScene::PcfRadius()),
                                    static_cast<unsigned int>(PortScene::FogSteps())};
    const unsigned int kOpDecorate = 71, kOpSpecConstant = 50, kSpecId = 1;
    unsigned int ids[2] = {0, 0};
    for (size_t at = 5; at < words.size();)
    {
        const unsigned int op = words[at] & 0xffffu, length = words[at] >> 16;
        if (!length || at + length > words.size())
        {
            return;
        }
        if (op == kOpDecorate && length == 4 && words[at + 2] == kSpecId && words[at + 3] < 2)
        {
            ids[words[at + 3]] = words[at + 1];
        }
        else if (op == kOpSpecConstant && length == 4)
        {
            for (int i = 0; i < 2; i++)
            {
                if (ids[i] && ids[i] == words[at + 2])
                {
                    words[at + 3] = values[i];
                }
            }
        }
        at += length;
    }
}

VkShaderModule ShaderModule(const char* pName, const SpvCode& code)
{
    VkShaderModuleCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    const std::vector<unsigned int>* pFile = LoadShaderFile(pName);
    std::vector<unsigned int> words;
    if (pFile)
    {
        words = *pFile;
    }
    else
    {
        words.assign(code.mWords, code.mWords + code.mWordCount);
    }
    SetSpecConstants(words);
    info.codeSize = words.size() * sizeof(unsigned int);
    info.pCode = words.data();
    VkShaderModule module = VK_NULL_HANDLE;
    const bool created = sVk.vkCreateShaderModule(sDevice, &info, nullptr, &module) == VK_SUCCESS;
    // Turn 1055: the shaders' tally (shader_common.hpp).
    PortShader::TallyNote("vulkan", (std::string(pName) + (pFile ? " (file)" : "")).c_str(), created);
    if (!created)
    {
        return VK_NULL_HANDLE;
    }
    return module;
}

// The sky's push constant block (32 floats = 128 bytes, the guaranteed push constant size): the same for SkyShot and
// for the world pass, which draws the sky first into its colour target. k[29] and k[30] carry the lightning flash
// and the bolt's seed; k[31] packs the cloud march counts (steps 5 bits, octaves 3), the hole debug view (1 bit) and
// the target height for the dither coordinate (14 bits), which used to take the last float and the two ints.
struct SkyPush
{
    float mK[32];
};

SkyPush MakeSkyPush(const SkyParams& params)
{
    SkyPush push = {};
    memcpy(&push.mK[0], params.mTop, 3 * sizeof(float));
    memcpy(&push.mK[3], params.mHorizon, 3 * sizeof(float));
    memcpy(&push.mK[6], params.mSunDir, 3 * sizeof(float));
    memcpy(&push.mK[9], params.mSunColour, 3 * sizeof(float));
    memcpy(&push.mK[12], params.mRight, 3 * sizeof(float));
    memcpy(&push.mK[15], params.mUp, 3 * sizeof(float));
    memcpy(&push.mK[18], params.mFwd, 3 * sizeof(float));
    memcpy(&push.mK[21], params.mEye, 3 * sizeof(float));
    push.mK[24] = params.mTanHalf;
    push.mK[25] = params.mAspect;
    push.mK[26] = params.mClouds;
    push.mK[27] = params.mTime;
    push.mK[28] = params.mDay;
    push.mK[29] = params.mFlash;
    push.mK[30] = params.mBoltSeed;
    const int packed = (params.mSteps & 31) | ((params.mOctaves & 7) << 5) | (params.mHoleView > 0.5f ? 256 : 0) |
                       ((params.mPixelHeight & 16383) << 9);
    push.mK[31] = static_cast<float>(packed);
    return push;
}

// Turn 670: which host memory a buffer asks for. Vulkan's host-visible types are not one kind: on a desktop with a
// resizable BAR there is a device-local host-visible one (the GPU reads it from its own memory) and a cached system
// one (the CPU writes it at RAM speed), besides the plain uncached system one the first match used to pick for
// everything. `prefer` is a VkMemoryPropertyFlags set tried first, then the plain host-visible|coherent.
enum HostMemory
{
    kHostPlain = 0,       // host visible | coherent (the old first match: staging copies)
    kHostDeviceLocal = 1, // device local | host visible | coherent (the BAR): buffers the GPU reads every frame
    kHostCached = 2,      // host visible | coherent | cached: blocks the CPU rewrites every shot
};
bool CreateHostBuffer(unsigned int bytes, VkBufferUsageFlags usage, VkBuffer* pBuffer, GpuMemory* pMemory,
                      HostMemory prefer = kHostPlain)
{
    VkBufferCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = bytes > 0 ? bytes : 16u;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (sVk.vkCreateBuffer(sDevice, &info, nullptr, pBuffer) != VK_SUCCESS)
    {
        return false;
    }
    VkMemoryRequirements requirements = {};
    sVk.vkGetBufferMemoryRequirements(sDevice, *pBuffer, &requirements);
    VkMemoryAllocateInfo allocate = {};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.allocationSize = requirements.size;
    allocate.memoryTypeIndex = 0xFFFFFFFFu;
    VkMemoryAllocateFlagsInfo addressFlags = {};
    if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)
    {
        addressFlags.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
        addressFlags.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        allocate.pNext = &addressFlags;
    }
    const char* pHostMem = getenv("REG2_3D_VKHOSTMEM");
    const bool sNoPref = pHostMem != nullptr && *pHostMem && atoi(pHostMem) == 0;
    if (!sNoPref && prefer == kHostDeviceLocal)
    {
        allocate.memoryTypeIndex = MemoryType(requirements.memoryTypeBits,
                                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
                                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                  VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    else if (!sNoPref && prefer == kHostCached)
    {
        allocate.memoryTypeIndex = MemoryType(requirements.memoryTypeBits,
                                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                  VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                                  VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    }
    if (allocate.memoryTypeIndex == 0xFFFFFFFFu)
    {
        allocate.memoryTypeIndex = MemoryType(requirements.memoryTypeBits,
                                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    if (getenv("REG2_3D_VKHOSTDBG") && allocate.memoryTypeIndex < sMemory.memoryTypeCount)
    {
        const VkMemoryType& type = sMemory.memoryTypes[allocate.memoryTypeIndex];
        fprintf(stderr, "[vk3d] host buffer %u bytes (want %d): memory type %u (flags 0x%x), heap %u\n", bytes,
                static_cast<int>(prefer), allocate.memoryTypeIndex, static_cast<unsigned int>(type.propertyFlags),
                type.heapIndex);
    }
    const unsigned int plainType = MemoryType(
        requirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    bool allocated = allocate.memoryTypeIndex != 0xFFFFFFFFu && AllocateMemory(requirements, allocate, false, pMemory);
    if (!allocated && plainType != 0xFFFFFFFFu && plainType != allocate.memoryTypeIndex)
    {
        // The preferred heap is full (a 256 MB BAR, for one): the plain host memory does the same, slower.
        allocate.memoryTypeIndex = plainType;
        allocated = AllocateMemory(requirements, allocate, false, pMemory);
    }
    if (!allocated)
    {
        sVk.vkDestroyBuffer(sDevice, *pBuffer, nullptr);
        *pBuffer = VK_NULL_HANDLE;
        return false;
    }
    if (BindBufferMemory(*pBuffer, *pMemory) != VK_SUCCESS)
    {
        FreeMemory(*pMemory);
        sVk.vkDestroyBuffer(sDevice, *pBuffer, nullptr);
        *pBuffer = VK_NULL_HANDLE;
        *pMemory = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

bool UploadBuffer(VkBuffer buffer, GpuMemory memory, const void* pData, unsigned int bytes)
{
    void* pMapped = nullptr;
    if (MapMemory(memory, &pMapped) != VK_SUCCESS)
    {
        return false;
    }
    memcpy(pMapped, pData, bytes);
    return true;
}

// Turn 668: one ModelFrame block (PortVkModels::Block's layout) written straight into host memory — the 19 rows
// and the attach matrix, 368 B. Turn 717: the 48 bone matrices are not part of it any more: they are written once per
// pose into a bone buffer of their own (WriteBoneBlock) and the draw binds that block at binding 15. A pedestrian's
// dozen meshes share one pose, so the shot used to copy 3 KB into every one of their blocks.
void WriteModelBlock(unsigned char* pDst, const PortVkModels::Draw& draw)
{
    memcpy(pDst, &draw.mRows[0][0], sizeof(draw.mRows));
    memcpy(pDst + offsetof(PortVkModels::Block, mAttachMatrix), draw.mAttachMatrix, sizeof(draw.mAttachMatrix));
}

void WriteBoneBlock(unsigned char* pDst, const float* pBones)
{
    // Whole column-major matrices in, three rows a joint out.
    float rows[PortVkModels::kMaxBones * 12];
    PortVkModels::BoneRows(pBones, PortVkModels::kMaxBones, rows);
    static_assert(sizeof(rows) == sizeof(PortVkModels::BoneBlock), "one bone block");
    memcpy(pDst, rows, sizeof(rows));
}

void CmdTransition(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, unsigned int baseMip,
                   unsigned int levelCount, VkImageLayout oldLayout, VkImageLayout newLayout,
                   VkPipelineStageFlags srcStage, VkAccessFlags srcAccess, VkPipelineStageFlags dstStage,
                   VkAccessFlags dstAccess)
{
    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = aspect;
    barrier.subresourceRange.baseMipLevel = baseMip;
    barrier.subresourceRange.levelCount = levelCount;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    sVk.vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

// The part of a picture of width x height that is drawn (WorldParams::mEyePart).
VkRect2D PartOf(const WorldParams& params, int width, int height)
{
    VkRect2D rect = {{0, 0}, {static_cast<uint32_t>(width), static_cast<uint32_t>(height)}};
    const float* p = params.mEyePart;
    if (params.mEyeImage && !params.mReflectionMode && p[2] > p[0] && p[3] > p[1])
    {
        const auto side = [](float share, int size, bool up) {
            const float at = share * static_cast<float>(size);
            const int whole = static_cast<int>(up ? ceilf(at) : floorf(at));
            return whole < 0 ? 0 : (whole > size ? size : whole);
        };
        const int x = side(p[0], width, false), y = side(p[1], height, false);
        rect.offset = {x, y};
        rect.extent = {static_cast<uint32_t>(side(p[2], width, true) - x), static_cast<uint32_t>(side(p[3], height, true) - y)};
    }
    return rect;
}

// A compute pass of 8 x 8 groups over a part of its picture. Its pipeline has VK_PIPELINE_CREATE_DISPATCH_BASE_BIT.
void DispatchPart(VkCommandBuffer commands, const VkRect2D& part)
{
    const uint32_t x = static_cast<uint32_t>(part.offset.x) / 8, y = static_cast<uint32_t>(part.offset.y) / 8;
    sVk.vkCmdDispatchBase(commands, x, y, 0, (static_cast<uint32_t>(part.offset.x) + part.extent.width + 7) / 8 - x,
                          (static_cast<uint32_t>(part.offset.y) + part.extent.height + 7) / 8 - y, 1);
}

// Turn 1216: the vertices as the card holds them: 28 bytes of the level's 36, 44 of a model's 64. A card that shares its
// memory with the processor reads them for every shadow map again. The coordinates of the level stay floats: the sea and the
// fallback floor lie in the same buffer, and theirs run over the whole map.
struct WorldVertex
{
    float mPos[3];
    uint32_t mNrm; // WorldNormalFormat()
    float mUv[2];
    float mShade;
};
struct ModelVertex
{
    float mPos[3];
    int16_t mNrm[4]; // its length is a shade (models.vert.glsl)
    float mUv[2];
    uint16_t mJoints[4]; // 65535 = none; a car's hold two bytes of its dents
    uint16_t mWeights[4]; // half floats
};
static_assert(sizeof(WorldVertex) == 28 && sizeof(ModelVertex) == 44, "no gaps: the shaders count in words");
const VkVertexInputAttributeDescription kModelAttributes[5] = {
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(ModelVertex, mPos)},
    {1, 0, VK_FORMAT_R16G16B16A16_SNORM, offsetof(ModelVertex, mNrm)},
    {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(ModelVertex, mUv)},
    {3, 0, VK_FORMAT_R16G16B16A16_UINT, offsetof(ModelVertex, mJoints)},
    {4, 0, VK_FORMAT_R16G16B16A16_SFLOAT, offsetof(ModelVertex, mWeights)}};

#include "vk3d_rays.inl"
#include "vk3d_gather.inl"
#include "vk3d_taa.inl"
#include "vk3d_eye_blur.inl"
#include "vk3d_eye_clock.inl"
EyeClock sEyeClock;
double sWaitedMs; // the processor's waits for the card (EyeFrameMs)
#include "vk3d_clouds.inl"
bool sTraceAvailable; // turn 1011: PATH TRACING: the device can do it (ray queries, vertex stages that write)
bool sTaaRefused;     // the temporal anti-aliasing could not be built
bool sTraceFailed;    // and it could not after all: the frames go on without

// Ten bits an axis where the device reads them (every desktop card), else the eight that all must.
VkFormat WorldNormalFormat()
{
    VkFormatProperties properties = {};
    sVk.vkGetPhysicalDeviceFormatProperties(sPhysical, VK_FORMAT_A2B10G10R10_SNORM_PACK32, &properties);
    return properties.bufferFeatures & VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT ? VK_FORMAT_A2B10G10R10_SNORM_PACK32
                                                                           : VK_FORMAT_R8G8B8A8_SNORM;
}

void PackWorldVertices(WorldVertex* pOut, const PortWorld3D::VulkanVertex* pFrom, int count)
{
    const bool ten = WorldNormalFormat() == VK_FORMAT_A2B10G10R10_SNORM_PACK32;
    for (int v = 0; v < count; v++)
    {
        const PortWorld3D::VulkanVertex& from = pFrom[v];
        const WorldVertex vertex = {{from.mPos[0], from.mPos[1], from.mPos[2]},
                                    ten ? PortPacked::Normal(from.mNrm) : PortPacked::NormalBytes(from.mNrm),
                                    {from.mUv[0], from.mUv[1]},
                                    from.mShade};
        pOut[v] = vertex; // write-combined memory: whole and in order
    }
}

// One sampled RGBA8 texture of the world pass, with its staging buffer (freed after the upload was submitted).
struct WorldTexture
{
    VkImage mImage = VK_NULL_HANDLE;
    GpuMemory mMemory = VK_NULL_HANDLE;
    VkImageView mView = VK_NULL_HANDLE;
    VkBuffer mStaging = VK_NULL_HANDLE;
    GpuMemory mStagingMemory = VK_NULL_HANDLE;
    unsigned int mWidth = 0;
    unsigned int mHeight = 0;
    unsigned int mMips = 1;
};

bool CreateWorldTexture(const unsigned char* pPixels, int width, int height, WorldTexture* pOut,
                        bool mipMapped = true)
{
    pOut->mWidth = static_cast<unsigned int>(width);
    pOut->mHeight = static_cast<unsigned int>(height);
    unsigned int mips = 1;
    if (mipMapped)
    {
        for (unsigned int m = static_cast<unsigned int>(width > height ? width : height); m > 1; m >>= 1)
        {
            mips++;
        }
    }
    pOut->mMips = mips;
    VkImageCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = VK_FORMAT_R8G8B8A8_UNORM;
    info.extent.width = pOut->mWidth;
    info.extent.height = pOut->mHeight;
    info.extent.depth = 1;
    info.mipLevels = mips;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (sVk.vkCreateImage(sDevice, &info, nullptr, &pOut->mImage) != VK_SUCCESS)
    {
        return false;
    }
    VkMemoryRequirements requirements = {};
    sVk.vkGetImageMemoryRequirements(sDevice, pOut->mImage, &requirements);
    VkMemoryAllocateInfo allocate = {};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.allocationSize = requirements.size;
    allocate.memoryTypeIndex = MemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (allocate.memoryTypeIndex == 0xFFFFFFFFu ||
        !AllocateMemory(requirements, allocate, true, &pOut->mMemory) ||
        BindImageMemory(pOut->mImage, pOut->mMemory) != VK_SUCCESS)
    {
        return false;
    }
    VkImageViewCreateInfo view = {};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = pOut->mImage;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = VK_FORMAT_R8G8B8A8_UNORM;
    view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view.subresourceRange.levelCount = mips;
    view.subresourceRange.layerCount = 1;
    if (sVk.vkCreateImageView(sDevice, &view, nullptr, &pOut->mView) != VK_SUCCESS)
    {
        return false;
    }
    const unsigned int bytes = pOut->mWidth * pOut->mHeight * 4u;
    if (!CreateHostBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &pOut->mStaging, &pOut->mStagingMemory))
    {
        return false;
    }
    return UploadBuffer(pOut->mStaging, pOut->mStagingMemory, pPixels, bytes);
}

void DestroyWorldTexture(WorldTexture* pTex)
{
    if (pTex->mStaging)
    {
        sVk.vkDestroyBuffer(sDevice, pTex->mStaging, nullptr);
    }
    if (pTex->mStagingMemory)
    {
        FreeMemory(pTex->mStagingMemory);
    }
    if (pTex->mView)
    {
        sVk.vkDestroyImageView(sDevice, pTex->mView, nullptr);
    }
    if (pTex->mImage)
    {
        sVk.vkDestroyImage(sDevice, pTex->mImage, nullptr);
    }
    if (pTex->mMemory)
    {
        FreeMemory(pTex->mMemory);
    }
    *pTex = WorldTexture();
}

// Records the staging copy and the mip chain (a linear blit per level, the same chain the GL side builds with
// glGenerateMipmap). The image is left SHADER_READ_ONLY_OPTIMAL.
void RecordWorldTextureUpload(VkCommandBuffer cmd, WorldTexture* pTex)
{
    CmdTransition(cmd, pTex->mImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, pTex->mMips, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0,
                  VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkBufferImageCopy region = {};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent.width = pTex->mWidth;
    region.imageExtent.height = pTex->mHeight;
    region.imageExtent.depth = 1;
    sVk.vkCmdCopyBufferToImage(cmd, pTex->mStaging, pTex->mImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    if (pTex->mMips <= 1)
    {
        CmdTransition(cmd, pTex->mImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        return;
    }
    CmdTransition(cmd, pTex->mImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    for (unsigned int level = 1; level < pTex->mMips; level++)
    {
        int srcW = static_cast<int>(pTex->mWidth >> (level - 1));
        int srcH = static_cast<int>(pTex->mHeight >> (level - 1));
        int dstW = static_cast<int>(pTex->mWidth >> level);
        int dstH = static_cast<int>(pTex->mHeight >> level);
        if (srcW < 1) { srcW = 1; }
        if (srcH < 1) { srcH = 1; }
        if (dstW < 1) { dstW = 1; }
        if (dstH < 1) { dstH = 1; }
        VkImageBlit blit = {};
        blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.srcSubresource.mipLevel = level - 1;
        blit.srcSubresource.layerCount = 1;
        blit.srcOffsets[1].x = srcW;
        blit.srcOffsets[1].y = srcH;
        blit.srcOffsets[1].z = 1;
        blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.dstSubresource.mipLevel = level;
        blit.dstSubresource.layerCount = 1;
        blit.dstOffsets[1].x = dstW;
        blit.dstOffsets[1].y = dstH;
        blit.dstOffsets[1].z = 1;
        sVk.vkCmdBlitImage(cmd, pTex->mImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pTex->mImage,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        CmdTransition(cmd, pTex->mImage, VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        CmdTransition(cmd, pTex->mImage, VK_IMAGE_ASPECT_COLOR_BIT, level, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    }
    CmdTransition(cmd, pTex->mImage, VK_IMAGE_ASPECT_COLOR_BIT, pTex->mMips - 1, 1,
                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
}

// V5: the world pass's GPU copy of the static level data — the tile textures, the water specular map, the dummy texel
// and the whole vertex buffer of the batches, the fallback floor and the sea ring. They are the same in every shot of
// a bake, so they are built once and kept across shots; a shot borrows them (WorldObjects copies the handles and does
// not destroy them). The cache is rebuilt with a new tile set (PortWorld3D::VulkanTileGeneration), the vertex buffer
// alone when the world is baked again (VulkanGeneration) or the vertex count changes. All is freed in Shutdown.
struct ShotWorldCache
{
    bool mValid = false;
    unsigned int mGeneration = 0;
    unsigned int mVertexGeneration = 0;
    unsigned int mPatchVersion = 0; // the patches of that bake which are in the buffer (PortWorld3D::VulkanPatchVersion)
    unsigned int mVertexCount = 0;
    VkBuffer mVertexBuffer = VK_NULL_HANDLE;
    GpuMemory mVertexMemory = VK_NULL_HANDLE;
    std::vector<WorldTexture> mTiles;
    // Turn 543: one relief map per tile (only the tiles that have one; the rest bind mFlatNormal), sampled clamped.
    std::vector<WorldTexture> mTileNormals;
    // Turn 831: one specular map per tile (only the tiles that have one; the rest bind mFlatSpec).
    std::vector<WorldTexture> mTileSpecs;
    WorldTexture mFlatNormal;
    WorldTexture mFlatSpec;
    WorldTexture mWaterSpec;
    WorldTexture mDummy;
    bool mFreshTiles = false;
    bool mFreshVertices = false;
};
ShotWorldCache sWorldCache;

// Turn 457: the world batches' metadata (vertex offset, tile index, bounds) per bake. VulkanBatchAt does a texture
// map lookup for every batch, and the per-shot walk over all ~9 000 batches did that twice a frame (the `buffers`
// step of REG2_3D_VULKANFRAMEDBG measured ~1.3 ms per shot); the list is now built once per generation, and again
// when an animated tile or a door shows its next frame, and both shots (and the reflection shot) share it.
struct ShotWorldBatches
{
    unsigned int mGeneration = ~0u;
    unsigned int mPatchVersion = 0;
    unsigned int mArtVersion = 0;
    int mBatchCount = -1;
    std::vector<PortWorld3D::VulkanBatch> mBatches;
    std::vector<unsigned int> mFirst;
    unsigned int mTotalVertices = 0;
    PortWorld3D::VulkanBatch mGround = {};
    unsigned int mGroundFirst = 0;
    PortWorld3D::VulkanBatch mOcean = {};
    unsigned int mOceanFirst = 0;
};
ShotWorldBatches sWorldBatches;

void EnsureWorldBatches(int batchCount)
{
    const unsigned int generation = PortWorld3D::VulkanGeneration();
    const unsigned int artVersion = PortWorld3D::TileArtVersion();
    const unsigned int patchVersion = PortWorld3D::VulkanPatchVersion();
    if (sWorldBatches.mGeneration == generation && sWorldBatches.mPatchVersion == patchVersion &&
        sWorldBatches.mArtVersion == artVersion &&
        sWorldBatches.mBatchCount == batchCount)
    {
        return;
    }
    sWorldBatches.mGeneration = generation;
    sWorldBatches.mPatchVersion = patchVersion;
    sWorldBatches.mArtVersion = artVersion;
    sWorldBatches.mBatchCount = batchCount;
    sWorldBatches.mBatches.assign(static_cast<size_t>(batchCount), PortWorld3D::VulkanBatch());
    sWorldBatches.mFirst.assign(static_cast<size_t>(batchCount), 0u);
    // The batches lie where the bake put them (a patch moves some, and leaves gaps); the floor and the sea come after
    // the room a patch has.
    unsigned int total = static_cast<unsigned int>(PortWorld3D::VulkanVertexCapacity());
    for (int i = 0; i < batchCount; i++)
    {
        PortWorld3D::VulkanBatch& batch = sWorldBatches.mBatches[static_cast<size_t>(i)];
        if (!PortWorld3D::VulkanBatchAt(i, &batch))
        {
            batch = PortWorld3D::VulkanBatch();
        }
        sWorldBatches.mFirst[static_cast<size_t>(i)] = static_cast<unsigned int>(batch.mFirst);
    }
    sWorldBatches.mGround = PortWorld3D::VulkanBatch();
    sWorldBatches.mGroundFirst = total;
    if (PortWorld3D::VulkanGround(&sWorldBatches.mGround) && sWorldBatches.mGround.mVertexCount > 0 &&
        sWorldBatches.mGround.mVertices)
    {
        total += static_cast<unsigned int>(sWorldBatches.mGround.mVertexCount);
    }
    else
    {
        sWorldBatches.mGround = PortWorld3D::VulkanBatch();
    }
    sWorldBatches.mOcean = PortWorld3D::VulkanBatch();
    sWorldBatches.mOceanFirst = total;
    if (PortWorld3D::VulkanOcean(&sWorldBatches.mOcean) && sWorldBatches.mOcean.mVertexCount > 0 &&
        sWorldBatches.mOcean.mVertices)
    {
        total += static_cast<unsigned int>(sWorldBatches.mOcean.mVertexCount);
    }
    else
    {
        sWorldBatches.mOcean = PortWorld3D::VulkanBatch();
    }
    sWorldBatches.mTotalVertices = total;
}

void FreeWorldTextureStaging(WorldTexture* pTex)
{
    if (pTex->mStaging)
    {
        sVk.vkDestroyBuffer(sDevice, pTex->mStaging, nullptr);
        pTex->mStaging = VK_NULL_HANDLE;
    }
    if (pTex->mStagingMemory)
    {
        FreeMemory(pTex->mStagingMemory);
        pTex->mStagingMemory = VK_NULL_HANDLE;
    }
}

void DestroyWorldCache()
{
    if (!sDevice)
    {
        return;
    }
    WaitForCard();
    // Turn 797: the GPU cache of the world is gone — with the CPU copies dropped after the upload (MarkVulkanUploaded)
    // there is nothing left to rebuild it from, so the world layer is told to have the level baked again.
    PortWorld3D::InvalidateVulkanUpload();
    FreeWorldTextureStaging(&sWorldCache.mDummy);
    FreeWorldTextureStaging(&sWorldCache.mWaterSpec);
    FreeWorldTextureStaging(&sWorldCache.mFlatNormal);
    DestroyWorldTexture(&sWorldCache.mDummy);
    DestroyWorldTexture(&sWorldCache.mWaterSpec);
    DestroyWorldTexture(&sWorldCache.mFlatNormal);
    DestroyWorldTexture(&sWorldCache.mFlatSpec);
    for (size_t i = 0; i < sWorldCache.mTiles.size(); i++)
    {
        DestroyWorldTexture(&sWorldCache.mTiles[i]);
    }
    sWorldCache.mTiles.clear();
    for (size_t i = 0; i < sWorldCache.mTileNormals.size(); i++)
    {
        DestroyWorldTexture(&sWorldCache.mTileNormals[i]);
    }
    sWorldCache.mTileNormals.clear();
    for (size_t i = 0; i < sWorldCache.mTileSpecs.size(); i++)
    {
        DestroyWorldTexture(&sWorldCache.mTileSpecs[i]);
    }
    sWorldCache.mTileSpecs.clear();
    if (sWorldCache.mVertexBuffer)
    {
        sVk.vkDestroyBuffer(sDevice, sWorldCache.mVertexBuffer, nullptr);
    }
    if (sWorldCache.mVertexMemory)
    {
        FreeMemory(sWorldCache.mVertexMemory);
    }
    sWorldCache = ShotWorldCache();
    sWorldBatches = ShotWorldBatches();
}

// Builds (or reuses) the tile textures, the dummy texel and the water specular map. *pFresh says this call built
// them: the shot then records their uploads and frees the staging buffers after the submit.
bool EnsureWorldTextures(int tileCount, bool* pFresh)
{
    const unsigned int generation = PortWorld3D::VulkanTileGeneration();
    if (sWorldCache.mValid && sWorldCache.mGeneration == generation &&
        static_cast<int>(sWorldCache.mTiles.size()) == tileCount && !sWorldCache.mTiles.empty() &&
        static_cast<int>(sWorldCache.mTileNormals.size()) == tileCount &&
        static_cast<int>(sWorldCache.mTileSpecs.size()) == tileCount)
    {
        *pFresh = false;
        return true;
    }
    DestroyWorldCache();
    sWorldCache.mTiles.resize(static_cast<size_t>(tileCount));
    sWorldCache.mTileNormals.resize(static_cast<size_t>(tileCount));
    sWorldCache.mTileSpecs.resize(static_cast<size_t>(tileCount));
    for (int i = 0; i < tileCount; i++)
    {
        PortWorld3D::VulkanTile tile = {};
        if (!PortWorld3D::VulkanTileAt(i, &tile) || !tile.mPixels)
        {
            // Turn 797: no pixels — the CPU copies were dropped after an upload and the cache is being built again
            // without a new bake. Invalidate so BakeWorld re-bakes the level (the next frame).
            Log("world tile pixels are gone: re-bake needed");
            DestroyWorldCache();
            return false;
        }
        if (!CreateWorldTexture(reinterpret_cast<const unsigned char*>(tile.mPixels), tile.mWidth, tile.mHeight,
                                &sWorldCache.mTiles[static_cast<size_t>(i)], true))
        {
            Log("world tile texture failed");
            DestroyWorldCache();
            return false;
        }
        if (tile.mBumpPixels && tile.mBumpWidth > 0 && tile.mBumpHeight > 0)
        {
            if (!CreateWorldTexture(reinterpret_cast<const unsigned char*>(tile.mBumpPixels), tile.mBumpWidth,
                                    tile.mBumpHeight, &sWorldCache.mTileNormals[static_cast<size_t>(i)], true))
            {
                Log("world tile relief texture failed");
                DestroyWorldCache();
                return false;
            }
        }
        if (tile.mSpecPixels && tile.mSpecWidth > 0 && tile.mSpecHeight > 0)
        {
            if (!CreateWorldTexture(reinterpret_cast<const unsigned char*>(tile.mSpecPixels), tile.mSpecWidth,
                                    tile.mSpecHeight, &sWorldCache.mTileSpecs[static_cast<size_t>(i)], true))
            {
                Log("world tile specular texture failed");
                DestroyWorldCache();
                return false;
            }
        }
    }
    const unsigned char dummyPixel[4] = {255, 255, 255, 255};
    if (!CreateWorldTexture(dummyPixel, 1, 1, &sWorldCache.mDummy, true))
    {
        Log("dummy texture failed");
        DestroyWorldCache();
        return false;
    }
    // Turn 543: the flat normal (0, 0, 1) and a mid height, for every tile without a relief map (cut-out art, a tile
    // the relief builder skipped, bump off).
    const unsigned char flatNormalPixel[4] = {128, 128, 255, 128};
    if (!CreateWorldTexture(flatNormalPixel, 1, 1, &sWorldCache.mFlatNormal, false))
    {
        Log("flat normal texture failed");
        DestroyWorldCache();
        return false;
    }
    // Turn 831: the matte specular map (no strength, low gloss) for every tile without one of its own.
    const unsigned char flatSpecPixel[4] = {0, 40, 0, 255};
    if (!CreateWorldTexture(flatSpecPixel, 1, 1, &sWorldCache.mFlatSpec, false))
    {
        Log("flat specular texture failed");
        DestroyWorldCache();
        return false;
    }
    int waterSize = 0;
    std::vector<unsigned char> waterPixels;
    PortScene::WaterSpecularPixels(&waterSize, &waterPixels);
    if (waterSize <= 0 || !CreateWorldTexture(&waterPixels[0], waterSize, waterSize, &sWorldCache.mWaterSpec, true))
    {
        Log("water specular map failed");
        DestroyWorldCache();
        return false;
    }
    sWorldCache.mGeneration = generation;
    sWorldCache.mValid = true;
    sWorldCache.mFreshTiles = true;
    *pFresh = true;
    return true;
}

// Builds (or reuses) the world vertex buffer; the caller fills it when *pFresh is true.
bool EnsureWorldVertexBuffer(unsigned int totalVertices, bool* pFresh)
{
    const unsigned int generation = PortWorld3D::VulkanGeneration();
    if (sWorldCache.mVertexBuffer && sWorldCache.mVertexGeneration == generation &&
        sWorldCache.mVertexCount == totalVertices)
    {
        *pFresh = false;
        return true;
    }
    WaitForCard();
    if (sWorldCache.mVertexBuffer)
    {
        sVk.vkDestroyBuffer(sDevice, sWorldCache.mVertexBuffer, nullptr);
        sWorldCache.mVertexBuffer = VK_NULL_HANDLE;
    }
    if (sWorldCache.mVertexMemory)
    {
        FreeMemory(sWorldCache.mVertexMemory);
        sWorldCache.mVertexMemory = VK_NULL_HANDLE;
    }
    sWorldCache.mVertexCount = 0;
    if (totalVertices == 0)
    {
        *pFresh = false;
        return true;
    }
    const unsigned int vertexBytes =
        totalVertices * static_cast<unsigned int>(sizeof(WorldVertex));
    // Turn 670: the world's vertices are read by the GPU every frame (tens of MB at a junction): the device-local
    // host-visible memory (the BAR) when the device has it, so the reads do not cross PCIe.
    VkBufferUsageFlags usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
#if defined(REG2_VK_RAYS)
    if (sRaysAvailable) // turn 1004: the ray scene is built from the same vertices
    {
        usage |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                 VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    }
#endif
    if (!CreateHostBuffer(vertexBytes, usage, &sWorldCache.mVertexBuffer,
                          &sWorldCache.mVertexMemory, kHostDeviceLocal))
    {
        Log("world vertex buffer failed");
        return false;
    }
    sWorldCache.mVertexGeneration = generation;
    sWorldCache.mPatchVersion = PortWorld3D::VulkanPatchVersion(); // the copies it is filled from have them all
    sWorldCache.mVertexCount = totalVertices;
    sWorldCache.mFreshVertices = true;
    *pFresh = true;
    return true;
}

// Writes the batches a patch of the level changed (PortWorld3D::Patch) into the vertex buffer, once no shot reads it.
bool PatchWorldVertexBuffer()
{
    const unsigned int version = PortWorld3D::VulkanPatchVersion();
    if (sWorldCache.mFreshVertices || sWorldCache.mPatchVersion == version)
    {
        return true;
    }
    WaitForCard();
    void* pMapped = nullptr;
    if (MapMemory(sWorldCache.mVertexMemory, &pMapped) != VK_SUCCESS)
    {
        Log("world vertex map failed");
        return false;
    }
    for (int i = 0; i < PortWorld3D::VulkanPatchCount(); i++)
    {
        int first = 0, count = 0;
        const PortWorld3D::VulkanVertex* pVertices = PortWorld3D::VulkanPatchAt(i, &first, &count);
        PackWorldVertices(static_cast<WorldVertex*>(pMapped) + first, pVertices, count);
    }
    PortWorld3D::ClearVulkanPatches();
    sWorldCache.mPatchVersion = version;
    return true;
}

// Turn 292: the top-down view's baked ambient occlusion volumes, uploaded as 3D images so the Vulkan world pass
// darkens with the very volumes the GL 3D world and the top-down scene shader sample (SceneOcclusion in
// lighting.glsl). The renderer re-bakes them only when the map's blocks change (PortPass3D::AoVolumeGeneration), so
// the images are kept across shots; a 1x1x1 zero volume stands in for a missing volume (AO off, classic mode).
struct AoVolume
{
    VkImage mImage = VK_NULL_HANDLE;
    GpuMemory mMemory = VK_NULL_HANDLE;
    VkImageView mView = VK_NULL_HANDLE;
    VkBuffer mStaging = VK_NULL_HANDLE;
    GpuMemory mStagingMemory = VK_NULL_HANDLE;
    unsigned int mWidth = 0;
    unsigned int mHeight = 0;
    unsigned int mDepth = 0;
};

struct ShotAOCache
{
    bool mValid = false;
    bool mHasVolumes = false;
    unsigned int mGeneration = 0;
    int mGrid[3] = {0, 0, 0};
    AoVolume mSides;
    AoVolume mUp;
    AoVolume mDummy;
    VkSampler mSampler = VK_NULL_HANDLE;
    bool mFresh = false;
    // The volumes' whole bake these images were made for (they are kept while only a part is worked out again), and the
    // part a shot has to copy into them: x, y, width, height; no width for all of it.
    int mWholeGeneration = 0;
    int mPart[4] = {0, 0, 0, 0};
};
ShotAOCache sAoCache;

void FreeAoVolumeStaging(AoVolume* pVolume)
{
    if (pVolume->mStaging)
    {
        sVk.vkDestroyBuffer(sDevice, pVolume->mStaging, nullptr);
        pVolume->mStaging = VK_NULL_HANDLE;
    }
    if (pVolume->mStagingMemory)
    {
        FreeMemory(pVolume->mStagingMemory);
        pVolume->mStagingMemory = VK_NULL_HANDLE;
    }
}

void DestroyAoVolume(AoVolume* pVolume)
{
    FreeAoVolumeStaging(pVolume);
    if (pVolume->mView)
    {
        sVk.vkDestroyImageView(sDevice, pVolume->mView, nullptr);
    }
    if (pVolume->mImage)
    {
        sVk.vkDestroyImage(sDevice, pVolume->mImage, nullptr);
    }
    if (pVolume->mMemory)
    {
        FreeMemory(pVolume->mMemory);
    }
    *pVolume = AoVolume();
}

void DestroyAOCache()
{
    if (!sDevice)
    {
        return;
    }
    WaitForCard();
    DestroyAoVolume(&sAoCache.mDummy);
    DestroyAoVolume(&sAoCache.mUp);
    DestroyAoVolume(&sAoCache.mSides);
    if (sAoCache.mSampler)
    {
        sVk.vkDestroySampler(sDevice, sAoCache.mSampler, nullptr);
    }
    sAoCache = ShotAOCache();
}

bool CreateAoVolume(const unsigned char* pPixels, unsigned int width, unsigned int height, unsigned int depth,
                    AoVolume* pOut)
{
    pOut->mWidth = width;
    pOut->mHeight = height;
    pOut->mDepth = depth;
    VkImageCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_3D;
    info.format = VK_FORMAT_R8G8B8A8_UNORM;
    info.extent.width = width;
    info.extent.height = height;
    info.extent.depth = depth;
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (sVk.vkCreateImage(sDevice, &info, nullptr, &pOut->mImage) != VK_SUCCESS)
    {
        return false;
    }
    VkMemoryRequirements requirements = {};
    sVk.vkGetImageMemoryRequirements(sDevice, pOut->mImage, &requirements);
    VkMemoryAllocateInfo allocate = {};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.allocationSize = requirements.size;
    allocate.memoryTypeIndex = MemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (allocate.memoryTypeIndex == 0xFFFFFFFFu ||
        !AllocateMemory(requirements, allocate, true, &pOut->mMemory) ||
        BindImageMemory(pOut->mImage, pOut->mMemory) != VK_SUCCESS)
    {
        return false;
    }
    VkImageViewCreateInfo view = {};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = pOut->mImage;
    view.viewType = VK_IMAGE_VIEW_TYPE_3D;
    view.format = VK_FORMAT_R8G8B8A8_UNORM;
    view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view.subresourceRange.levelCount = 1;
    view.subresourceRange.layerCount = 1;
    if (sVk.vkCreateImageView(sDevice, &view, nullptr, &pOut->mView) != VK_SUCCESS)
    {
        return false;
    }
    const unsigned int bytes = width * height * depth * 4u;
    if (!CreateHostBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &pOut->mStaging, &pOut->mStagingMemory))
    {
        return false;
    }
    if (pPixels)
    {
        return UploadBuffer(pOut->mStaging, pOut->mStagingMemory, pPixels, bytes);
    }
    // A volume that was asked for without pixels (the stand-in): zeroed, so an unexpected sample darkens nothing.
    void* pMapped = nullptr;
    if (MapMemory(pOut->mStagingMemory, &pMapped) != VK_SUCCESS)
    {
        return false;
    }
    memset(pMapped, 0, bytes);
    return true;
}

bool CreateAoVolumeSampler(VkSampler* pSampler)
{
    VkSamplerCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.maxLod = 0.0f;
    return sVk.vkCreateSampler(sDevice, &info, nullptr, pSampler) == VK_SUCCESS;
}

// Some blocks changed: the part of the volumes that was worked out again goes into the images there are. False when it
// takes new ones.
bool PatchAOTextures(unsigned int generation)
{
    if (!sAoCache.mValid || !sAoCache.mHasVolumes ||
        sAoCache.mWholeGeneration != PortPass3D::AoVolumeWholeGeneration())
    {
        return false;
    }
    WaitForCard();
    if (sAoCache.mFresh) // no shot has taken the last upload yet
    {
        return false;
    }
    int box[4] = {0, 0, 0, 0};
    if (!PortPass3D::TakeAoVolumeChange(box))
    {
        return false;
    }
    std::vector<unsigned char> pixels;
    AoVolume* const volumes[2] = {&sAoCache.mSides, &sAoCache.mUp};
    for (int i = 0; i < 2; i++)
    {
        int grid[3] = {0, 0, 0};
        if (!PortPass3D::AoVolumePixels(i, &pixels, grid, box) ||
            !CreateHostBuffer(static_cast<unsigned int>(pixels.size()), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                              &volumes[i]->mStaging, &volumes[i]->mStagingMemory) ||
            !UploadBuffer(volumes[i]->mStaging, volumes[i]->mStagingMemory, &pixels[0],
                          static_cast<unsigned int>(pixels.size())))
        {
            return false;
        }
    }
    memcpy(sAoCache.mPart, box, sizeof(box));
    sAoCache.mGeneration = generation;
    sAoCache.mFresh = true;
    return true;
}

// Keeps the AO volumes in step with the renderer: rebuilt when it re-bakes them (the generation moves), uploaded by
// the shot that asked for them (*pFresh).
bool EnsureAOTextures(bool* pFresh)
{
    *pFresh = false;
    const unsigned int generation = PortPass3D::AoVolumeGeneration();
    if (sAoCache.mValid && sAoCache.mGeneration == generation)
    {
        return true;
    }
    if (PatchAOTextures(generation))
    {
        *pFresh = true;
        return true;
    }
    DestroyAOCache();
    int stale[4];
    PortPass3D::TakeAoVolumeChange(stale); // it is in the pixels read below
    sAoCache.mWholeGeneration = PortPass3D::AoVolumeWholeGeneration();
    if (!CreateAoVolume(nullptr, 1, 1, 1, &sAoCache.mDummy) || !CreateAoVolumeSampler(&sAoCache.mSampler))
    {
        Log("AO dummy volume failed");
        DestroyAOCache();
        return false;
    }
    int sidesGrid[3] = {0, 0, 0};
    int upGrid[3] = {0, 0, 0};
    std::vector<unsigned char> sidesPixels;
    std::vector<unsigned char> upPixels;
    if (PortPass3D::AoVolumePixels(0, &sidesPixels, sidesGrid) &&
        PortPass3D::AoVolumePixels(1, &upPixels, upGrid) && sidesGrid[0] == upGrid[0] &&
        sidesGrid[1] == upGrid[1] && sidesGrid[2] == upGrid[2] &&
        CreateAoVolume(&sidesPixels[0], static_cast<unsigned int>(sidesGrid[0]),
                       static_cast<unsigned int>(sidesGrid[1]), static_cast<unsigned int>(sidesGrid[2]),
                       &sAoCache.mSides) &&
        CreateAoVolume(&upPixels[0], static_cast<unsigned int>(upGrid[0]), static_cast<unsigned int>(upGrid[1]),
                       static_cast<unsigned int>(upGrid[2]), &sAoCache.mUp))
    {
        sAoCache.mHasVolumes = true;
        sAoCache.mGrid[0] = sidesGrid[0];
        sAoCache.mGrid[1] = sidesGrid[1];
        sAoCache.mGrid[2] = sidesGrid[2];
    }
    sAoCache.mGeneration = generation;
    sAoCache.mValid = true;
    sAoCache.mFresh = true;
    *pFresh = true;
    return true;
}

// pPart: x, y, width, height of what the staging buffer holds (ShotAOCache::mPart), null for the whole volume.
void RecordAoVolumeUpload(VkCommandBuffer cmd, AoVolume* pVolume, const int* pPart = nullptr)
{
    const bool part = pPart && pPart[2] > 0;
    CmdTransition(cmd, pVolume->mImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1,
                  part ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0,
                  VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkBufferImageCopy region = {};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageOffset.x = part ? pPart[0] : 0;
    region.imageOffset.y = part ? pPart[1] : 0;
    region.imageExtent.width = part ? static_cast<unsigned int>(pPart[2]) : pVolume->mWidth;
    region.imageExtent.height = part ? static_cast<unsigned int>(pPart[3]) : pVolume->mHeight;
    region.imageExtent.depth = pVolume->mDepth;
    sVk.vkCmdCopyBufferToImage(cmd, pVolume->mStaging, pVolume->mImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                               &region);
    CmdTransition(cmd, pVolume->mImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
}

// V5 part 2: the shadow maps (the sun's far and near maps and the 4x4 lamp atlas), their render pass, framebuffers
// and sampler — allocated once per (far, near, lamp) size triple and kept across shots; each shot renders into them
// again (the passes clear), WorldObjects borrows the handles.
struct ShotShadowCache
{
    bool mValid = false;
    int mFarSize = 0;
    int mNearSize = 0;
    int mLampSize = 0;
    VkImage mFarImage = VK_NULL_HANDLE;
    VkImage mNearImage = VK_NULL_HANDLE;
    VkImage mLampImage = VK_NULL_HANDLE;
    GpuMemory mFarMemory = VK_NULL_HANDLE;
    GpuMemory mNearMemory = VK_NULL_HANDLE;
    GpuMemory mLampMemory = VK_NULL_HANDLE;
    VkImageView mFarView = VK_NULL_HANDLE;
    VkImageView mNearView = VK_NULL_HANDLE;
    VkImageView mLampView = VK_NULL_HANDLE;
    VkFramebuffer mFarFramebuffer = VK_NULL_HANDLE;
    VkFramebuffer mNearFramebuffer = VK_NULL_HANDLE;
    VkFramebuffer mLampFramebuffer = VK_NULL_HANDLE;
    VkRenderPass mRenderPass = VK_NULL_HANDLE;
    VkSampler mSampler = VK_NULL_HANDLE;
    // Turn 457: each map is cached across shots AND frames the way the GL path caches its depth passes — the far sun
    // map until its projection (the snapped box, the sun, the extent) or the world changes, the near cascade and
    // each lamp tile until their projection or the casters the capture holds change. Turn 317's single per-frame
    // key forced all of them to be redrawn every frame (the 8192² far map drew ~9 000 world batches a frame).
    bool mFarFresh = false;
    bool mNearFresh = false;
    bool mLampFresh[16] = {};
    // Turn 1086: every map is in the sampled layout between shots, also one that nothing was drawn into yet.
    bool mLaidOut = false;
    unsigned long long mFarKey = 0;
    unsigned long long mNearKey = 0;
    unsigned long long mLampKey[16] = {};
    // Turn 1027: the level alone, without the casters that move: the near cascade and the lamp atlas once more. A
    // walking ped used to cost the whole street's blocks again; now its frame copies the level's depth and draws the
    // bodies over it. Both stay in TRANSFER_SRC_OPTIMAL between shots. Null when the memory is short: the old way.
    VkImage mNearLevelImage = VK_NULL_HANDLE;
    VkImage mLampLevelImage = VK_NULL_HANDLE;
    GpuMemory mNearLevelMemory = VK_NULL_HANDLE;
    GpuMemory mLampLevelMemory = VK_NULL_HANDLE;
    VkImageView mNearLevelView = VK_NULL_HANDLE;
    VkImageView mLampLevelView = VK_NULL_HANDLE;
    VkFramebuffer mNearLevelFramebuffer = VK_NULL_HANDLE;
    VkFramebuffer mLampLevelFramebuffer = VK_NULL_HANDLE;
    VkRenderPass mLoadRenderPass = VK_NULL_HANDLE; // mRenderPass, but it keeps what the copy put there
    unsigned long long mNearLevelKey = 0; // 0: nothing drawn yet
    unsigned long long mLampLevelKey[16] = {};
    // The projection a lamp tile was last drawn for: only a lamp that stays where it is gets a level tile of its own.
    unsigned long long mLampSeenKey[16] = {};
    bool mLampLevelDrawn = false; // the level atlas has a defined layout
    // Copying the whole near map costs the GPU as much as drawing the level does, so only the tiles the last frame's
    // casters lay in are put back: bit x of row y, 32 by 32 over the map. mNearHeldKey is the level under them (0:
    // the map was not made this way, copy it whole).
    unsigned long long mNearHeldKey = 0;
    unsigned int mNearDirty[32] = {};
};
ShotShadowCache sShadowCache;

void DestroyLevelShadow(VkImage* pImage, GpuMemory* pMemory, VkImageView* pView, VkFramebuffer* pFramebuffer)
{
    if (*pFramebuffer) { sVk.vkDestroyFramebuffer(sDevice, *pFramebuffer, nullptr); }
    if (*pView) { sVk.vkDestroyImageView(sDevice, *pView, nullptr); }
    if (*pImage) { sVk.vkDestroyImage(sDevice, *pImage, nullptr); }
    if (*pMemory) { FreeMemory(*pMemory); }
    *pImage = VK_NULL_HANDLE;
    *pMemory = VK_NULL_HANDLE;
    *pView = VK_NULL_HANDLE;
    *pFramebuffer = VK_NULL_HANDLE;
}

void DestroyShadowCache()
{
    if (!sDevice)
    {
        return;
    }
    WaitForCard();
    if (sShadowCache.mFarFramebuffer) { sVk.vkDestroyFramebuffer(sDevice, sShadowCache.mFarFramebuffer, nullptr); }
    if (sShadowCache.mNearFramebuffer) { sVk.vkDestroyFramebuffer(sDevice, sShadowCache.mNearFramebuffer, nullptr); }
    if (sShadowCache.mLampFramebuffer) { sVk.vkDestroyFramebuffer(sDevice, sShadowCache.mLampFramebuffer, nullptr); }
    if (sShadowCache.mRenderPass) { sVk.vkDestroyRenderPass(sDevice, sShadowCache.mRenderPass, nullptr); }
    if (sShadowCache.mLoadRenderPass) { sVk.vkDestroyRenderPass(sDevice, sShadowCache.mLoadRenderPass, nullptr); }
    DestroyLevelShadow(&sShadowCache.mNearLevelImage, &sShadowCache.mNearLevelMemory, &sShadowCache.mNearLevelView,
                       &sShadowCache.mNearLevelFramebuffer);
    DestroyLevelShadow(&sShadowCache.mLampLevelImage, &sShadowCache.mLampLevelMemory, &sShadowCache.mLampLevelView,
                       &sShadowCache.mLampLevelFramebuffer);
    if (sShadowCache.mFarView) { sVk.vkDestroyImageView(sDevice, sShadowCache.mFarView, nullptr); }
    if (sShadowCache.mFarImage) { sVk.vkDestroyImage(sDevice, sShadowCache.mFarImage, nullptr); }
    if (sShadowCache.mFarMemory) { FreeMemory(sShadowCache.mFarMemory); }
    if (sShadowCache.mNearView) { sVk.vkDestroyImageView(sDevice, sShadowCache.mNearView, nullptr); }
    if (sShadowCache.mNearImage) { sVk.vkDestroyImage(sDevice, sShadowCache.mNearImage, nullptr); }
    if (sShadowCache.mNearMemory) { FreeMemory(sShadowCache.mNearMemory); }
    if (sShadowCache.mLampView) { sVk.vkDestroyImageView(sDevice, sShadowCache.mLampView, nullptr); }
    if (sShadowCache.mLampImage) { sVk.vkDestroyImage(sDevice, sShadowCache.mLampImage, nullptr); }
    if (sShadowCache.mLampMemory) { FreeMemory(sShadowCache.mLampMemory); }
    if (sShadowCache.mSampler) { sVk.vkDestroySampler(sDevice, sShadowCache.mSampler, nullptr); }
    sShadowCache = ShotShadowCache();
}

// Which of the near map's 32 by 32 tiles the captured casters can touch. A body is a ball round its origin, wide
// enough for what the ball does not know about: open doors, a held weapon, a swinging limb, a tilted car.
void NearCasterTiles(const float pRows[][4], int modelCount, int spriteCount, int cardCount, unsigned int* pTiles)
{
    memset(pTiles, 0, sizeof(unsigned int) * 32);
    const float extent = pRows[12][3] > 0.0f ? pRows[12][3] : 1.0f;
    auto mark = [&](const float* pCentre, float radius) {
        int lo[2], hi[2];
        for (int axis = 0; axis < 2; axis++)
        {
            float at = 0.0f;
            for (int c = 0; c < 3; c++)
            {
                at += (pCentre[c] - pRows[12][c]) * pRows[9 + axis][c];
            }
            lo[axis] = static_cast<int>(floorf(((at - radius) / extent * 0.5f + 0.5f) * 32.0f));
            hi[axis] = static_cast<int>(floorf(((at + radius) / extent * 0.5f + 0.5f) * 32.0f));
            if (hi[axis] < 0 || lo[axis] > 31)
            {
                return;
            }
            lo[axis] = std::max(lo[axis], 0);
            hi[axis] = std::min(hi[axis], 31);
        }
        const unsigned int bits = (0xFFFFFFFFu >> (31 - (hi[0] - lo[0]))) << lo[0];
        for (int y = lo[1]; y <= hi[1]; y++)
        {
            pTiles[y] |= bits;
        }
    };
    for (size_t n = 0; modelCount > 0 && n < PortVkModels::CasterPassDraws(1).size(); n++)
    {
        const PortVkModels::Draw* pDraw = PortVkModels::GetCasterDraw(PortVkModels::CasterPassDraws(1)[n]);
        if (!pDraw)
        {
            continue;
        }
        const PortModels3D::Mesh* pSource = PortModels3DDraw::SourceMesh(pDraw->mModel, pDraw->mMesh);
        if (!pSource)
        {
            continue;
        }
        const PortModels3D::Mesh& mesh = *pSource;
        const bool attached = pDraw->mRows[3][0] > 0.5f; // hung on a hand or a hinge: that far from the origin at most
        float reach = 0.0f, hung = 0.0f;
        for (int c = 0; c < 3; c++)
        {
            const float side = std::max(fabsf(mesh.mMin[c]), fabsf(mesh.mMax[c]));
            reach += side * side;
            hung += attached ? fabsf(pDraw->mAttachMatrix[12 + c]) : 0.0f;
        }
        mark(pDraw->mRows[0], (sqrtf(reach) * 1.25f + hung) * pDraw->mRows[0][3] + 1.0f);
    }
    for (int i = 0; i < spriteCount; i++)
    {
        const PortVkModels::SpriteDraw* pDraw = PortVkModels::GetCasterSpriteDraw(i);
        if (pDraw && pDraw->mPass == 1)
        {
            mark(pDraw->mCentre, fabsf(pDraw->mSize[0]) + fabsf(pDraw->mSize[1]) + 0.5f);
        }
    }
    for (int i = 0; i < cardCount; i++)
    {
        const PortVkModels::CardDraw* pCard = PortVkModels::GetCasterCardDraw(i);
        if (!pCard || pCard->mPass != 1)
        {
            continue;
        }
        float reach = 0.0f;
        for (int k = 1; k < 4; k++)
        {
            float d2 = 0.0f;
            for (int c = 0; c < 3; c++)
            {
                const float d = pCard->mPos[k][c] - pCard->mPos[0][c];
                d2 += d * d;
            }
            reach = std::max(reach, d2);
        }
        mark(pCard->mPos[0], sqrtf(reach) + 0.25f);
    }
}

// farSize/nearSize/lampSize: 0 when that map is off this frame.
bool EnsureShadowMaps(int farSize, int nearSize, int lampSize)
{
    // Turn 343: a zero request keeps the map that is already there (the top-down view's shots ask for the sun map and
    // the lamp atlas separately; the 3D view has no lamps by day), so the cache is not rebuilt between shots.
    if (sShadowCache.mValid && (farSize == 0 || sShadowCache.mFarSize == farSize) &&
        (nearSize == 0 || sShadowCache.mNearSize == nearSize) &&
        (lampSize == 0 || sShadowCache.mLampSize == lampSize))
    {
        return true;
    }
    DestroyShadowCache();
    // TRANSFER_SRC as well: the 2D top-down view reads the maps back as depth floats (turn 342). TRANSFER_DST: the
    // level's depth is copied in under the casters (turn 1027).
    const VkImageUsageFlags usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (farSize > 0 &&
        !CreateImage(static_cast<unsigned int>(farSize), static_cast<unsigned int>(farSize), VK_FORMAT_D32_SFLOAT,
                     usage, VK_IMAGE_ASPECT_DEPTH_BIT, &sShadowCache.mFarImage, &sShadowCache.mFarMemory,
                     &sShadowCache.mFarView))
    {
        Log("far shadow map failed");
        DestroyShadowCache();
        return false;
    }
    if (nearSize > 0 &&
        !CreateImage(static_cast<unsigned int>(nearSize), static_cast<unsigned int>(nearSize), VK_FORMAT_D32_SFLOAT,
                     usage, VK_IMAGE_ASPECT_DEPTH_BIT, &sShadowCache.mNearImage, &sShadowCache.mNearMemory,
                     &sShadowCache.mNearView))
    {
        Log("near shadow map failed");
        DestroyShadowCache();
        return false;
    }
    if (lampSize > 0 &&
        !CreateImage(static_cast<unsigned int>(lampSize * 4), static_cast<unsigned int>(lampSize * 4),
                     VK_FORMAT_D32_SFLOAT, usage, VK_IMAGE_ASPECT_DEPTH_BIT, &sShadowCache.mLampImage,
                     &sShadowCache.mLampMemory, &sShadowCache.mLampView))
    {
        Log("lamp shadow atlas failed");
        DestroyShadowCache();
        return false;
    }
    if (farSize > 0 || nearSize > 0 || lampSize > 0)
    {
        VkAttachmentDescription shadowAttachment = {};
        shadowAttachment.format = VK_FORMAT_D32_SFLOAT;
        shadowAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
        shadowAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        shadowAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        shadowAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        shadowAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        // Not UNDEFINED: a pass that starts there may drop the whole image, and a lamp's pass draws one tile of it.
        shadowAttachment.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        shadowAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkAttachmentReference shadowDepthRef = {};
        shadowDepthRef.attachment = 0;
        shadowDepthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkSubpassDescription shadowSubpass = {};
        shadowSubpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        shadowSubpass.pDepthStencilAttachment = &shadowDepthRef;
        VkSubpassDependency shadowDependency = {};
        shadowDependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        shadowDependency.dstSubpass = 0;
        // The loading pass's too (turn 1086): with one of its own it would not match the pipelines and framebuffers.
        shadowDependency.srcStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
        shadowDependency.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        shadowDependency.dstStageMask =
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        shadowDependency.dstAccessMask =
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo shadowPassInfo = {};
        shadowPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        shadowPassInfo.attachmentCount = 1;
        shadowPassInfo.pAttachments = &shadowAttachment;
        shadowPassInfo.subpassCount = 1;
        shadowPassInfo.pSubpasses = &shadowSubpass;
        shadowPassInfo.dependencyCount = 1;
        shadowPassInfo.pDependencies = &shadowDependency;
        if (sVk.vkCreateRenderPass(sDevice, &shadowPassInfo, nullptr, &sShadowCache.mRenderPass) != VK_SUCCESS)
        {
            Log("shadow render pass failed");
            DestroyShadowCache();
            return false;
        }
        auto makeShadowFramebuffer = [&](VkImageView view, int size, VkFramebuffer* pFramebuffer) {
            VkFramebufferCreateInfo shadowFramebufferInfo = {};
            shadowFramebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            shadowFramebufferInfo.renderPass = sShadowCache.mRenderPass;
            shadowFramebufferInfo.attachmentCount = 1;
            shadowFramebufferInfo.pAttachments = &view;
            shadowFramebufferInfo.width = static_cast<unsigned int>(size);
            shadowFramebufferInfo.height = static_cast<unsigned int>(size);
            shadowFramebufferInfo.layers = 1;
            return sVk.vkCreateFramebuffer(sDevice, &shadowFramebufferInfo, nullptr, pFramebuffer) == VK_SUCCESS;
        };
        if ((sShadowCache.mFarView &&
             !makeShadowFramebuffer(sShadowCache.mFarView, farSize, &sShadowCache.mFarFramebuffer)) ||
            (sShadowCache.mNearView &&
             !makeShadowFramebuffer(sShadowCache.mNearView, nearSize, &sShadowCache.mNearFramebuffer)) ||
            (sShadowCache.mLampView &&
             !makeShadowFramebuffer(sShadowCache.mLampView, lampSize * 4, &sShadowCache.mLampFramebuffer)))
        {
            Log("shadow framebuffer failed");
            DestroyShadowCache();
            return false;
        }
        shadowAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        const bool loadPass =
            sVk.vkCreateRenderPass(sDevice, &shadowPassInfo, nullptr, &sShadowCache.mLoadRenderPass) == VK_SUCCESS;
        auto makeLevel = [&](int size, VkImage* pImage, GpuMemory* pMemory, VkImageView* pView,
                             VkFramebuffer* pFramebuffer) {
            if (!loadPass || size <= 0 ||
                (CreateImage(static_cast<unsigned int>(size), static_cast<unsigned int>(size), VK_FORMAT_D32_SFLOAT,
                             VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                             VK_IMAGE_ASPECT_DEPTH_BIT, pImage, pMemory, pView) &&
                 makeShadowFramebuffer(*pView, size, pFramebuffer)))
            {
                return;
            }
            Log("no level shadow map; the casters' passes redraw the level");
            DestroyLevelShadow(pImage, pMemory, pView, pFramebuffer);
        };
        makeLevel(nearSize, &sShadowCache.mNearLevelImage, &sShadowCache.mNearLevelMemory,
                  &sShadowCache.mNearLevelView, &sShadowCache.mNearLevelFramebuffer);
        makeLevel(lampSize * 4, &sShadowCache.mLampLevelImage, &sShadowCache.mLampLevelMemory,
                  &sShadowCache.mLampLevelView, &sShadowCache.mLampLevelFramebuffer);
    }
    VkSamplerCreateInfo samplerInfo = {};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_NEAREST;
    samplerInfo.minFilter = VK_FILTER_NEAREST;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.maxLod = 0.0f;
    if (sVk.vkCreateSampler(sDevice, &samplerInfo, nullptr, &sShadowCache.mSampler) != VK_SUCCESS)
    {
        Log("shadow sampler failed");
        DestroyShadowCache();
        return false;
    }
    sShadowCache.mFarSize = farSize;
    sShadowCache.mNearSize = nearSize;
    sShadowCache.mLampSize = lampSize;
    sShadowCache.mValid = true;
    return true;
}

// Turn 1028: which GPU to take. The loop in Init used to take the first device the loader listed, and that may be the
// processor's own Vulkan (lavapipe, SwiftShader) or the other GPU of a laptop.
bool sGlUuidKnown;
unsigned char sGlUuid[VK_UUID_SIZE];
bool sSharesGlDevice = true;

// The OpenGL context's GPU, where its driver says (GL_EXT_memory_object).
void ReadGlUuid()
{
    sGlUuidKnown = false;
    if (!SDL_GL_GetCurrentContext() || !SDL_GL_ExtensionSupported("GL_EXT_memory_object"))
    {
        return;
    }
    typedef void (VKAPI_PTR *GetUnsignedByteiFn)(unsigned int, unsigned int, unsigned char*);
    GetUnsignedByteiFn getUnsignedBytei =
        reinterpret_cast<GetUnsignedByteiFn>(SDL_GL_GetProcAddress("glGetUnsignedBytei_vEXT"));
    if (!getUnsignedBytei)
    {
        return;
    }
    memset(sGlUuid, 0, sizeof(sGlUuid));
    getUnsignedBytei(0x9597, 0, sGlUuid); // GL_DEVICE_UUID_EXT
    for (unsigned int i = 0; i < VK_UUID_SIZE; i++)
    {
        sGlUuidKnown = sGlUuidKnown || sGlUuid[i] != 0;
    }
}

bool GlUuidMatches(PFN_vkGetInstanceProcAddr getInstanceProcAddr, VkPhysicalDevice device)
{
    PFN_vkGetPhysicalDeviceProperties2 getProperties2 = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(
        getInstanceProcAddr(sInstance, "vkGetPhysicalDeviceProperties2"));
    if (!sGlUuidKnown || !getProperties2)
    {
        return false;
    }
    VkPhysicalDeviceIDProperties id = {};
    id.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES;
    VkPhysicalDeviceProperties2 properties = {};
    properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    properties.pNext = &id;
    getProperties2(device, &properties);
    return memcmp(id.deviceUUID, sGlUuid, VK_UUID_SIZE) == 0;
}

// Sorts the devices, the best first, and drops the ones the 3D view is better off without: Vulkan 1.0 (the shaders are
// SPIR-V 1.3) and the processor's (REG2_3D_VULKAN=1 still takes one, for a test). Returns how many are left.
unsigned int OrderDevices(PFN_vkGetInstanceProcAddr getInstanceProcAddr, VkPhysicalDevice* pDevices, unsigned int count)
{
    ReadGlUuid();
    const char* pForced = getenv("REG2_3D_VULKAN");
    const bool forced = pForced && atoi(pForced) != 0;
    std::vector<std::pair<int, VkPhysicalDevice> > order;
    for (unsigned int d = 0; d < count; d++)
    {
        VkPhysicalDeviceProperties properties = {};
        sVk.vkGetPhysicalDeviceProperties(pDevices[d], &properties);
        const bool cpu = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
        if (properties.apiVersion < VK_API_VERSION_1_1 || (cpu && !forced))
        {
            PortLog3D("[vk3d] %s left out: %s\n", properties.deviceName, cpu ? "it runs on the processor" : "Vulkan 1.0");
            continue;
        }
        int score = 0;
        switch (properties.deviceType)
        {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: score = 3; break;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: score = 2; break;
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: score = 1; break;
            default: break;
        }
        // The one the window's OpenGL runs on: the finished picture stays on that GPU.
        score += GlUuidMatches(getInstanceProcAddr, pDevices[d]) ? 10 : 0;
        order.push_back(std::make_pair(score, pDevices[d]));
    }
    std::stable_sort(order.begin(), order.end(),
                     [](const std::pair<int, VkPhysicalDevice>& a, const std::pair<int, VkPhysicalDevice>& b) {
                         return a.first > b.first;
                     });
    for (size_t i = 0; i < order.size(); i++)
    {
        pDevices[i] = order[i].second;
    }
    return static_cast<unsigned int>(order.size());
}

HeadsetNeeds sHeadset;
bool sHeadsetSet;

// `names` and what the headset's runtime needs, each once.
void AddNames(std::vector<const char*>* pNames, const std::vector<std::string>& more)
{
    for (const std::string& name : more)
    {
        bool there = false;
        for (const char* pName : *pNames)
        {
            there = there || name == pName;
        }
        if (!there)
        {
            pNames->push_back(name.c_str());
        }
    }
}

// The finished picture into the top left corner of a headset's image (WorldParams::mEyeImage), byte for byte: the
// picture holds display-encoded values, which is what an sRGB image stores.
void CopyPicture(VkCommandBuffer commands, VkImage from, unsigned long long to, int width, int height, VkImageLayout after,
                 VkPipelineStageFlags stage, VkAccessFlags access)
{
    VkImage image;
    memcpy(&image, &to, sizeof(image));
    CmdTransition(commands, image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_ACCESS_TRANSFER_WRITE_BIT);
    VkImageCopy copy = {};
    copy.srcSubresource.aspectMask = copy.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.srcSubresource.layerCount = copy.dstSubresource.layerCount = 1;
    copy.extent.width = static_cast<unsigned int>(width);
    copy.extent.height = static_cast<unsigned int>(height);
    copy.extent.depth = 1;
    sVk.vkCmdCopyImage(commands, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                       &copy);
    CmdTransition(commands, image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, after,
                  VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, stage, access);
}

} // namespace

void SetHeadset(const HeadsetNeeds* pNeeds)
{
    sHeadset = pNeeds ? *pNeeds : HeadsetNeeds();
    sHeadsetSet = pNeeds != nullptr;
}

bool GetDeviceHandles(DeviceHandles* pOut)
{
    if (!sReady)
    {
        return false;
    }
    *pOut = {reinterpret_cast<void*>(SDL_Vulkan_GetVkGetInstanceProcAddr()), sInstance, sPhysical, sDevice, sQueue, sQueueFamily};
    return true;
}

bool Init()
{
    if (sTried)
    {
        return sReady;
    }
    sTried = true;
    if (PortShader::StartSkipsVulkan()) // turn 1030: it ended the last starts
    {
        return false;
    }
    PortShader::StartStep("Vulkan");
    struct Behind
    {
        ~Behind() { PortShader::StartStep("after Vulkan"); }
    } behind;
    if (!SDL_Vulkan_LoadLibrary(nullptr))
    {
        PortLog3D("[vk3d] no Vulkan loader: %s\n", SDL_GetError());
        return false;
    }
    PFN_vkGetInstanceProcAddr getInstanceProcAddr =
        reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    if (!getInstanceProcAddr)
    {
        Log("SDL has no Vulkan entry points");
        return false;
    }
#define REG2_VK_LOAD_INSTANCE(type, name) sVk.name = reinterpret_cast<type>(getInstanceProcAddr(VK_NULL_HANDLE, #name));
    REG2_VK_INSTANCE_FUNCS(REG2_VK_LOAD_INSTANCE)
#undef REG2_VK_LOAD_INSTANCE
    if (!sVk.vkCreateInstance)
    {
        Log("vkCreateInstance missing");
        return false;
    }
    VkApplicationInfo app = {};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "reG2-3D";
    app.pEngineName = "reG2-3D";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo instanceInfo = {};
    instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceInfo.pApplicationInfo = &app;
    std::vector<const char*> instanceNames;
    AddNames(&instanceNames, sHeadset.mInstanceNames);
    instanceInfo.enabledExtensionCount = static_cast<unsigned int>(instanceNames.size());
    instanceInfo.ppEnabledExtensionNames = instanceNames.data();
    if (sVk.vkCreateInstance(&instanceInfo, nullptr, &sInstance) != VK_SUCCESS)
    {
        Log("vkCreateInstance failed");
        return false;
    }
#define REG2_VK_LOAD_INSTANCE2(type, name) sVk.name = reinterpret_cast<type>(getInstanceProcAddr(sInstance, #name));
    REG2_VK_INSTANCE_FUNCS(REG2_VK_LOAD_INSTANCE2)
#undef REG2_VK_LOAD_INSTANCE2
    unsigned int deviceCount = 0;
    if (sVk.vkEnumeratePhysicalDevices(sInstance, &deviceCount, nullptr) != VK_SUCCESS || deviceCount == 0)
    {
        Log("no Vulkan device");
        return false;
    }
    if (deviceCount > 8)
    {
        deviceCount = 8;
    }
    VkPhysicalDevice devices[8];
    sVk.vkEnumeratePhysicalDevices(sInstance, &deviceCount, devices);
    deviceCount = OrderDevices(getInstanceProcAddr, devices, deviceCount);
    if (sHeadsetSet)
    {
        devices[0] = static_cast<VkPhysicalDevice>(sHeadset.mpfDevice(sInstance));
        deviceCount = devices[0] ? 1 : 0;
    }
    for (unsigned int d = 0; d < deviceCount && !sDevice; d++)
    {
        unsigned int familyCount = 0;
        sVk.vkGetPhysicalDeviceQueueFamilyProperties(devices[d], &familyCount, nullptr);
        if (familyCount == 0)
        {
            continue;
        }
        std::vector<VkQueueFamilyProperties> families(familyCount);
        sVk.vkGetPhysicalDeviceQueueFamilyProperties(devices[d], &familyCount, &families[0]);
        unsigned int family = 0;
        bool found = false;
        for (unsigned int i = 0; i < familyCount; i++)
        {
            if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
            {
                family = i;
                found = true;
                // Turn 479: the GPU timestamp switch needs a queue family that can write them.
                sGpuTimestampBits = families[i].timestampValidBits;
                break;
            }
        }
        if (!found)
        {
            continue;
        }
        float priority = 1.0f;
        VkDeviceQueueCreateInfo queueInfo = {};
        queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueInfo.queueFamilyIndex = family;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;
        // Turn 299: anisotropic filtering for the tile sampler (the top-down view's ANISOTROPIC filter option), when
        // the device supports it — only then may the feature be enabled at device creation.
        VkPhysicalDeviceFeatures supported = {};
        sVk.vkGetPhysicalDeviceFeatures(devices[d], &supported);
        VkPhysicalDeviceFeatures features = {};
        sAnisoAvailable = supported.samplerAnisotropy == VK_TRUE;
        features.samplerAnisotropy = sAnisoAvailable ? VK_TRUE : VK_FALSE;
        features.vertexPipelineStoresAndAtomics = supported.vertexPipelineStoresAndAtomics; // turn 1011: the traced bodies
        features.independentBlend = supported.independentBlend; // the scene depth beside the colour is never blended
        // Turn 321/334: the shared frame needs an external-memory export — VK_KHR_external_memory_fd on Linux (with
        // VK_EXT_external_memory_dma_buf, the handle type GL/EGL imports; the opaque fd stays the fallback),
        // VK_KHR_external_memory_win32 on Windows (an opaque HANDLE for GL_EXT_memory_object_win32). A device with
        // neither keeps the readback.
        bool externalMemoryFd = false;
        bool externalMemoryDmaBuf = false;
        bool drmModifier = false;
        bool formatList = false;
#if defined(_WIN32)
        bool externalMemoryWin32 = false;
#endif
        std::vector<const char*> enabledExtensions;
        {
            unsigned int extCount = 0;
            if (sVk.vkEnumerateDeviceExtensionProperties(devices[d], nullptr, &extCount, nullptr) == VK_SUCCESS &&
                extCount > 0)
            {
                std::vector<VkExtensionProperties> exts(extCount);
                if (sVk.vkEnumerateDeviceExtensionProperties(devices[d], nullptr, &extCount, &exts[0]) == VK_SUCCESS)
                {
                    for (unsigned int e = 0; e < extCount; e++)
                    {
                        if (strcmp(exts[e].extensionName, VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME) == 0)
                        {
                            externalMemoryFd = true;
                        }
                        if (strcmp(exts[e].extensionName, VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME) == 0)
                        {
                            externalMemoryDmaBuf = true;
                        }
                        drmModifier = drmModifier ||
                            strcmp(exts[e].extensionName, VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME) == 0;
                        formatList = formatList ||
                            strcmp(exts[e].extensionName, VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME) == 0;
#if defined(_WIN32)
                        if (strcmp(exts[e].extensionName, VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME) == 0)
                        {
                            externalMemoryWin32 = true;
                        }
#endif
                    }
                }
            }
            drmModifier = drmModifier && formatList && externalMemoryFd && externalMemoryDmaBuf;
            if (drmModifier)
            {
                enabledExtensions.push_back(VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME);
                enabledExtensions.push_back(VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME);
            }
            if (externalMemoryFd)
            {
                enabledExtensions.push_back(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME);
                if (externalMemoryDmaBuf)
                {
                    enabledExtensions.push_back(VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME);
                }
            }
#if defined(_WIN32)
            if (externalMemoryWin32)
            {
                enabledExtensions.push_back(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
            }
#endif
        }
        AddNames(&enabledExtensions, sHeadset.mDeviceNames);
        // Turn 1004: hardware ray queries for the light gather, where the device has every extension they need (each
        // extension's own feature is mandatory with it). A device that then refuses is asked again without them.
        const size_t plainExtensions = enabledExtensions.size();
        const void* pRayFeatures = nullptr;
#if defined(REG2_VK_RAYS)
        VkPhysicalDeviceBufferDeviceAddressFeatures addressFeatures = {};
        addressFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES;
        addressFeatures.bufferDeviceAddress = VK_TRUE;
        VkPhysicalDeviceAccelerationStructureFeaturesKHR structureFeatures = {};
        structureFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
        structureFeatures.pNext = &addressFeatures;
        structureFeatures.accelerationStructure = VK_TRUE;
        VkPhysicalDeviceRayQueryFeaturesKHR rayFeatures = {};
        rayFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
        rayFeatures.pNext = &structureFeatures;
        rayFeatures.rayQuery = VK_TRUE;
        const char* pRays = getenv("REG2_3D_RAYS");
        if (!pRays || !*pRays || atoi(pRays) != 0)
        {
            unsigned int extCount = 0;
            sVk.vkEnumerateDeviceExtensionProperties(devices[d], nullptr, &extCount, nullptr);
            std::vector<VkExtensionProperties> exts(extCount + 1);
            sVk.vkEnumerateDeviceExtensionProperties(devices[d], nullptr, &extCount, &exts[0]);
            unsigned int have = 0;
            for (unsigned int r = 0; r < kRayExtensionCount; r++)
            {
                for (unsigned int e = 0; e < extCount; e++)
                {
                    have += strcmp(exts[e].extensionName, kRayExtensions[r]) == 0 ? 1u : 0u;
                }
            }
            if (have == kRayExtensionCount)
            {
                enabledExtensions.insert(enabledExtensions.end(), kRayExtensions, kRayExtensions + kRayExtensionCount);
                pRayFeatures = &rayFeatures;
            }
        }
#endif
        VkDeviceCreateInfo deviceInfo = {};
        deviceInfo.pNext = pRayFeatures;
        deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        deviceInfo.pEnabledFeatures = &features;
        deviceInfo.enabledExtensionCount = static_cast<unsigned int>(enabledExtensions.size());
        deviceInfo.ppEnabledExtensionNames = enabledExtensions.empty() ? nullptr : &enabledExtensions[0];
        VkResult created = sVk.vkCreateDevice(devices[d], &deviceInfo, nullptr, &sDevice);
        sRaysAvailable = created == VK_SUCCESS && pRayFeatures;
        if (created != VK_SUCCESS && pRayFeatures)
        {
            deviceInfo.pNext = nullptr;
            deviceInfo.enabledExtensionCount = static_cast<unsigned int>(plainExtensions);
            created = sVk.vkCreateDevice(devices[d], &deviceInfo, nullptr, &sDevice);
        }
        if (created != VK_SUCCESS)
        {
            sDevice = VK_NULL_HANDLE;
            continue;
        }
        sPhysical = devices[d];
        sSharesGlDevice = !sGlUuidKnown || GlUuidMatches(getInstanceProcAddr, devices[d]);
#if defined(REG2_VK_RAYS)
        sRaysAvailable = sRaysAvailable && sRayScene.Load();
        sTraceAvailable = sRaysAvailable && features.vertexPipelineStoresAndAtomics && features.independentBlend;
#endif
        sQueueFamily = family;
        sExternalMemoryFd = externalMemoryFd;
        sExternalMemoryDmaBuf = externalMemoryDmaBuf && externalMemoryFd;
        sDrmModifier = drmModifier;
        if (externalMemoryFd)
        {
            sVkGetMemoryFd = reinterpret_cast<PFN_vkGetMemoryFdKHR>(sVk.vkGetDeviceProcAddr(sDevice, "vkGetMemoryFdKHR"));
            if (!sVkGetMemoryFd)
            {
                sExternalMemoryFd = false;
            }
        }
#if defined(_WIN32)
        sExternalMemoryWin32 = externalMemoryWin32;
        if (externalMemoryWin32)
        {
            sVkGetMemoryWin32Handle = reinterpret_cast<PFN_vkGetMemoryWin32HandleKHR>(
                sVk.vkGetDeviceProcAddr(sDevice, "vkGetMemoryWin32HandleKHR"));
            if (!sVkGetMemoryWin32Handle)
            {
                sExternalMemoryWin32 = false;
            }
        }
#endif
    }
    if (!sDevice)
    {
        Log("no Vulkan device with a graphics queue");
        return false;
    }
#define REG2_VK_LOAD_DEVICE(type, name)                                                       \
    sVk.name = reinterpret_cast<type>(sVk.vkGetDeviceProcAddr(sDevice, #name));               \
    if (!sVk.name)                                                                            \
    {                                                                                         \
        PortLog3D("[vk3d] missing entry point %s\n", #name);                           \
        return false;                                                                         \
    }
    REG2_VK_DEVICE_FUNCS(REG2_VK_LOAD_DEVICE)
#undef REG2_VK_LOAD_DEVICE
    sVk.vkGetDeviceQueue(sDevice, sQueueFamily, 0, &sQueue);
    sVk.vkGetPhysicalDeviceMemoryProperties(sPhysical, &sMemory);
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = sQueueFamily;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    if (sVk.vkCreateCommandPool(sDevice, &poolInfo, nullptr, &sPool) != VK_SUCCESS)
    {
        Log("vkCreateCommandPool failed");
        return false;
    }
    VkPhysicalDeviceProperties properties = {};
    sVk.vkGetPhysicalDeviceProperties(sPhysical, &properties);
    sMaxAnisotropy = properties.limits.maxSamplerAnisotropy < 16.0f ? properties.limits.maxSamplerAnisotropy : 16.0f;
    if (sMaxAnisotropy < 1.0f)
    {
        sMaxAnisotropy = 1.0f;
    }
    PortLog3D("[vk3d] Vulkan device: %s (api %u.%u.%u)\n", properties.deviceName,
            VK_VERSION_MAJOR(properties.apiVersion), VK_VERSION_MINOR(properties.apiVersion),
            VK_VERSION_PATCH(properties.apiVersion));
    // Turn 479: the GPU timestamp pool for REG2_3D_VKGPU=1 (kGpuStamps stamps, rewritten every shot).
    sGpuPeriodNs = properties.limits.timestampPeriod;
    sGpuTimeOn = getenv("REG2_3D_VKGPU") != nullptr && sGpuTimestampBits > 0 &&
                 properties.limits.timestampPeriod > 0.0f;
    if (sGpuTimeOn)
    {
        VkQueryPoolCreateInfo queryInfo = {};
        queryInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        queryInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
        queryInfo.queryCount = static_cast<unsigned int>(kGpuStamps);
        for (VkQueryPool& pool : sGpuPools)
        {
            if (sVk.vkCreateQueryPool(sDevice, &queryInfo, nullptr, &pool) != VK_SUCCESS)
            {
                pool = VK_NULL_HANDLE;
                sGpuTimeOn = false;
            }
        }
        sGpuPool = sGpuPools[sFrameLane];
    }
    sReady = true;
    return true;
}

bool Ready()
{
    return sReady;
}

bool SharesGlDevice()
{
    return sSharesGlDevice;
}

// Turn 321: the shared frame for a size, created on first use (see EnsureSharedFrame).
bool SharedFrameWritten()
{
    return sSharedFrameWritten;
}

const SharedFrame* SharedFrameFor(int lane, int width, int height)
{
    static SharedFrame sOut;
    SharedFrameState& frame = sSharedFrames[lane & 1];
    if (!sReady || !EnsureSharedFrame(frame, width, height))
    {
        return nullptr;
    }
    sOut.mFd = frame.mFd;
    sOut.mHandle = frame.mHandle;
    sOut.mSize = frame.mSize;
    sOut.mWidth = frame.mWidth;
    sOut.mHeight = frame.mHeight;
    sOut.mPitch = frame.mPitch;
    sOut.mOffset = frame.mOffset;
    return &sOut;
}

void DestroyShotMeshes();
void DestroyTracedScene();
void DestroyModelTextureCache();
void DestroyShotEntries();
// Turn 479: waits for a deferred submission (WorldParams::mDeferWait) and frees its upload staging.
void FlushDeferredWait();

void Shutdown()
{
    if (sDevice)
    {
        FlushDeferredWait();
        sVk.vkDeviceWaitIdle(sDevice);
        DestroyShotEntries();
        DestroyReflectTarget();
#if defined(REG2_VK_RAYS)
        if (sRaysAvailable) { DestroyTracedScene(); }
        if (sRaysAvailable) { sRayScene.Destroy(); }
        sTraceAvailable = sTraceFailed = false;
        sRaysAvailable = false;
#endif
        DestroyWorldCache();
        DestroyShadowCache();
        DestroyAOCache();
        DestroyShotMeshes();
        DestroyModelTextureCache();
        DestroySharedFrame(sSharedFrames[0]);
        DestroySharedFrame(sSharedFrames[1]);
        sEyeClock.Destroy();
        for (int i = 0; i < 2; i++)
        {
            if (sGpuPools[i]) { sVk.vkDestroyQueryPool(sDevice, sGpuPools[i], nullptr); }
            if (sFrameFence[i]) { sVk.vkDestroyFence(sDevice, sFrameFence[i], nullptr); }
            sGpuPools[i] = VK_NULL_HANDLE;
            sFrameFence[i] = VK_NULL_HANDLE;
        }
        sGpuPool = VK_NULL_HANDLE;
        if (sPool)
        {
            sVk.vkDestroyCommandPool(sDevice, sPool, nullptr);
        }
        DestroyMemoryBlocks();
        sVk.vkDestroyDevice(sDevice, nullptr);
    }
    if (sInstance)
    {
        sVk.vkDestroyInstance(sInstance, nullptr);
    }
    sPool = VK_NULL_HANDLE;
    sDevice = VK_NULL_HANDLE;
    sPhysical = VK_NULL_HANDLE;
    sInstance = VK_NULL_HANDLE;
    sQueue = VK_NULL_HANDLE;
    sReady = false;
    // Shutdown is a full teardown: a later Init() may create everything again (an Android activity restart, a
    // renderer re-init), so the "already tried" latch is cleared with the handles.
    sTried = false;
}

bool SkyShot(const SkyParams& params, int width, int height, const char* pPngPath)
{
    if (!Init() || width <= 0 || height <= 0)
    {
        return false;
    }
    const VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    VkImage image = VK_NULL_HANDLE;
    GpuMemory imageMemory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    if (!CreateImage(static_cast<unsigned int>(width), static_cast<unsigned int>(height), format,
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                     &image, &imageMemory, &view))
    {
        Log("could not create the sky image");
        return false;
    }
    // One colour attachment: the sky writes every pixel, so the load is a clear (it costs nothing and keeps the
    // attachment's contents defined from the first texel).
    VkAttachmentDescription attachment = {};
    attachment.format = format;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    VkAttachmentReference colourRef = {};
    colourRef.attachment = 0;
    colourRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkSubpassDescription subpass = {};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colourRef;
    VkSubpassDependency dependency = {};
    dependency.srcSubpass = 0;
    dependency.dstSubpass = VK_SUBPASS_EXTERNAL;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
    dependency.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    VkRenderPassCreateInfo passInfo = {};
    passInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    passInfo.attachmentCount = 1;
    passInfo.pAttachments = &attachment;
    passInfo.subpassCount = 1;
    passInfo.pSubpasses = &subpass;
    passInfo.dependencyCount = 1;
    passInfo.pDependencies = &dependency;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    if (sVk.vkCreateRenderPass(sDevice, &passInfo, nullptr, &renderPass) != VK_SUCCESS)
    {
        Log("vkCreateRenderPass failed");
        return false;
    }
    VkFramebufferCreateInfo framebufferInfo = {};
    framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebufferInfo.renderPass = renderPass;
    framebufferInfo.attachmentCount = 1;
    framebufferInfo.pAttachments = &view;
    framebufferInfo.width = static_cast<unsigned int>(width);
    framebufferInfo.height = static_cast<unsigned int>(height);
    framebufferInfo.layers = 1;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    if (sVk.vkCreateFramebuffer(sDevice, &framebufferInfo, nullptr, &framebuffer) != VK_SUCCESS)
    {
        Log("vkCreateFramebuffer failed");
        return false;
    }
    // The sky's values in one push constant block, the layout the fragment shader declares: 30 floats in the order
    // SkyParams holds them (the last is the target height, signed by the hole view), then the two cloud march counts.
    SkyParams sky = params;
    if (sky.mPixelHeight <= 0)
    {
        sky.mPixelHeight = height;
    }
    const SkyPush push = MakeSkyPush(sky);

    VkPushConstantRange range = {};
    range.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    range.offset = 0;
    range.size = sizeof(SkyPush);
    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &range;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    if (sVk.vkCreatePipelineLayout(sDevice, &layoutInfo, nullptr, &layout) != VK_SUCCESS)
    {
        Log("vkCreatePipelineLayout failed");
        return false;
    }
    const VkShaderModule vert = ShaderModule("sky.vert", kSkyVertSpv);
    const VkShaderModule frag = ShaderModule("sky.frag", kSkyFragSpv);
    if (!vert || !frag)
    {
        Log("sky shader module failed");
        return false;
    }
    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";
    // No vertex buffer: the one triangle comes from gl_VertexIndex, as the GL sky does (kSkyVS in pass3d.cpp).
    VkPipelineVertexInputStateCreateInfo vertexInput = {};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster = {};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo multisample = {};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState blendAttachment = {};
    blendAttachment.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend = {};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &blendAttachment;
    const VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &raster;
    pipelineInfo.pMultisampleState = &multisample;
    pipelineInfo.pColorBlendState = &blend;
    pipelineInfo.pDynamicState = &dynamic;
    pipelineInfo.layout = layout;
    pipelineInfo.renderPass = renderPass;
    pipelineInfo.subpass = 0;
    VkPipeline pipeline = VK_NULL_HANDLE;
    const bool pipelineBuilt = sVk.vkCreateGraphicsPipelines(sDevice, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) == VK_SUCCESS;
    PortShader::TallyNote("vulkan", "pipeline SkyShot", pipelineBuilt); // turn 1055
    if (!pipelineBuilt)
    {
        Log("vkCreateGraphicsPipelines failed");
        return false;
    }
    const unsigned int bytes = static_cast<unsigned int>(width) * static_cast<unsigned int>(height) * 4u;
    VkBuffer readback = VK_NULL_HANDLE;
    GpuMemory readbackMemory = VK_NULL_HANDLE;
    if (!CreateReadback(bytes, &readback, &readbackMemory))
    {
        Log("could not create the readback buffer");
        return false;
    }
    VkCommandBufferAllocateInfo commandInfo = {};
    commandInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    commandInfo.commandPool = sPool;
    commandInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commandInfo.commandBufferCount = 1;
    VkCommandBuffer commands = VK_NULL_HANDLE;
    if (sVk.vkAllocateCommandBuffers(sDevice, &commandInfo, &commands) != VK_SUCCESS)
    {
        Log("vkAllocateCommandBuffers failed");
        return false;
    }
    VkCommandBufferBeginInfo begin = {};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    sVk.vkBeginCommandBuffer(commands, &begin);
    VkClearValue clear = {};
    VkRenderPassBeginInfo passBegin = {};
    passBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    passBegin.renderPass = renderPass;
    passBegin.framebuffer = framebuffer;
    passBegin.renderArea.extent.width = static_cast<unsigned int>(width);
    passBegin.renderArea.extent.height = static_cast<unsigned int>(height);
    passBegin.clearValueCount = 1;
    passBegin.pClearValues = &clear;
    sVk.vkCmdBeginRenderPass(commands, &passBegin, VK_SUBPASS_CONTENTS_INLINE);
    sVk.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    VkViewport viewport = {};
    viewport.width = static_cast<float>(width);
    viewport.height = static_cast<float>(height);
    viewport.maxDepth = 1.0f;
    sVk.vkCmdSetViewport(commands, 0, 1, &viewport);
    VkRect2D scissor = {};
    scissor.extent.width = static_cast<unsigned int>(width);
    scissor.extent.height = static_cast<unsigned int>(height);
    sVk.vkCmdSetScissor(commands, 0, 1, &scissor);
    sVk.vkCmdPushConstants(commands, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(SkyPush), &push);
    sVk.vkCmdDraw(commands, 3, 1, 0, 0);
    sVk.vkCmdEndRenderPass(commands);
    // The render pass left the image in TRANSFER_SRC_OPTIMAL; the barrier is for the visibility of the attachment
    // writes to the copy (the subpass dependency only covers the transition).
    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.layerCount = 1;
    sVk.vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                             0, nullptr, 0, nullptr, 1, &barrier);
    VkBufferImageCopy region = {};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent.width = static_cast<unsigned int>(width);
    region.imageExtent.height = static_cast<unsigned int>(height);
    region.imageExtent.depth = 1;
    sVk.vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback, 1, &region);
    sVk.vkEndCommandBuffer(commands);
    VkSubmitInfo submit = {};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &commands;
    if (sVk.vkQueueSubmit(sQueue, 1, &submit, VK_NULL_HANDLE) != VK_SUCCESS || sVk.vkQueueWaitIdle(sQueue) != VK_SUCCESS)
    {
        Log("vulkan submit failed");
        return false;
    }
    void* pMapped = nullptr;
    if (MapMemory(readbackMemory, &pMapped) != VK_SUCCESS)
    {
        Log("vkMapMemory failed");
        return false;
    }
    std::vector<unsigned char> pixels(static_cast<size_t>(bytes));
    memcpy(&pixels[0], pMapped, bytes);
    bool ok = false;
    if (pPngPath && *pPngPath)
    {
        // The shaders negate the clip Y (sky.vert.glsl has the rule), so the image is the GL picture row for row and
        // the readback is already top-down: the writer takes it with flip=false.
        ok = PortPass3D::SavePng(pPngPath, pixels, width, height, false);
        fprintf(stderr, "[vk3d] sky %dx%d -> %s (%s)\n", width, height, pPngPath, ok ? "ok" : "failed");
    }
    sVk.vkFreeCommandBuffers(sDevice, sPool, 1, &commands);
    sVk.vkDestroyBuffer(sDevice, readback, nullptr);
    FreeMemory(readbackMemory);
    sVk.vkDestroyPipeline(sDevice, pipeline, nullptr);
    sVk.vkDestroyShaderModule(sDevice, vert, nullptr);
    sVk.vkDestroyShaderModule(sDevice, frag, nullptr);
    sVk.vkDestroyPipelineLayout(sDevice, layout, nullptr);
    sVk.vkDestroyFramebuffer(sDevice, framebuffer, nullptr);
    sVk.vkDestroyRenderPass(sDevice, renderPass, nullptr);
    sVk.vkDestroyImageView(sDevice, view, nullptr);
    sVk.vkDestroyImage(sDevice, image, nullptr);
    FreeMemory(imageMemory);
    return ok;
}
struct TracePass; // vk3d_trace.inl
void DestroyTracePass(TracePass* pPass);
namespace
{
// The per-batch push block of the world pipeline: the same four floats world.vert.glsl / world.frag.glsl declare.
struct WorldPush
{
    float mAlphaTest;
    float mWater;
    float mFlatShade;
    float mShadowPass;
    float mBumpStrength;
    float mBumpView;
    float mParallax;
    float mGrass; // a layer of blades (world3d.hpp, GrassLayer); 0 the tile itself
};

struct WorldDraw
{
    unsigned int mFirstVertex;
    int mVertexCount;
    int mTexture;
    bool mAlpha;
    bool mWater;
    bool mFlat;
    bool mGrass;
    float mNear; // squared cells from the eye to the nearest point of its box
};

// Owns every Vulkan object WorldShot creates. The V1 world pass is still a test path invoked once per API request
// (docs-3d/VULKAN-3D.md), so per-call objects are acceptable here; V4/V5 turn the pass into the frame's persistent
// path, where these objects live with the device.
// Turn 1217: what the processor writes for a shot and the card reads while it draws: two of each to a cached shot, so the
// next shot is built while the card still draws the last one. WorldObjects is one lane and holds the other (Turn).
struct ShotLane
{
    VkBuffer mFrameBuffer = VK_NULL_HANDLE;
    GpuMemory mFrameMemory = VK_NULL_HANDLE;
    VkBuffer mDynBuffer = VK_NULL_HANDLE;
    GpuMemory mDynMemory = VK_NULL_HANDLE;
    VkBuffer mLampBuffer = VK_NULL_HANDLE;
    GpuMemory mLampMemory = VK_NULL_HANDLE;
    VkDescriptorPool mDescriptorPool = VK_NULL_HANDLE;
    VkCommandBuffer mCommands = VK_NULL_HANDLE;
    VkBuffer mShadowFrameBuffer = VK_NULL_HANDLE;
    GpuMemory mShadowFrameMemory = VK_NULL_HANDLE;
    VkBuffer mModelBuffer = VK_NULL_HANDLE;
    GpuMemory mModelMemory = VK_NULL_HANDLE;
    // Turn 717: the skinning matrices of this shot's skinned draws (PortVkModels::BoneBlock, one per pose change).
    VkBuffer mModelBoneBuffer = VK_NULL_HANDLE;
    GpuMemory mModelBoneMemory = VK_NULL_HANDLE;
    unsigned int mModelBoneCapacity = 0;
    VkBuffer mParticleBuffer = VK_NULL_HANDLE;
    GpuMemory mParticleMemory = VK_NULL_HANDLE;
    unsigned int mParticleCapacity = 0;
    VkBuffer mSpriteBuffer = VK_NULL_HANDLE;
    GpuMemory mSpriteMemory = VK_NULL_HANDLE;
    VkBuffer mSpriteVertexBuffer = VK_NULL_HANDLE;
    GpuMemory mSpriteVertexMemory = VK_NULL_HANDLE;
    VkBuffer mCasterModelBuffer = VK_NULL_HANDLE;
    // Turn 345: the top-down sprite cards' quads (world vertex format), drawn by the shadow passes with the world's
    // depth pipeline and one shadow descriptor set per card texture.
    VkBuffer mCasterCardBuffer = VK_NULL_HANDLE;
    GpuMemory mCasterCardMemory = VK_NULL_HANDLE;
    unsigned int mCasterCardCapacity = 0;
    GpuMemory mCasterModelMemory = VK_NULL_HANDLE;
    VkBuffer mCasterSpriteBuffer = VK_NULL_HANDLE;
    GpuMemory mCasterSpriteMemory = VK_NULL_HANDLE;
    VkDescriptorPool mPostPool = VK_NULL_HANDLE;
    VkBuffer mPostParamsBuffer = VK_NULL_HANDLE;
    GpuMemory mPostParamsMemory = VK_NULL_HANDLE;
    VkDescriptorSet mPostSet = VK_NULL_HANDLE;
    unsigned int mFrameCapacity = 0;
    unsigned int mDynCapacity = 0;
    unsigned int mLampCapacity = 0;
    unsigned int mShadowFrameCapacity = 0;
    unsigned int mModelCapacity = 0;
    unsigned int mSpriteCapacity = 0;
    unsigned int mSpriteQuadCapacity = 0;
    unsigned int mCasterModelCapacity = 0;
    unsigned int mCasterSpriteCapacity = 0;
    VkDescriptorPool mShotPool = VK_NULL_HANDLE;
    int mShotPoolSets = 0;
    std::vector<VkDescriptorSet> mWorldSets;
    std::vector<VkDescriptorSet> mShadowSets;
    bool mLaneBuilt = false; // its sets name the buffers and the pictures

    void Destroy()
    {
        for (VkDescriptorPool pool : {mShotPool, mDescriptorPool, mPostPool})
        {
            if (pool) { sVk.vkDestroyDescriptorPool(sDevice, pool, nullptr); }
        }
        if (mCommands && sPool) { sVk.vkFreeCommandBuffers(sDevice, sPool, 1, &mCommands); }
        for (VkBuffer buffer : {mFrameBuffer, mDynBuffer, mLampBuffer, mShadowFrameBuffer, mModelBuffer, mModelBoneBuffer, mParticleBuffer,
                                mSpriteBuffer, mSpriteVertexBuffer, mCasterModelBuffer, mCasterCardBuffer, mCasterSpriteBuffer,
                                mPostParamsBuffer})
        {
            if (buffer) { sVk.vkDestroyBuffer(sDevice, buffer, nullptr); }
        }
        for (GpuMemory memory : {mFrameMemory, mDynMemory, mLampMemory, mShadowFrameMemory, mModelMemory, mModelBoneMemory, mParticleMemory,
                                 mSpriteMemory, mSpriteVertexMemory, mCasterModelMemory, mCasterCardMemory, mCasterSpriteMemory,
                                 mPostParamsMemory})
        {
            if (memory) { FreeMemory(memory); }
        }
    }
};

struct WorldObjects : ShotLane
{
    ShotLane mOther;
    void TurnLanes() { std::swap(static_cast<ShotLane&>(*this), mOther); }
    VkImage mColour = VK_NULL_HANDLE;
    VkImage mDepth = VK_NULL_HANDLE;
    GpuMemory mColourMemory = VK_NULL_HANDLE;
    GpuMemory mDepthMemory = VK_NULL_HANDLE;
    VkImageView mColourView = VK_NULL_HANDLE;
    VkImageView mDepthView = VK_NULL_HANDLE;
    // Turn 339: the scene depth as a colour attachment (R32_SFLOAT, written with gl_FragCoord.z by the world, model
    // and sprite shaders) — the post pass samples this at binding 1 instead of the D32_SFLOAT depth image, whose
    // sampler2D read came out as noise on AMD's Windows driver (turn 336).
    VkImage mSceneDepth = VK_NULL_HANDLE;
    GpuMemory mSceneDepthMemory = VK_NULL_HANDLE;
    VkImageView mSceneDepthView = VK_NULL_HANDLE;
    // Turn 593: soft particles — the previous shot's depth attachment, copied after the colour pass (the sprite
    // program's effect quads sample it, binding 14). The shot object is cached per size/flags, so the copy is the
    // frame before's depth: one frame of lag, which an effect quad crossing a wall does not show.
    VkImage mPrevDepth = VK_NULL_HANDLE;
    GpuMemory mPrevDepthMemory = VK_NULL_HANDLE;
    VkImageView mPrevDepthView = VK_NULL_HANDLE;
    bool mPrevDepthInit = false;
    // The reflection shot draws into the persistent mirror target: its colour image and view are not this shot's.
    bool mColourExternal = false;
    // V5: the tiles, dummy texel, water map and world vertex buffer belong to the shot cache, not to this shot.
    bool mWorldCacheBorrowed = false;
    // V5 part 2: the shadow maps, their render pass, framebuffers and sampler belong to the shadow cache.
    bool mShadowCacheBorrowed = false;
    // Turn 315: the captured model textures belong to the device's texture cache; the shot only borrows the handles.
    bool mModelTexturesBorrowed = false;
    VkRenderPass mRenderPass = VK_NULL_HANDLE;
    VkFramebuffer mFramebuffer = VK_NULL_HANDLE;
    VkRenderPass mSkyRenderPass = VK_NULL_HANDLE; // turn 1154: mRenderPass again, on top of the world it drew
    VkDescriptorSetLayout mSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout mWorldLayout = VK_NULL_HANDLE;
    VkPipelineLayout mSkyLayout = VK_NULL_HANDLE;
    VkPipeline mWorldOpaque = VK_NULL_HANDLE;
    VkPipeline mWorldCutOut = VK_NULL_HANDLE;
    VkPipeline mSkyPipeline = VK_NULL_HANDLE;
    VkShaderModule mVert = VK_NULL_HANDLE;
    VkShaderModule mFrag = VK_NULL_HANDLE;
    VkShaderModule mSkyVert = VK_NULL_HANDLE;
    VkShaderModule mSkyFrag = VK_NULL_HANDLE;
    VkSampler mTileSampler = VK_NULL_HANDLE;
    VkSampler mBumpSampler = VK_NULL_HANDLE;
    VkSampler mWaterSampler = VK_NULL_HANDLE;
    VkBuffer mVertexBuffer = VK_NULL_HANDLE;
    GpuMemory mVertexMemory = VK_NULL_HANDLE;
    VkBuffer mReadback = VK_NULL_HANDLE;
    GpuMemory mReadbackMemory = VK_NULL_HANDLE;
    // Turn 342: the shadow-only shot's depth readback (the far and near cascades and the lamp atlas, one buffer).
    VkBuffer mShadowReadback = VK_NULL_HANDLE;
    GpuMemory mShadowReadbackMemory = VK_NULL_HANDLE;
    WorldTexture mWaterSpec;
    WorldTexture mDummy;
    std::vector<WorldTexture> mTiles;
    std::vector<WorldTexture> mTileNormals;
    std::vector<WorldTexture> mTileSpecs;
    WorldTexture mFlatNormal;
    WorldTexture mFlatSpec;
    // V3: the shadow maps (sun far/near maps and the 4x4 lamp atlas), the depth-only render pass they share and the
    // shadow pass's own descriptor sets (binding 0 is a dynamic uniform buffer over the pass slices).
    VkImage mFarImage = VK_NULL_HANDLE, mNearImage = VK_NULL_HANDLE, mLampShadowImage = VK_NULL_HANDLE;
    GpuMemory mFarMemory = VK_NULL_HANDLE, mNearMemory = VK_NULL_HANDLE, mLampShadowMemory = VK_NULL_HANDLE;
    VkImageView mFarView = VK_NULL_HANDLE, mNearView = VK_NULL_HANDLE, mLampShadowView = VK_NULL_HANDLE;
    VkFramebuffer mFarFramebuffer = VK_NULL_HANDLE, mNearFramebuffer = VK_NULL_HANDLE, mLampShadowFramebuffer = VK_NULL_HANDLE;
    VkRenderPass mShadowRenderPass = VK_NULL_HANDLE;
    VkDescriptorSetLayout mShadowSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout mShadowLayout = VK_NULL_HANDLE;
    VkPipeline mShadowSunPipeline = VK_NULL_HANDLE, mShadowLampPipeline = VK_NULL_HANDLE;
    VkSampler mShadowSampler = VK_NULL_HANDLE;
    // V2: the model pass — the captured GL model draws (vk_models.cpp) with their own set layout, pipeline and
    // per-draw frame slices.
    VkDescriptorSetLayout mModelSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout mModelLayout = VK_NULL_HANDLE;
    VkPipeline mModelPipeline = VK_NULL_HANDLE;
    VkShaderModule mModelVert = VK_NULL_HANDLE;
    VkShaderModule mModelFrag = VK_NULL_HANDLE;
    VkSampler mModelLinearSampler = VK_NULL_HANDLE;
    VkSampler mModelSpriteSampler = VK_NULL_HANDLE;
    // The pedestrians' detail tiles repeat across the body (kDetailRepeat): a tiling sampler of their own.
    VkSampler mModelRepeatSampler = VK_NULL_HANDLE;
    std::vector<WorldTexture> mModelTextures;
    // V2 part 2: the sprite program's quads (cards, flames, effects) — its own pipeline per blend/depth state.
    VkShaderModule mSpriteVert = VK_NULL_HANDLE;
    VkShaderModule mSpriteFrag = VK_NULL_HANDLE;
    VkPipeline mSpritePipelines[6] = {}; // 5: the particles (turn 1167)
    VkShaderModule mParticleVert = VK_NULL_HANDLE;
    VkShaderModule mParticleFrag = VK_NULL_HANDLE;
    // V3 casters: the model and sprite depth passes' draws, captured from the GL shadow passes.
    VkPipeline mCasterModelSunPipeline = VK_NULL_HANDLE;
    VkPipeline mCasterModelLampPipeline = VK_NULL_HANDLE;
    VkPipeline mCasterModelSunSolid = VK_NULL_HANDLE, mCasterModelLampSolid = VK_NULL_HANDLE; // bodies without holes
    VkPipeline mCasterSpritePipeline = VK_NULL_HANDLE;
    // V4: the post pass (docs-3d/VULKAN-3D.md) — its colour target, render pass, set (colour at 0, the R32 scene
    // depth at 1 since turn 339, the PostFrame block at 2), the two samplers and the pipeline.
    VkImage mPostColour = VK_NULL_HANDLE;
    GpuMemory mPostMemory = VK_NULL_HANDLE;
    VkImageView mPostView = VK_NULL_HANDLE;
    EyeBlur mEyeBlur; // the headset's picture behind the open menu
    VkRenderPass mPostRenderPass = VK_NULL_HANDLE;
    VkFramebuffer mPostFramebuffer = VK_NULL_HANDLE;
    VkDescriptorSetLayout mPostSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout mPostLayout = VK_NULL_HANDLE;
    VkPipeline mPostPipeline = VK_NULL_HANDLE;
    VkShaderModule mPostVert = VK_NULL_HANDLE;
    VkShaderModule mPostFrag = VK_NULL_HANDLE;
    VkSampler mPostColourSampler = VK_NULL_HANDLE;
    VkSampler mPostDepthSampler = VK_NULL_HANDLE;
    bool mTraced = false; // turn 1011: PATH TRACING: this shot's light comes from traced rays
    TracePass* mpTrace = nullptr;
    GatherPass mGather; // turn 1004: the light gather ahead of the post pass
    TaaPass mTaa;
    CloudPass mClouds;  // turn 1089: the clouds of the sky and their shadow, ahead of the colour pass
    VkPipeline mWorldDepth = VK_NULL_HANDLE; // turn 1089: the opaque world's depth alone, ahead of its colour
    VkPipeline mWorldLit = VK_NULL_HANDLE;   // and its colour against that depth
    VkPipeline mShadowSunSolid = VK_NULL_HANDLE, mShadowLampSolid = VK_NULL_HANDLE; // casters without holes
    // Turn 331: a WorldObjects lives in the shot cache (WorldShotEntry) and is reused by every shot of the same
    // configuration; only its contents change. The host buffers grow (EnsureBuffer) instead of being recreated, the
    // world and shadow tile sets stay allocated under mDescriptorPool and the per-shot model/sprite/caster sets come
    // from mShotPool, which is reset every shot.
    unsigned int mPostParamsCapacity = 0;
    unsigned int mReadbackCapacity = 0;
    unsigned int mShadowReadbackCapacity = 0;

    ~WorldObjects()
    {
        if (!sDevice)
        {
            return;
        }
        sVk.vkDeviceWaitIdle(sDevice);
        mGather.Destroy();
        mTaa.Destroy();
        mClouds.Destroy();
        for (VkPipeline pipeline : {mWorldDepth, mWorldLit, mShadowSunSolid, mShadowLampSolid})
        {
            if (pipeline) { sVk.vkDestroyPipeline(sDevice, pipeline, nullptr); }
        }
        DestroyTracePass(mpTrace);
        ShotLane::Destroy();
        mOther.Destroy();
        if (!mWorldCacheBorrowed)
        {
            DestroyWorldTexture(&mWaterSpec);
            DestroyWorldTexture(&mDummy);
            DestroyWorldTexture(&mFlatNormal);
            DestroyWorldTexture(&mFlatSpec);
            for (size_t i = 0; i < mTiles.size(); i++)
            {
                DestroyWorldTexture(&mTiles[i]);
            }
            for (size_t i = 0; i < mTileNormals.size(); i++)
            {
                DestroyWorldTexture(&mTileNormals[i]);
            }
            for (size_t i = 0; i < mTileSpecs.size(); i++)
            {
                DestroyWorldTexture(&mTileSpecs[i]);
            }
        }
        for (VkPipeline pipeline : mSpritePipelines)
        {
            if (pipeline) { sVk.vkDestroyPipeline(sDevice, pipeline, nullptr); }
        }
        if (mParticleVert) { sVk.vkDestroyShaderModule(sDevice, mParticleVert, nullptr); }
        if (mParticleFrag) { sVk.vkDestroyShaderModule(sDevice, mParticleFrag, nullptr); }
        if (mSpriteVert) { sVk.vkDestroyShaderModule(sDevice, mSpriteVert, nullptr); }
        if (mSpriteFrag) { sVk.vkDestroyShaderModule(sDevice, mSpriteFrag, nullptr); }
        if (mCasterModelSunPipeline) { sVk.vkDestroyPipeline(sDevice, mCasterModelSunPipeline, nullptr); }
        if (mCasterModelLampPipeline) { sVk.vkDestroyPipeline(sDevice, mCasterModelLampPipeline, nullptr); }
        if (mCasterModelSunSolid) { sVk.vkDestroyPipeline(sDevice, mCasterModelSunSolid, nullptr); }
        if (mCasterModelLampSolid) { sVk.vkDestroyPipeline(sDevice, mCasterModelLampSolid, nullptr); }
        if (mCasterSpritePipeline) { sVk.vkDestroyPipeline(sDevice, mCasterSpritePipeline, nullptr); }
        if (mPostPipeline) { sVk.vkDestroyPipeline(sDevice, mPostPipeline, nullptr); }
        if (mPostVert) { sVk.vkDestroyShaderModule(sDevice, mPostVert, nullptr); }
        if (mPostFrag) { sVk.vkDestroyShaderModule(sDevice, mPostFrag, nullptr); }
        if (mPostColourSampler) { sVk.vkDestroySampler(sDevice, mPostColourSampler, nullptr); }
        if (mPostDepthSampler) { sVk.vkDestroySampler(sDevice, mPostDepthSampler, nullptr); }
        if (mPostLayout) { sVk.vkDestroyPipelineLayout(sDevice, mPostLayout, nullptr); }
        if (mPostSetLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mPostSetLayout, nullptr); }
        if (mPostFramebuffer) { sVk.vkDestroyFramebuffer(sDevice, mPostFramebuffer, nullptr); }
        if (mPostRenderPass) { sVk.vkDestroyRenderPass(sDevice, mPostRenderPass, nullptr); }
        if (mPostView) { sVk.vkDestroyImageView(sDevice, mPostView, nullptr); }
        if (mPostColour) { sVk.vkDestroyImage(sDevice, mPostColour, nullptr); }
        if (mPostMemory) { FreeMemory(mPostMemory); }
        mEyeBlur.Destroy();
        if (mModelPipeline) { sVk.vkDestroyPipeline(sDevice, mModelPipeline, nullptr); }
        if (mModelVert) { sVk.vkDestroyShaderModule(sDevice, mModelVert, nullptr); }
        if (mModelFrag) { sVk.vkDestroyShaderModule(sDevice, mModelFrag, nullptr); }
        if (mModelLinearSampler) { sVk.vkDestroySampler(sDevice, mModelLinearSampler, nullptr); }
        if (mModelRepeatSampler) { sVk.vkDestroySampler(sDevice, mModelRepeatSampler, nullptr); }
        if (mModelSpriteSampler) { sVk.vkDestroySampler(sDevice, mModelSpriteSampler, nullptr); }
        if (!mModelTexturesBorrowed)
        {
            for (size_t i = 0; i < mModelTextures.size(); i++) { DestroyWorldTexture(&mModelTextures[i]); }
        }
        if (mModelLayout) { sVk.vkDestroyPipelineLayout(sDevice, mModelLayout, nullptr); }
        if (mModelSetLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mModelSetLayout, nullptr); }
        if (mShadowSunPipeline) { sVk.vkDestroyPipeline(sDevice, mShadowSunPipeline, nullptr); }
        if (mShadowLampPipeline) { sVk.vkDestroyPipeline(sDevice, mShadowLampPipeline, nullptr); }
        if (!mShadowCacheBorrowed)
        {
            if (mShadowSampler) { sVk.vkDestroySampler(sDevice, mShadowSampler, nullptr); }
            if (mFarFramebuffer) { sVk.vkDestroyFramebuffer(sDevice, mFarFramebuffer, nullptr); }
            if (mNearFramebuffer) { sVk.vkDestroyFramebuffer(sDevice, mNearFramebuffer, nullptr); }
            if (mLampShadowFramebuffer) { sVk.vkDestroyFramebuffer(sDevice, mLampShadowFramebuffer, nullptr); }
            if (mShadowRenderPass) { sVk.vkDestroyRenderPass(sDevice, mShadowRenderPass, nullptr); }
            if (mFarView) { sVk.vkDestroyImageView(sDevice, mFarView, nullptr); }
            if (mFarImage) { sVk.vkDestroyImage(sDevice, mFarImage, nullptr); }
            if (mFarMemory) { FreeMemory(mFarMemory); }
            if (mNearView) { sVk.vkDestroyImageView(sDevice, mNearView, nullptr); }
            if (mNearImage) { sVk.vkDestroyImage(sDevice, mNearImage, nullptr); }
            if (mNearMemory) { FreeMemory(mNearMemory); }
            if (mLampShadowView) { sVk.vkDestroyImageView(sDevice, mLampShadowView, nullptr); }
            if (mLampShadowImage) { sVk.vkDestroyImage(sDevice, mLampShadowImage, nullptr); }
            if (mLampShadowMemory) { FreeMemory(mLampShadowMemory); }
        }
        if (mShadowLayout) { sVk.vkDestroyPipelineLayout(sDevice, mShadowLayout, nullptr); }
        if (mShadowSetLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mShadowSetLayout, nullptr); }
        if (!mWorldCacheBorrowed)
        {
            if (mVertexBuffer) { sVk.vkDestroyBuffer(sDevice, mVertexBuffer, nullptr); }
            if (mVertexMemory) { FreeMemory(mVertexMemory); }
        }
        if (mReadback) { sVk.vkDestroyBuffer(sDevice, mReadback, nullptr); }
        if (mReadbackMemory) { FreeMemory(mReadbackMemory); }
        if (mShadowReadback) { sVk.vkDestroyBuffer(sDevice, mShadowReadback, nullptr); }
        if (mShadowReadbackMemory) { FreeMemory(mShadowReadbackMemory); }
        if (mTileSampler) { sVk.vkDestroySampler(sDevice, mTileSampler, nullptr); }
        if (mBumpSampler) { sVk.vkDestroySampler(sDevice, mBumpSampler, nullptr); }
        if (mWaterSampler) { sVk.vkDestroySampler(sDevice, mWaterSampler, nullptr); }
        if (mWorldOpaque) { sVk.vkDestroyPipeline(sDevice, mWorldOpaque, nullptr); }
        if (mWorldCutOut) { sVk.vkDestroyPipeline(sDevice, mWorldCutOut, nullptr); }
        if (mSkyPipeline) { sVk.vkDestroyPipeline(sDevice, mSkyPipeline, nullptr); }
        if (mVert) { sVk.vkDestroyShaderModule(sDevice, mVert, nullptr); }
        if (mFrag) { sVk.vkDestroyShaderModule(sDevice, mFrag, nullptr); }
        if (mSkyVert) { sVk.vkDestroyShaderModule(sDevice, mSkyVert, nullptr); }
        if (mSkyFrag) { sVk.vkDestroyShaderModule(sDevice, mSkyFrag, nullptr); }
        if (mSetLayout) { sVk.vkDestroyDescriptorSetLayout(sDevice, mSetLayout, nullptr); }
        if (mWorldLayout) { sVk.vkDestroyPipelineLayout(sDevice, mWorldLayout, nullptr); }
        if (mSkyLayout) { sVk.vkDestroyPipelineLayout(sDevice, mSkyLayout, nullptr); }
        if (mFramebuffer) { sVk.vkDestroyFramebuffer(sDevice, mFramebuffer, nullptr); }
        if (mRenderPass) { sVk.vkDestroyRenderPass(sDevice, mRenderPass, nullptr); }
        if (mSkyRenderPass) { sVk.vkDestroyRenderPass(sDevice, mSkyRenderPass, nullptr); }
        if (mDepthView) { sVk.vkDestroyImageView(sDevice, mDepthView, nullptr); }
        if (mDepth) { sVk.vkDestroyImage(sDevice, mDepth, nullptr); }
        if (mDepthMemory) { FreeMemory(mDepthMemory); }
        if (mSceneDepthView) { sVk.vkDestroyImageView(sDevice, mSceneDepthView, nullptr); }
        if (mSceneDepth) { sVk.vkDestroyImage(sDevice, mSceneDepth, nullptr); }
        if (mSceneDepthMemory) { FreeMemory(mSceneDepthMemory); }
        if (mPrevDepthView) { sVk.vkDestroyImageView(sDevice, mPrevDepthView, nullptr); }
        if (mPrevDepth) { sVk.vkDestroyImage(sDevice, mPrevDepth, nullptr); }
        if (mPrevDepthMemory) { FreeMemory(mPrevDepthMemory); }
        if (!mColourExternal)
        {
            if (mColourView) { sVk.vkDestroyImageView(sDevice, mColourView, nullptr); }
            if (mColour) { sVk.vkDestroyImage(sDevice, mColour, nullptr); }
            if (mColourMemory) { FreeMemory(mColourMemory); }
        }
    }
};

bool CreateWorldSampler(VkFilter magFilter, VkSampler* pSampler)
{
    VkSamplerCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = magFilter;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.anisotropyEnable = VK_FALSE;
    info.compareEnable = VK_FALSE;
    info.minLod = 0.0f;
    info.maxLod = VK_LOD_CLAMP_NONE;
    return sVk.vkCreateSampler(sDevice, &info, nullptr, pSampler) == VK_SUCCESS;
}

// Turn 299: the tile sampler as the GL 3D world has it — the top-down view's own filter option
// (PortPass3D::TileTextureFilter: 0 bilinear, 1 trilinear, 2 anisotropic, 3 pixelated, 4 sharp bilinear) near by, and
// mips and anisotropy with every choice, or the distant streets shimmer.
bool CreateTileSampler(int filter, VkSampler* pSampler, bool clamp = false)
{
    VkSamplerCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = filter == 3 ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    // Turn 543: the relief maps want CLAMP_TO_EDGE (their border is the tile's own edge); the tile art keeps REPEAT
    // for the sea ring's UVs past one tile.
    const VkSamplerAddressMode wrap = clamp ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.addressModeU = wrap;
    info.addressModeV = wrap;
    info.addressModeW = wrap;
    info.anisotropyEnable = sAnisoAvailable ? VK_TRUE : VK_FALSE;
    info.maxAnisotropy = info.anisotropyEnable ? sMaxAnisotropy : 1.0f;
    info.compareEnable = VK_FALSE;
    info.minLod = 0.0f;
    info.maxLod = VK_LOD_CLAMP_NONE;
    return sVk.vkCreateSampler(sDevice, &info, nullptr, pSampler) == VK_SUCCESS;
}


// Turn 1011: the two extra pictures of a traced shot (PATH TRACING): 2 the surface's colour, 3 its normal and mirror. An
// opaque draw writes them, a fading one mixes the colour in as it does the picture, a sprite only covers what is behind.
enum TraceCover { kTraceOpaque, kTraceFading, kTraceCovers, kTraceNothing };
void TraceAttachments(VkPipelineColorBlendAttachmentState* pBlend, TraceCover cover)
{
    const VkColorComponentFlags all =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    pBlend[2].colorWriteMask = pBlend[3].colorWriteMask = cover == kTraceNothing ? 0u : all;
    if (cover == kTraceFading || cover == kTraceCovers)
    {
        pBlend[2].blendEnable = VK_TRUE;
        pBlend[2].srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        pBlend[2].dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        pBlend[2].srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        pBlend[2].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    }
    if (cover == kTraceCovers)
    {
        // The normal stays, the mirror (its alpha) is covered.
        pBlend[3].colorWriteMask = VK_COLOR_COMPONENT_A_BIT;
        pBlend[3].blendEnable = VK_TRUE;
        pBlend[3].srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        pBlend[3].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    }
}

// Turn 1089: kDepthOwn tests and writes as it goes; kDepthOnly has no fragment stage and no colour; kDepthThere finds the
// depth of kDepthOnly in place and only compares.
enum WorldDepthUse
{
    kDepthOwn,
    kDepthOnly,
    kDepthThere,
};

VkPipeline BuildWorldPipeline(VkRenderPass renderPass, VkPipelineLayout layout, VkShaderModule vert, VkShaderModule frag,
                              bool cutOut, unsigned int colourCount = 2, bool lampBias = false, WorldDepthUse use = kDepthOwn)
{
    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";
    VkVertexInputBindingDescription binding = {};
    binding.binding = 0;
    binding.stride = sizeof(WorldVertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription attributes[4] = {};
    attributes[0].location = 0;
    attributes[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    attributes[0].offset = offsetof(WorldVertex, mPos);
    attributes[1].location = 1;
    attributes[1].format = WorldNormalFormat();
    attributes[1].offset = offsetof(WorldVertex, mNrm);
    attributes[2].location = 2;
    attributes[2].format = VK_FORMAT_R32G32_SFLOAT;
    attributes[2].offset = offsetof(WorldVertex, mUv);
    // Turn 299: the face's shade code (Vertex::mShade).
    attributes[3].location = 3;
    attributes[3].format = VK_FORMAT_R32_SFLOAT;
    attributes[3].offset = offsetof(WorldVertex, mShade);
    VkPipelineVertexInputStateCreateInfo vertexInput = {};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;
    vertexInput.vertexAttributeDescriptionCount = 4;
    vertexInput.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster = {};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    // Two sided like the GL program (GL_CULL_FACE off): the shader flips the normal towards the eye.
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;
    // A cut-out tile is coplanar with the wall behind it: the GL path pulls it forward with glPolygonOffset(-1, -2),
    // the Vulkan pipeline does the same with its static depth bias. A lamp depth pass uses the GL path's
    // glPolygonOffset(2, 2) the same way.
    raster.depthBiasEnable = (cutOut || lampBias) ? VK_TRUE : VK_FALSE;
    raster.depthBiasConstantFactor = lampBias ? 2.0f : -2.0f;
    raster.depthBiasSlopeFactor = lampBias ? 2.0f : -1.0f;
    VkPipelineMultisampleStateCreateInfo multisample = {};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depthStencil = {};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = use == kDepthThere ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_LESS;
    depthStencil.depthWriteEnable = use == kDepthThere ? VK_FALSE : VK_TRUE;
    VkPipelineColorBlendAttachmentState blendAttachments[4] = {};
    if (use != kDepthOnly)
    {
        blendAttachments[0].colorWriteMask =
            VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        // Turn 339: attachment 1 is the scene depth (R32_SFLOAT, gl_FragCoord.z); written straight, no blend.
        blendAttachments[1].colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
        TraceAttachments(blendAttachments, kTraceOpaque);
    }
    VkPipelineColorBlendStateCreateInfo blend = {};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    // Two in the world pass (colour + scene depth), none in the depth-only shadow passes.
    blend.attachmentCount = colourCount;
    blend.pAttachments = colourCount > 0 ? blendAttachments : nullptr;
    const VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = use == kDepthOnly ? 1 : 2; // the depth alone needs no fragment stage
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &raster;
    pipelineInfo.pMultisampleState = &multisample;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &blend;
    pipelineInfo.pDynamicState = &dynamic;
    pipelineInfo.layout = layout;
    pipelineInfo.renderPass = renderPass;
    pipelineInfo.subpass = 0;
    VkPipeline pipeline = VK_NULL_HANDLE;
    const bool pipelineBuilt = sVk.vkCreateGraphicsPipelines(sDevice, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) == VK_SUCCESS;
    PortShader::TallyNote("vulkan", "pipeline BuildWorldPipeline", pipelineBuilt); // turn 1055
    if (!pipelineBuilt)
    {
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

// The model pass's samplers, with the GL path's settings: linear with trilinear mips and anisotropy, clamp to edge.
// The upscaled sprite plan and the car sheet have a mip bias as well (SetSpriteTexParams); the rim, end and class
// strips use the shadow sampler (nearest, no mips, clamp).
bool CreateModelSampler(float lodBias, VkSampler* pSampler, bool repeat = false)
{
    VkSamplerCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    info.addressModeU = repeat ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = repeat ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = repeat ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.mipLodBias = lodBias;
    info.anisotropyEnable = sAnisoAvailable ? VK_TRUE : VK_FALSE;
    info.maxAnisotropy = sMaxAnisotropy < 8.0f ? sMaxAnisotropy : 8.0f;
    info.compareEnable = VK_FALSE;
    info.minLod = 0.0f;
    info.maxLod = VK_LOD_CLAMP_NONE;
    return sVk.vkCreateSampler(sDevice, &info, nullptr, pSampler) == VK_SUCCESS;
}

// The model program's pipeline (shader/models.vert.glsl + models.frag.glsl in Vulkan flavour): the GL vertex format
// (pos, nrm, uv, 4 joints, 4 weights = 16 floats), culling off like the GL pass, depth test LEQUAL + write, and the
// colour pass's blend (SRC_ALPHA / ONE_MINUS_SRC_ALPHA, alpha ONE / ONE_MINUS_SRC_ALPHA) for the body fade.
VkPipeline BuildModelPipeline(VkRenderPass renderPass, VkPipelineLayout layout, VkShaderModule vert, VkShaderModule frag,
                              unsigned int colourCount = 2, bool lampBias = false)
{
    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";
    VkVertexInputBindingDescription binding = {};
    binding.binding = 0;
    binding.stride = sizeof(ModelVertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkPipelineVertexInputStateCreateInfo vertexInput = {};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;
    vertexInput.vertexAttributeDescriptionCount = 5;
    vertexInput.pVertexAttributeDescriptions = kModelAttributes;
    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster = {};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;
    // A caster pipeline runs in the depth-only shadow passes: the lamp pass carries the GL path's
    // glPolygonOffset(2, 2) as its static depth bias, the sun's passes none.
    raster.depthBiasEnable = lampBias ? VK_TRUE : VK_FALSE;
    raster.depthBiasConstantFactor = 2.0f;
    raster.depthBiasSlopeFactor = 2.0f;
    VkPipelineMultisampleStateCreateInfo multisample = {};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depthStencil = {};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL; // a fading body is drawn twice (models3d_draw.cpp)
    VkPipelineColorBlendAttachmentState blendAttachment = {};
    blendAttachment.blendEnable = VK_TRUE;
    blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendAttachmentState blendAttachments[4] = {};
    blendAttachments[0] = blendAttachment;
    // Turn 339: attachment 1 is the scene depth (R32_SFLOAT, gl_FragCoord.z), written straight, no blend.
    blendAttachments[1].colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
    TraceAttachments(blendAttachments, kTraceFading);
    VkPipelineColorBlendStateCreateInfo blend = {};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = colourCount;
    blend.pAttachments = colourCount > 0 ? blendAttachments : nullptr;
    const VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = frag ? 2 : 1; // a caster without holes has no fragment stage
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &raster;
    pipelineInfo.pMultisampleState = &multisample;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &blend;
    pipelineInfo.pDynamicState = &dynamic;
    pipelineInfo.layout = layout;
    pipelineInfo.renderPass = renderPass;
    pipelineInfo.subpass = 0;
    VkPipeline pipeline = VK_NULL_HANDLE;
    const bool pipelineBuilt = sVk.vkCreateGraphicsPipelines(sDevice, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) == VK_SUCCESS;
    PortShader::TallyNote("vulkan", "pipeline BuildModelPipeline", pipelineBuilt); // turn 1055
    if (!pipelineBuilt)
    {
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

// The sprite program's pipeline (shader/models_sprite.*.glsl in Vulkan flavour): one quad (two vec2 vertices), the
// model pass's descriptor set layout, no culling, and the blend/depth state the GL loop sets per group: alpha
// (SRC_ALPHA / ONE_MINUS_SRC_ALPHA, one / one_minus_src_alpha) or additive (SRC_ALPHA / ONE), depth write on for
// the sprite cards and off for the flames and the effect quads, depth test off for the quads drawn over the bodies.
VkPipeline BuildSpritePipeline(VkRenderPass renderPass, VkPipelineLayout layout, VkShaderModule vert, VkShaderModule frag,
                               bool additive, bool depthWrite, bool depthTest, unsigned int colourCount = 2, bool particles = false)
{
    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";
    VkVertexInputBindingDescription binding = {};
    binding.binding = 0;
    binding.stride = particles ? sizeof(PortParticles3D::Vertex) : sizeof(float) * 4;
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription attributes[4] = {};
    attributes[0].location = 0;
    attributes[0].format = particles ? VK_FORMAT_R32G32B32_SFLOAT : VK_FORMAT_R32G32_SFLOAT;
    attributes[0].offset = 0;
    attributes[1].location = 1;
    attributes[1].format = VK_FORMAT_R32G32_SFLOAT;
    attributes[1].offset = particles ? offsetof(PortParticles3D::Vertex, mUv) : sizeof(float) * 2;
    attributes[2].location = 2;
    attributes[2].format = VK_FORMAT_R8G8B8A8_UNORM;
    attributes[2].offset = offsetof(PortParticles3D::Vertex, mTint);
    attributes[3].location = 3;
    attributes[3].format = VK_FORMAT_R8G8B8A8_UNORM;
    attributes[3].offset = offsetof(PortParticles3D::Vertex, mFire);
    VkPipelineVertexInputStateCreateInfo vertexInput = {};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;
    vertexInput.vertexAttributeDescriptionCount = particles ? 4 : 2;
    vertexInput.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster = {};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo multisample = {};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depthStencil = {};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = depthTest ? VK_TRUE : VK_FALSE;
    depthStencil.depthWriteEnable = depthWrite ? VK_TRUE : VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState blendAttachment = {};
    blendAttachment.blendEnable = VK_TRUE;
    blendAttachment.srcColorBlendFactor = particles ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_SRC_ALPHA;
    blendAttachment.dstColorBlendFactor = additive ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstAlphaBlendFactor = additive ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendAttachmentState blendAttachments[4] = {};
    blendAttachments[0] = blendAttachment;
    // Turn 339: attachment 1 is the scene depth (R32_SFLOAT, gl_FragCoord.z); only a depth-writing quad (the sprite
    // cards) writes it, the flames and effect quads leave the depth behind them alone like they do in GL.
    blendAttachments[1].colorWriteMask = depthWrite ? VK_COLOR_COMPONENT_R_BIT : 0u;
    TraceAttachments(blendAttachments, additive ? kTraceNothing : kTraceCovers);
    VkPipelineColorBlendStateCreateInfo blend = {};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = colourCount;
    blend.pAttachments = colourCount > 0 ? blendAttachments : nullptr;
    const VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &raster;
    pipelineInfo.pMultisampleState = &multisample;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &blend;
    pipelineInfo.pDynamicState = &dynamic;
    pipelineInfo.layout = layout;
    pipelineInfo.renderPass = renderPass;
    pipelineInfo.subpass = 0;
    VkPipeline pipeline = VK_NULL_HANDLE;
    const bool pipelineBuilt = sVk.vkCreateGraphicsPipelines(sDevice, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) == VK_SUCCESS;
    PortShader::TallyNote("vulkan", "pipeline BuildSpritePipeline", pipelineBuilt); // turn 1055
    if (!pipelineBuilt)
    {
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

VkPipeline BuildWorldSkyPipeline(VkRenderPass renderPass, VkPipelineLayout layout, VkShaderModule vert,
                                 VkShaderModule frag,
                                 unsigned int colourCount = 2)
{
    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";
    VkPipelineVertexInputStateCreateInfo vertexInput = {};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster = {};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo multisample = {};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    // Turn 786: the sky is drawn after the world, at the far plane (sky.vert.glsl writes z = w), with the depth test
    // on and no depth write: it fills only the pixels the opaque geometry left at the cleared 1.0, so the cloud
    // march runs for the visible sky alone. The picture is the same as when the sky was drawn first.
    VkPipelineDepthStencilStateCreateInfo depthStencil = {};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineColorBlendAttachmentState blendAttachments[4] = {};
    blendAttachments[0].colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend = {};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = colourCount;
    blend.pAttachments = blendAttachments;
    const VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &raster;
    pipelineInfo.pMultisampleState = &multisample;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &blend;
    pipelineInfo.pDynamicState = &dynamic;
    pipelineInfo.layout = layout;
    pipelineInfo.renderPass = renderPass;
    pipelineInfo.subpass = 0;
    VkPipeline pipeline = VK_NULL_HANDLE;
    const bool pipelineBuilt = sVk.vkCreateGraphicsPipelines(sDevice, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) == VK_SUCCESS;
    PortShader::TallyNote("vulkan", "pipeline BuildWorldSkyPipeline", pipelineBuilt); // turn 1055
    if (!pipelineBuilt)
    {
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

// The post pass's pipeline (V4): a full-screen triangle from gl_VertexID, no vertex buffer, no depth, no blend.
VkPipeline BuildPostPipeline(VkRenderPass renderPass, VkPipelineLayout layout, VkShaderModule vert, VkShaderModule frag)
{
    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";
    VkPipelineVertexInputStateCreateInfo vertexInput = {};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster = {};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo multisample = {};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depthStencil = {};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_FALSE;
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_ALWAYS;
    VkPipelineColorBlendAttachmentState blendAttachment = {};
    blendAttachment.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend = {};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &blendAttachment;
    const VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &raster;
    pipelineInfo.pMultisampleState = &multisample;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &blend;
    pipelineInfo.pDynamicState = &dynamic;
    pipelineInfo.layout = layout;
    pipelineInfo.renderPass = renderPass;
    pipelineInfo.subpass = 0;
    VkPipeline pipeline = VK_NULL_HANDLE;
    const bool pipelineBuilt = sVk.vkCreateGraphicsPipelines(sDevice, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) == VK_SUCCESS;
    PortShader::TallyNote("vulkan", "pipeline BuildPostPipeline", pipelineBuilt); // turn 1055
    if (!pipelineBuilt)
    {
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

} // namespace

// Turn 315: one vertex/index buffer pair per (model, mesh), uploaded once and kept with the device. The captured
// model draws and the depth-pass casters name the same retained meshes, and those never change after startup, so a
// shot no longer converts every visible mesh into a concatenated buffer and uploads it again (the "buffers" step of
// the shot build was 2.5-7 ms a shot).
struct ShotMeshBuffers
{
    VkBuffer mVertex = VK_NULL_HANDLE;
    GpuMemory mVertexMemory = VK_NULL_HANDLE;
    VkBuffer mIndex = VK_NULL_HANDLE;
    GpuMemory mIndexMemory = VK_NULL_HANDLE;
    unsigned int mIndexCount = 0;
    unsigned int mVertexCount = 0;
};
// Turn 689: hashed by (model, mesh) — a tree keyed by std::pair was walked once for every model draw and every
// caster in every shot (the build's modelblocks and caster models steps).
std::unordered_map<unsigned long long, ShotMeshBuffers> sShotMeshes;

void DestroyShotMeshes()
{
    if (!sDevice)
    {
        return;
    }
    for (std::unordered_map<unsigned long long, ShotMeshBuffers>::iterator it = sShotMeshes.begin();
         it != sShotMeshes.end(); ++it)
    {
        if (it->second.mVertex) { sVk.vkDestroyBuffer(sDevice, it->second.mVertex, nullptr); }
        if (it->second.mVertexMemory) { FreeMemory(it->second.mVertexMemory); }
        if (it->second.mIndex) { sVk.vkDestroyBuffer(sDevice, it->second.mIndex, nullptr); }
        if (it->second.mIndexMemory) { FreeMemory(it->second.mIndexMemory); }
    }
    sShotMeshes.clear();
}

// The model mesh as Vulkan buffers, built on first use: a ModelVertex each (position, normal, uv, four joints, four
// weights — the layout the model pipeline declares) and one uint32 index list. Null when the model, the mesh or its
// data is missing; a mesh that fails to upload is remembered as empty so a later shot does not retry every frame.
const ShotMeshBuffers* ShotMeshFor(int model, int mesh)
{
    const unsigned long long key = (static_cast<unsigned long long>(static_cast<unsigned int>(model)) << 32) |
                                   static_cast<unsigned int>(mesh);
    std::unordered_map<unsigned long long, ShotMeshBuffers>::iterator it = sShotMeshes.find(key);
    if (it != sShotMeshes.end())
    {
        return it->second.mIndexCount > 0 ? &it->second : nullptr;
    }
    ShotMeshBuffers buffers;
    sShotMeshes[key] = buffers;
    ShotMeshBuffers& slot = sShotMeshes[key];
    const PortModels3D::Mesh* pSource = PortModels3DDraw::SourceMesh(model, mesh);
    if (!pSource)
    {
        return nullptr;
    }
    const PortModels3D::Mesh& src = *pSource;
    if (src.mPos.empty() || src.mIdx.empty())
    {
        return nullptr;
    }
    const Uint64 start = SDL_GetTicksNS();
    const size_t vertexCount = src.mPos.size() / 3u;
    const unsigned int vertexBytes = static_cast<unsigned int>(vertexCount * sizeof(ModelVertex));
    const unsigned int fineBytes = static_cast<unsigned int>(src.mIdx.size() * sizeof(unsigned int));
    const unsigned int farBytes = static_cast<unsigned int>(src.mFarIdx.size() * sizeof(unsigned int));
    const unsigned int indexBytes = fineBytes + farBytes;
    // Turn 670: the meshes are read every frame — device-local host visible (the BAR) when the device has one.
    VkBufferUsageFlags traced = 0;
#if defined(REG2_VK_RAYS)
    if (sTraceAvailable) // turn 1011: the ray scene is built from the same buffers
    {
        traced = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    }
#endif
    void* pVertices = nullptr;
    void* pIndices = nullptr;
    if (!CreateHostBuffer(vertexBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | traced, &slot.mVertex, &slot.mVertexMemory,
                          kHostDeviceLocal) ||
        MapMemory(slot.mVertexMemory, &pVertices) != VK_SUCCESS ||
        !CreateHostBuffer(indexBytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | traced, &slot.mIndex, &slot.mIndexMemory,
                          kHostDeviceLocal) ||
        MapMemory(slot.mIndexMemory, &pIndices) != VK_SUCCESS)
    {
        Log("model mesh upload failed");
        if (slot.mVertex) { sVk.vkDestroyBuffer(sDevice, slot.mVertex, nullptr); slot.mVertex = VK_NULL_HANDLE; }
        if (slot.mVertexMemory) { FreeMemory(slot.mVertexMemory); slot.mVertexMemory = VK_NULL_HANDLE; }
        if (slot.mIndex) { sVk.vkDestroyBuffer(sDevice, slot.mIndex, nullptr); slot.mIndex = VK_NULL_HANDLE; }
        if (slot.mIndexMemory) { FreeMemory(slot.mIndexMemory); slot.mIndexMemory = VK_NULL_HANDLE; }
        return nullptr;
    }
    // Straight into the card's memory, front to back and never read again: it is write-combined.
    for (size_t v = 0; v < vertexCount; v++)
    {
        const bool haveNrm = src.mNrm.size() > v * 3 + 2;
        const bool haveUv = src.mUv.size() > v * 2 + 1;
        ModelVertex vertex = {{src.mPos[v * 3 + 0], src.mPos[v * 3 + 1], src.mPos[v * 3 + 2]},
                              {0, 0, 32767, 0},
                              {haveUv ? src.mUv[v * 2 + 0] : 0.0f, haveUv ? src.mUv[v * 2 + 1] : 0.0f},
                              {},
                              {}};
        for (size_t k = 0; haveNrm && k < 3; k++)
        {
            vertex.mNrm[k] = static_cast<int16_t>(lroundf(std::min(std::max(src.mNrm[v * 3 + k], -1.0f), 1.0f) * 32767.0f));
        }
        for (size_t k = 0; k < 4; k++)
        {
            const int joint = src.mJoints.size() > v * 4 + k ? src.mJoints[v * 4 + k] : -1;
            vertex.mJoints[k] = static_cast<uint16_t>(joint < 0 ? 65535 : std::min(joint, 65534));
            vertex.mWeights[k] = PortPacked::Half(src.mWeights.size() > v * 4 + k ? src.mWeights[v * 4 + k] : 0.0f);
        }
        memcpy(static_cast<unsigned char*>(pVertices) + v * sizeof(vertex), &vertex, sizeof(vertex));
    }
    // The far list follows the fine one (PortVkModels::Draw::mFirstIndex).
    memcpy(pIndices, src.mIdx.data(), fineBytes);
    if (farBytes)
    {
        memcpy(static_cast<unsigned char*>(pIndices) + fineBytes, src.mFarIdx.data(), farBytes);
    }
    slot.mIndexCount = static_cast<unsigned int>(src.mIdx.size());
    slot.mVertexCount = static_cast<unsigned int>(vertexCount);
    PortModels3D::UploadMeter& meter = PortModels3D::Uploads();
    meter.mMeshes++;
    meter.mBytes += vertexBytes + indexBytes;
    meter.mMs += static_cast<double>(SDL_GetTicksNS() - start) * 1e-6;
    return &slot;
}

#include "vk3d_trace.inl"

// Turn 315: one Vulkan image per captured texture (the GL path's own uploads: car sheets, sprites, rim/end/class
// strips), kept with the device and re-uploaded only when the registry entry's version changes. Every shot used to
// create and upload all of them again (the "model textures" step of the build, 2-10 ms a shot).
struct ShotModelTexture
{
    WorldTexture mTexture;
    unsigned int mVersion = 0;
    int mWidth = 0;
    int mHeight = 0;
    int mFilter = -1;
};
std::vector<ShotModelTexture> sModelTextures;

// Turn 479: the staging buffers of everything a submitted shot uploaded (the world's tiles, the model textures, the
// AO volumes and the vertex buffer) are freed once the GPU has finished with them: right after the shot's wait.
// Separate from the shot body so a deferred submission (the reflection shot, waited on by the colour shot) can have
// its cleanup run by that later wait.
void ReleaseUploadStaging()
{
    if (sWorldCache.mFreshTiles)
    {
        for (size_t i = 0; i < sWorldCache.mTiles.size(); i++)
        {
            FreeWorldTextureStaging(&sWorldCache.mTiles[i]);
        }
        for (size_t i = 0; i < sWorldCache.mTileNormals.size(); i++)
        {
            FreeWorldTextureStaging(&sWorldCache.mTileNormals[i]);
        }
        for (size_t i = 0; i < sWorldCache.mTileSpecs.size(); i++)
        {
            FreeWorldTextureStaging(&sWorldCache.mTileSpecs[i]);
        }
        FreeWorldTextureStaging(&sWorldCache.mFlatNormal);
        FreeWorldTextureStaging(&sWorldCache.mFlatSpec);
        FreeWorldTextureStaging(&sWorldCache.mDummy);
        FreeWorldTextureStaging(&sWorldCache.mWaterSpec);
        sWorldCache.mFreshTiles = false;
    }
    for (size_t i = 0; i < sModelTextures.size(); i++)
    {
        if (sModelTextures[i].mTexture.mStaging)
        {
            FreeWorldTextureStaging(&sModelTextures[i].mTexture);
        }
    }
    if (sAoCache.mFresh)
    {
        FreeAoVolumeStaging(&sAoCache.mDummy);
        if (sAoCache.mHasVolumes)
        {
            FreeAoVolumeStaging(&sAoCache.mSides);
            FreeAoVolumeStaging(&sAoCache.mUp);
        }
        sAoCache.mFresh = false;
        sAoCache.mPart[2] = 0;
    }
    sWorldCache.mFreshVertices = false;
}

// Turn 914: run after any wait that covers a shot's submission — its upload staging can be freed and the world's
// CPU copies (the batch vertices, the tile pixels) have reached the GPU and can go. Whoever waited calls this: the
// shot's own wait, or the next frame's wait for a deferred shot (FlushDeferredWait below).
void ReleaseAfterShotWait()
{
    ReleaseUploadStaging();
    if (sWorldCache.mValid)
    {
        // Turn 797: the GPU holds the level — the CPU copies the upload read (the batch vertices, the tile pixels)
        // are dropped. The cached batch list's pointers go with them; the counts and offsets stay.
        // Turn 1059: only when what the GPU holds is this bake. A shot is waited for a frame late, and a level baked
        // again in between (a script changed blocks: a building blown up) lost its new copies here before any shot
        // had read them - "world tile pixels are gone", and the level was baked a second time on the next frame.
        if (sWorldCache.mVertexGeneration == PortWorld3D::VulkanGeneration() &&
            sWorldCache.mGeneration == PortWorld3D::VulkanTileGeneration())
        {
            PortWorld3D::MarkVulkanUploaded();
        }
        for (size_t i = 0; i < sWorldBatches.mBatches.size(); i++)
        {
            sWorldBatches.mBatches[i].mVertices = nullptr;
        }
    }
}

// Turn 1089: the means of the finished shots' stages, in the words of the OpenGL timers (frame3d.cpp, REG2_3D_PROF=2).
// REG2_3D_VKGPU=1 sets the stamps.
void NoteStageTimes(VkQueryPool pool)
{
    unsigned long long at[kGpuStamps] = {};
    if (!sGpuTimeOn || !pool ||
        sVk.vkGetQueryPoolResults(sDevice, pool, 0, 7, sizeof(at), at, sizeof(at[0]), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS ||
        at[5] < at[0])
    {
        return;
    }
    static double sSum[6];
    static int sShots;
    // Turn 1130: what the gather's stage holds under PATH TRACING. Stamps a plain shot never writes: "not ready" then.
    static double sTraceSum[4];
    unsigned long long inside[3] = {};
    if (sVk.vkGetQueryPoolResults(sDevice, pool, 8, 3, sizeof(inside), inside, sizeof(inside[0]), VK_QUERY_RESULT_64_BIT) ==
            VK_SUCCESS &&
        inside[0] >= at[3] && inside[2] >= inside[1] && inside[1] >= inside[0])
    {
        const unsigned long long edge[4] = {at[3], inside[0], inside[1], inside[2]};
        for (int i = 0; i < 3; i++)
        {
            sTraceSum[i] += static_cast<double>(edge[i + 1] - edge[i]) * static_cast<double>(sGpuPeriodNs) * 1e-6;
        }
        sTraceSum[3] += 1.0;
    }
    const int from[6] = {0, 1, 2, 3, 6, 4}, to[6] = {1, 2, 3, 6, 4, 5};
    for (int i = 0; i < 6; i++)
    {
        sSum[i] += static_cast<double>(at[to[i]] - at[from[i]]) * static_cast<double>(sGpuPeriodNs) * 1e-6;
    }
    const char* pEvery = getenv("REG2_3D_PROFFRAMES");
    if (++sShots >= (pEvery && atoi(pEvery) > 0 ? atoi(pEvery) : 120))
    {
        if (sTraceSum[3] > 0.0)
        {
            fprintf(stderr, "[gpuprof] traced, scene %.2f, rays %.2f, smoothing %.2f\n", sTraceSum[0] / sTraceSum[3],
                    sTraceSum[1] / sTraceSum[3], sTraceSum[2] / sTraceSum[3]);
            for (double& value : sTraceSum) { value = 0.0; }
        }
        fprintf(stderr, "[gpuprof] vulkan, shadows %.2f, world and sky %.2f, models %.2f, gather %.2f, post %.2f, copy %.2f\n",
                sSum[0] / sShots, sSum[1] / sShots, sSum[2] / sShots, sSum[3] / sShots, sSum[4] / sShots, sSum[5] / sShots);
        for (double& value : sSum) { value = 0.0; }
        sShots = 0;
    }
}

// Waits until the card has done everything it was given. Safe in the middle of a shot's build: what was uploaded for that
// shot stays (FlushDeferredWait frees it).
void WaitForCard()
{
    if (!sInFlight || !sQueue || !sVk.vkQueueWaitIdle)
    {
        return;
    }
    const auto from = std::chrono::steady_clock::now();
    sVk.vkQueueWaitIdle(sQueue);
    sWaitedMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    sInFlight = sFrameRuns[0] = sFrameRuns[1] = false;
    NoteStageTimes(sGpuPool);
}

// Turn 479: finishes a deferred shot's wait, and frees what it was uploaded from. Between shots only.
void FlushDeferredWait()
{
    const bool pending = sInFlight || sUploadsInFlight;
    WaitForCard();
    if (pending)
    {
        sUploadsInFlight = false;
        ReleaseAfterShotWait();
    }
}

// Turn 1217: waits for the picture of one lane. The other lane's frame may be with the card by then, and what it is
// uploaded from stays until that one is done too.
void WaitForFrame(int lane)
{
    if (!sFrameRuns[lane])
    {
        if (!sFrameRuns[1 - lane]) { FlushDeferredWait(); }
        return;
    }
    const auto from = std::chrono::steady_clock::now();
    if (sVk.vkWaitForFences(sDevice, 1, &sFrameFence[lane], VK_TRUE, ~0ull) != VK_SUCCESS)
    {
        FlushDeferredWait(); // a lost device: the next submit says so
        return;
    }
    sWaitedMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    sFrameRuns[lane] = false;
    NoteStageTimes(sGpuPools[lane]);
    if (!sFrameRuns[1 - lane])
    {
        sInFlight = false;
    }
    if (!sInFlight || !sUploadsInFlight)
    {
        sUploadsInFlight = false;
        ReleaseAfterShotWait();
    }
}

void DestroyModelTextureCache()
{
    if (!sDevice)
    {
        return;
    }
    WaitForCard();
    for (size_t i = 0; i < sModelTextures.size(); i++)
    {
        FreeWorldTextureStaging(&sModelTextures[i].mTexture);
        DestroyWorldTexture(&sModelTextures[i].mTexture);
    }
    sModelTextures.clear();
}

// The cached image of captured texture `index`, created or re-uploaded when the entry's version (or its shape) is
// new; null when the entry has no pixels. *pFresh says the staging buffer was (re)made, so this shot records its
// upload and frees it after the submit.
const WorldTexture* EnsureModelTexture(int index, bool* pFresh, bool* pOk)
{
    *pFresh = false;
    *pOk = true;
    const PortVkModels::TextureView view = PortVkModels::GetTexture(index);
    if (!view.mPixels || view.mWidth <= 0 || view.mHeight <= 0)
    {
        return nullptr;
    }
    if (static_cast<int>(sModelTextures.size()) <= index)
    {
        sModelTextures.resize(static_cast<size_t>(index) + 1);
    }
    ShotModelTexture& entry = sModelTextures[static_cast<size_t>(index)];
    if (entry.mVersion != view.mVersion || entry.mWidth != view.mWidth || entry.mHeight != view.mHeight ||
        entry.mFilter != view.mFilter || !entry.mTexture.mImage || PORT_ENV("REG2_3D_VKNOTEXCACHE"))
    {
        if (entry.mTexture.mImage)
        {
            WaitForCard();
        }
        FreeWorldTextureStaging(&entry.mTexture);
        DestroyWorldTexture(&entry.mTexture);
        entry.mTexture = WorldTexture();
        const bool mipMapped = view.mFilter == PortVkModels::kLinearMips ||
                               view.mFilter == PortVkModels::kSpriteMips ||
                               view.mFilter == PortVkModels::kDetailRepeat;
        if (!CreateWorldTexture(view.mPixels, view.mWidth, view.mHeight, &entry.mTexture, mipMapped))
        {
            Log("model texture failed");
            *pOk = false;
            return nullptr;
        }
        entry.mVersion = view.mVersion;
        entry.mWidth = view.mWidth;
        entry.mHeight = view.mHeight;
        entry.mFilter = view.mFilter;
        *pFresh = true;
    }
    return &entry.mTexture;
}

// Turn 331: the shot cache. Every shot used to create and destroy its whole world-pass object set — on Windows that
// build was 35-42 ms of a 45 ms shot (7 fps). The objects now live in a WorldShotEntry keyed by the shot's
// configuration; a repeated shot only uploads the frame's data, refreshes the per-shot descriptor sets and records.
struct WorldShotEntry
{
    WorldObjects mObjects;
    bool mBuilt = false;
};
std::map<std::string, WorldShotEntry*> sShotEntries;
std::string sShotEpoch;

void DestroyShotEntries()
{
    // Turn 479: a deferred command buffer is about to be destroyed with its entry — wait for it first.
    FlushDeferredWait();
    if (!sDevice)
    {
        sShotEntries.clear();
        sShotEpoch.clear();
        return;
    }
    for (std::map<std::string, WorldShotEntry*>::iterator it = sShotEntries.begin(); it != sShotEntries.end(); ++it)
    {
        delete it->second;
    }
    sShotEntries.clear();
    sShotEpoch.clear();
}

// Every handle a cached shot borrows from another cache (the world tiles and vertex buffer, the AO volumes, the shadow
// maps, the mirror target) plus the tile filter. Any change there invalidates all entries.
std::string ShotEpoch()
{
    char text[256];
    // The frame's size too: the shots draw into pictures of that size, and a new mirror may get the old one's handle.
    int width, height;
    PortPass3D::ScreenSize(&width, &height);
    snprintf(text, sizeof(text), "%u/%d/%d/%dx%d/%llu/%llx/%llx/%llx/%llx/%llx/%u", sWorldCache.mGeneration,
             PortWorld3D::VulkanTileCount(), PortPass3D::TileTextureFilter(), width, height,
             static_cast<unsigned long long>(PortWorld3D::VulkanGeneration()),
             reinterpret_cast<unsigned long long>(sWorldCache.mVertexBuffer),
             reinterpret_cast<unsigned long long>(sShadowCache.mFarView),
             reinterpret_cast<unsigned long long>(sShadowCache.mNearView),
             reinterpret_cast<unsigned long long>(sShadowCache.mLampView),
             reinterpret_cast<unsigned long long>(sReflectView),
             static_cast<unsigned int>(sAoCache.mWholeGeneration));
    return std::string(text);
}

// The host buffers of a cached shot grow instead of being recreated, so the descriptor sets naming them stay valid
// from shot to shot.
bool EnsureBuffer(unsigned int bytes, VkBufferUsageFlags usage, VkBuffer* pBuffer, GpuMemory* pMemory,
                  unsigned int* pCapacity)
{
    if (*pBuffer && *pCapacity >= bytes)
    {
        return true;
    }
    if (*pBuffer)
    {
        sVk.vkDestroyBuffer(sDevice, *pBuffer, nullptr);
        *pBuffer = VK_NULL_HANDLE;
    }
    if (*pMemory)
    {
        FreeMemory(*pMemory);
        *pMemory = VK_NULL_HANDLE;
    }
    *pCapacity = 0;
    // Turn 670: these are the per-shot uniform blocks (the model and caster lists, the shadow slices): the CPU
    // rewrites them every shot, so cached host memory when the device offers it.
    if (!CreateHostBuffer(bytes, usage, pBuffer, pMemory, kHostCached))
    {
        return false;
    }
    *pCapacity = bytes > 0 ? bytes : 16u;
    return true;
}

// The pool the model, sprite and caster descriptor sets are allocated from each shot (the world and shadow tile sets
// keep their own pool from the build). It is reset every shot, so no set is ever freed one by one.
bool EnsureShotPool(WorldObjects& o, int sets)
{
    if (o.mShotPool && o.mShotPoolSets >= sets)
    {
        return true;
    }
    if (o.mShotPool)
    {
        sVk.vkDestroyDescriptorPool(sDevice, o.mShotPool, nullptr);
        o.mShotPool = VK_NULL_HANDLE;
        o.mShotPoolSets = 0;
    }
    const int maxSets = sets < 1024 ? 1024 : sets * 2;
    // What a set of mModelSetLayout holds; the cards' sets (mShadowSetLayout) hold less.
    VkDescriptorPoolSize sizes[3] = {};
    sizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    sizes[0].descriptorCount = static_cast<unsigned int>(3 * maxSets);
    sizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    sizes[1].descriptorCount = static_cast<unsigned int>(11 * maxSets);
    sizes[2].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    sizes[2].descriptorCount = static_cast<unsigned int>(maxSets);
    VkDescriptorPoolCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    info.maxSets = static_cast<unsigned int>(maxSets);
    info.poolSizeCount = 3;
    info.pPoolSizes = sizes;
    if (sVk.vkCreateDescriptorPool(sDevice, &info, nullptr, &o.mShotPool) != VK_SUCCESS)
    {
        Log("shot descriptor pool failed");
        return false;
    }
    o.mShotPoolSets = maxSets;
    return true;
}

// Turn 457: a content hash of the casters the capture holds for one shadow pass (0 the far sun map, 1 the near
// cascade, 2 + slot a lamp tile). The GL path caches its own maps with ShadowCasterHash over the 3D view's
// instances, but the top-down view's shadow draws swap the instance list in and out while they run, so the backend
// keys its cache on what the captured draw lists actually name: each model's transform and state rows of its
// ModelFrame block, the sprite quads and the top-down sprite cards. A moved caster changes the hash, an unchanged
// pass keeps it.
unsigned long long CasterPassHash(int pass, int casterModelCount, int casterSpriteCount, int casterCardCount)
{
    unsigned long long h = 1469598103934665603ULL;
    auto mixWord = [&h](unsigned int v) {
        h ^= v;
        h *= 1099511628211ULL;
    };
    auto mixFloats = [&mixWord](const float* pData, int count) {
        for (int i = 0; i < count; i++)
        {
            unsigned int u = 0;
            memcpy(&u, &pData[i], sizeof(u));
            mixWord(u);
        }
    };
    int counts[3] = {0, 0, 0};
    const std::vector<int>& passDraws = PortVkModels::CasterPassDraws(pass);
    for (size_t n = 0; casterModelCount > 0 && n < passDraws.size(); n++)
    {
        const PortVkModels::Draw* pDraw = PortVkModels::GetCasterDraw(passDraws[n]);
        if (!pDraw)
        {
            continue;
        }
        counts[0]++;
        mixWord(static_cast<unsigned int>(pDraw->mModel));
        mixWord(static_cast<unsigned int>(pDraw->mMesh));
        mixWord(static_cast<unsigned int>(pDraw->mIndexCount));
        // Rows 0..10 of the block: offset, scale, angle, prone, tilt, door, attach, turret, dent, damage. The pose key
        // stands for the bones and the matrices of what is held: a body that aims, strikes or breathes on the spot.
        mixWord(pDraw->mPoseKey);
        mixFloats(&pDraw->mRows[0][0], 11 * 4);
    }
    for (int i = 0; i < casterSpriteCount; i++)
    {
        const PortVkModels::SpriteDraw* pDraw = PortVkModels::GetCasterSpriteDraw(i);
        if (!pDraw || pDraw->mPass != pass)
        {
            continue;
        }
        counts[1]++;
        mixWord(static_cast<unsigned int>(pDraw->mTexture));
        mixFloats(pDraw->mCentre, 3);
        mixFloats(pDraw->mSize, 2);
        mixFloats(&pDraw->mAngle, 1);
        mixFloats(pDraw->mTint, 4);
    }
    for (int i = 0; i < casterCardCount; i++)
    {
        const PortVkModels::CardDraw* pCard = PortVkModels::GetCasterCardDraw(i);
        if (!pCard || pCard->mPass != pass)
        {
            continue;
        }
        counts[2]++;
        mixWord(static_cast<unsigned int>(pCard->mTexture));
        mixFloats(&pCard->mPos[0][0], 12);
    }
    mixWord(static_cast<unsigned int>(counts[0]));
    mixWord(static_cast<unsigned int>(counts[1]));
    mixWord(static_cast<unsigned int>(counts[2]));
    return h;
}

bool WorldShotBody(const WorldParams& params, int width, int height, const char* pPngPath,
                   std::vector<unsigned char>* pPixels, WorldObjects& o, bool reuse);

// REG2_3D_VULKANFRAMEDBG: how long one shot takes and how much of it is the readback the shared-image hand-off
// (docs-3d/VULKAN-3D.md, V5) would remove.
bool WorldShotBody(const WorldParams& params, int width, int height, const char* pPngPath,
                   std::vector<unsigned char>* pPixels, WorldObjects& o, bool reuse)
{
    // The finished picture's size: the target's, or the frame's where the temporal pass brings it there.
    const bool scaled = params.mWithTaa && params.mWithPost && params.mOutWidth > 0 && params.mOutHeight > 0;
    const int outWidth = scaled ? params.mOutWidth : width;
    const int outHeight = scaled ? params.mOutHeight : height;
    const auto shotStart = std::chrono::steady_clock::now();
    // Under REG2_3D_VULKANFRAMEDBG each step of the build logs its running total, so the next cache is picked from
    // numbers.
    // Turn 344: the build steps are timed into accumulators and printed as an average with the shadow-only summary
    // (a log line per step costs milliseconds on Windows when stderr is piped — more than the step itself), and
    // printed per shot only under REG2_3D_VULKANFRAMEDBG.
    const int kBuildSteps = 24;
    struct BuildSteps
    {
        const char* mName[24] = {};
        double mMs[24] = {};
        int mIndex;
        int mShots;
        std::chrono::steady_clock::time_point mLast;
        void Reset()
        {
            mIndex = 0;
            mShots++;
            mLast = std::chrono::steady_clock::now();
        }
    };
    static BuildSteps sSteps;
    if (++sSteps.mShots == 1)
    {
        sSteps.mIndex = 0;
        sSteps.mLast = std::chrono::steady_clock::now();
    }
    auto stamp = [&](const char* pName) {
        const auto now = std::chrono::steady_clock::now();
        if (strcmp(pName, "start") == 0)
        {
            sSteps.mIndex = 0;
            sSteps.mLast = now;
        }
        if (sSteps.mIndex < kBuildSteps)
        {
            sSteps.mName[sSteps.mIndex] = pName;
            sSteps.mMs[sSteps.mIndex] += std::chrono::duration<double, std::milli>(now - sSteps.mLast).count();
            sSteps.mLast = now;
        }
        sSteps.mIndex++;
        if (getenv("REG2_3D_VULKANFRAMEDBG"))
        {
            fprintf(stderr, "[vk3d]   build %-16s %.2f ms\n", pName,
                    std::chrono::duration<double, std::milli>(now - shotStart).count());
        }
    };
    auto resetSteps = [&]() {
        sSteps.mIndex = 0;
        sSteps.mLast = std::chrono::steady_clock::now();
    };
    (void)resetSteps;

    stamp("start");
    const int tileCount = PortWorld3D::VulkanTileCount();
    const int batchCount = PortWorld3D::VulkanBatchCount();
    if (batchCount <= 0)
    {
        Log("no retained world geometry (the Vulkan path is off: REG2_3D_VULKAN=0 or a phone)");
        return false;
    }
    // V2: the captured GL model draws and sprite quads (vk_models.cpp) drawn after the world in the colour pass.
    const int modelDrawCount =
        params.mWithModels ? (params.mReflectionMode ? PortVkModels::ReflectDrawCount() : PortVkModels::DrawCount())
                           : 0;
    const int spriteDrawCount =
        params.mWithModels
            ? (params.mReflectionMode ? PortVkModels::ReflectSpriteDrawCount() : PortVkModels::SpriteDrawCount())
            : 0;
    auto colourDrawAt = [&](int index) {
        return params.mReflectionMode ? PortVkModels::GetReflectDraw(index) : PortVkModels::GetDraw(index);
    };
    auto colourSpriteAt = [&](int index) {
        return params.mReflectionMode ? PortVkModels::GetReflectSpriteDraw(index) : PortVkModels::GetSpriteDraw(index);
    };
    const bool haveModels = modelDrawCount > 0;
    const bool haveSprites = spriteDrawCount > 0;
    // V3: the model and sprite draws captured from the GL depth passes (the shadow maps' casters).
    const int casterModelCount = params.mWithModels ? PortVkModels::CasterDrawCount() : 0;
    const int casterSpriteCount = params.mWithModels ? PortVkModels::CasterSpriteDrawCount() : 0;
    // Turn 345: the top-down view's sprite cards (tdsprites.cpp), recorded as quads.
    const int casterCardCount = params.mWithModels ? PortVkModels::CasterCardDrawCount() : 0;

    // Textures: every tile the level uses, the water specular map, and a 1x1 dummy standing in for every sampler the
    // V1 pass does not read (the shadow maps and the reflection) and for a flat-colour draw. V5: they (and the world
    // vertex buffer below) are the same in every shot of a bake and live in the shot cache; the shot borrows them.
    // Turn 331: WorldShot brings these caches up to date before the shot cache epoch check, so this shot only borrows
    // their handles (a second Ensure call would clear mFreshTiles and the tiles would never be uploaded).
    o.mTiles = sWorldCache.mTiles;
    o.mTileNormals = sWorldCache.mTileNormals;
    o.mTileSpecs = sWorldCache.mTileSpecs;
    o.mFlatNormal = sWorldCache.mFlatNormal;
    o.mFlatSpec = sWorldCache.mFlatSpec;
    o.mDummy = sWorldCache.mDummy;
    o.mWaterSpec = sWorldCache.mWaterSpec;
    o.mWorldCacheBorrowed = true;
    const bool freshTiles = sWorldCache.mFreshTiles;
    stamp("borrow");
    if (!reuse && (!CreateTileSampler(PortPass3D::TileTextureFilter(), &o.mTileSampler) ||
                   !CreateTileSampler(PortPass3D::TileTextureFilter(), &o.mBumpSampler, true) ||
                   !CreateWorldSampler(VK_FILTER_LINEAR, &o.mWaterSampler)))
    {
        Log("world sampler failed");
        return false;
    }

    // V3: the shadow maps. Whether each exists and how big it is comes from the frame rows the GL path samples by
    // (rows 10/14/18 carry 1/size, zero when the map is off), so NOSHADOWMAPS or a disabled sun leaves it unbuilt.
    const bool wantFar = params.mFrame[10][3] > 0.0f;
    const bool wantNear = params.mFrame[14][0] > 0.0f;
    const bool wantLamp = params.mFrame[18][3] > 0.0f;
    // Turn 343: a shadow-only shot can ask for one map at a time (see WorldParams::mShadowMask).
    const int shadowMask = params.mShadowOnly ? params.mShadowMask : 0;
    const bool renderFar = shadowMask == 0 || (shadowMask & 1) != 0;
    const bool renderNear = shadowMask == 0 || (shadowMask & 2) != 0;
    const bool renderLamp = shadowMask == 0 || (shadowMask & 4) != 0;
    const int farSize = wantFar ? static_cast<int>(1.0f / params.mFrame[10][3] + 0.5f) : 0;
    const int nearSize = wantNear ? static_cast<int>(1.0f / params.mFrame[14][0] + 0.5f) : 0;
    const int lampSize = wantLamp ? static_cast<int>(1.0f / params.mFrame[18][3] + 0.5f) : 0;
    stamp("sizes");
    // The lamp shadow slots: the same nine arrays of sixteen 16-byte rows BuildLampSlotTable fills (index, pos,
    // shadowPos, right, up, fwd, tan, nearFar, and the cull reach the shader block does not declare); a slot with
    // index >= 0 is one the GL path draws this frame.
    struct ShadowLampSlot
    {
        float mPos[3];
        float mShadowPos[3];
        float mRight[3];
        float mUp[3];
        float mFwd[3];
        float mTan;
        float mNear;
        float mFar;
        float mReach;
    };
    ShadowLampSlot lampSlots[16] = {};
    bool lampSlotActive[16] = {};
    int activeLampSlots = 0;
    if (wantLamp && params.mLampSlots.size() >= 16u * 9u * 16u)
    {
        const size_t arrayBytes = 16u * 16u;
        const unsigned char* pRaw = &params.mLampSlots[0];
        for (int slot = 0; slot < 16; slot++)
        {
            const size_t row = static_cast<size_t>(slot) * 16u;
            int index = 0;
            memcpy(&index, pRaw + row, sizeof(index));
            if (index < 0)
            {
                continue;
            }
            float values[3] = {};
            // Array 1 is the light's own position (the depth pass's cull centre, as in the GL lamp pass); the
            // projection reads the shadow position (array 2), the basis (arrays 3..5), tan (6) and near/far (7); the
            // cull reach is array 8 (turn 332).
            memcpy(values, pRaw + 1u * arrayBytes + row, sizeof(values));
            memcpy(lampSlots[slot].mPos, values, sizeof(values));
            memcpy(values, pRaw + 2u * arrayBytes + row, sizeof(values));
            memcpy(lampSlots[slot].mShadowPos, values, sizeof(values));
            memcpy(values, pRaw + 3u * arrayBytes + row, sizeof(values));
            memcpy(lampSlots[slot].mRight, values, sizeof(values));
            memcpy(values, pRaw + 4u * arrayBytes + row, sizeof(values));
            memcpy(lampSlots[slot].mUp, values, sizeof(values));
            memcpy(values, pRaw + 5u * arrayBytes + row, sizeof(values));
            memcpy(lampSlots[slot].mFwd, values, sizeof(values));
            memcpy(&lampSlots[slot].mTan, pRaw + 6u * arrayBytes + row, sizeof(float));
            memcpy(&lampSlots[slot].mNear, pRaw + 7u * arrayBytes + row, sizeof(float));
            memcpy(&lampSlots[slot].mFar, pRaw + 7u * arrayBytes + row + 4u, sizeof(float));
            memcpy(&lampSlots[slot].mReach, pRaw + 8u * arrayBytes + row, sizeof(float));
            lampSlotActive[slot] = true;
            activeLampSlots++;
        }
    }
    stamp("lampparse");
    const bool haveLampAtlas = wantLamp && activeLampSlots > 0;
    // V5 part 2: the shadow maps, their render pass, framebuffers and sampler are allocated once per size triple and
    // borrowed from the shadow cache (WorldShot has already called EnsureShadowMaps); the passes below render into
    // them again each shot.
    o.mFarImage = sShadowCache.mFarImage;
    o.mFarMemory = sShadowCache.mFarMemory;
    o.mFarView = sShadowCache.mFarView;
    o.mNearImage = sShadowCache.mNearImage;
    o.mNearMemory = sShadowCache.mNearMemory;
    o.mNearView = sShadowCache.mNearView;
    o.mLampShadowImage = sShadowCache.mLampImage;
    o.mLampShadowMemory = sShadowCache.mLampMemory;
    o.mLampShadowView = sShadowCache.mLampView;
    o.mFarFramebuffer = sShadowCache.mFarFramebuffer;
    o.mNearFramebuffer = sShadowCache.mNearFramebuffer;
    o.mLampShadowFramebuffer = sShadowCache.mLampFramebuffer;
    o.mShadowRenderPass = sShadowCache.mRenderPass;
    o.mShadowSampler = sShadowCache.mSampler;
    o.mShadowCacheBorrowed = true;

    // One slice of the shadow pass's frame block per pass: the far sun map, the near sun map and one per active lamp
    // slot. The slice carries the same 23 rows as the colour pass with the drawn light's projection in rows 9..13
    // (sun) or 15..19 (lamp); a 512-byte stride keeps every dynamic offset aligned.
    const unsigned int kShadowSlice = 512;
    std::vector<unsigned char> shadowSlices;
    int farSlice = -1;
    int nearSlice = -1;
    int lampSlice[16];
    for (int slot = 0; slot < 16; slot++)
    {
        lampSlice[slot] = -1;
    }
    int shadowPassCount = 0;
    if (wantFar && renderFar)
    {
        farSlice = shadowPassCount++;
    }
    if (wantNear && renderNear)
    {
        nearSlice = shadowPassCount++;
    }
    if (haveLampAtlas && renderLamp)
    {
        for (int slot = 0; slot < 16; slot++)
        {
            if (lampSlotActive[slot])
            {
                lampSlice[slot] = shadowPassCount++;
            }
        }
    }
    if (PerShotLog())
    {
        fprintf(stderr, "[vk3d] world shadows: far %d, near %d, lamp %d (%d active slots), %d passes\n", farSize,
                nearSize, lampSize, activeLampSlots, shadowPassCount);
    }
    // Room for every pass at once: the tile sets, written with the cached shot, keep naming this buffer.
    if (!EnsureBuffer(18u * kShadowSlice, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &o.mShadowFrameBuffer,
                      &o.mShadowFrameMemory, &o.mShadowFrameCapacity))
    {
        Log("shadow frame buffer failed");
        return false;
    }
    if (shadowPassCount > 0)
    {
        const size_t sliceBytes = sizeof(params.mFrame);
        shadowSlices.assign(static_cast<size_t>(shadowPassCount) * kShadowSlice, 0);
        auto putRows = [&](int slice, const float pRows[PortPass3D::kWorldFrameRows][4]) {
            memcpy(&shadowSlices[static_cast<size_t>(slice) * kShadowSlice], pRows, sliceBytes);
        };
        if (farSlice >= 0)
        {
            float rows[PortPass3D::kWorldFrameRows][4];
            memcpy(rows, params.mFrame, sizeof(rows));
            for (int i = 0; i < 3; i++)
            {
                memcpy(rows[9 + i], rows[28 + i], sizeof(float) * 3);
            }
            putRows(farSlice, rows);
        }
        if (nearSlice >= 0)
        {
            float rows[PortPass3D::kWorldFrameRows][4];
            memcpy(rows, params.mFrame, sizeof(rows));
            rows[9][3] = rows[12][3];
            rows[13][0] = rows[13][2];
            rows[13][1] = rows[13][3];
            putRows(nearSlice, rows);
            if (getenv("REG2_3D_VKSHADOWDBG"))
            {
                fprintf(stderr,
                        "[vk3d] near slice %d: centre %.2f %.2f %.2f extent %.1f depth %.1f..%.1f (far centre %.2f "
                        "%.2f %.2f extent %.1f)\n", nearSlice, rows[12][0], rows[12][1], rows[12][2], rows[9][3],
                        rows[13][0], rows[13][1], params.mFrame[12][0], params.mFrame[12][1], params.mFrame[12][2],
                        params.mFrame[9][3]);
            }
        }
        if (haveLampAtlas)
        {
            for (int slot = 0; slot < 16; slot++)
            {
                if (lampSlice[slot] < 0)
                {
                    continue;
                }
                float rows[PortPass3D::kWorldFrameRows][4];
                memcpy(rows, params.mFrame, sizeof(rows));
                for (int c = 0; c < 3; c++)
                {
                    rows[15][c] = lampSlots[slot].mShadowPos[c];
                    rows[16][c] = lampSlots[slot].mRight[c];
                    rows[17][c] = lampSlots[slot].mUp[c];
                    rows[18][c] = lampSlots[slot].mFwd[c];
                }
                rows[15][3] = 1.0f;
                rows[16][3] = 0.0f;
                rows[17][3] = 0.0f;
                rows[19][0] = lampSlots[slot].mNear;
                rows[19][1] = lampSlots[slot].mFar;
                rows[19][2] = lampSlots[slot].mTan;
                rows[19][3] = 0.0f;
                putRows(lampSlice[slot], rows);
            }
        }
        stamp("slicefill");
        const unsigned int shadowFrameBytes = static_cast<unsigned int>(shadowSlices.size());
        if (!UploadBuffer(o.mShadowFrameBuffer, o.mShadowFrameMemory, &shadowSlices[0], shadowFrameBytes))
        {
            Log("shadow frame buffer failed");
            return false;
        }
    }

    stamp("sliceupload");
    // Turn 457: per-map keys instead of turn 317's one per-frame key. The far map depends only on its projection (rows
    // 9..13 of its slice: the sun's basis, extent, depth and the snapped box centre), the world and the sizes —
    // moving casters inside it are refreshed when the box steps, exactly as the GL path's far map does. The near
    // cascade and each lamp tile also key on the casters the capture holds for their pass (CasterPassHash), so a
    // quiet frame does not redraw them either. A shadow-only shot (the 2D view's maps) keys its far map on the
    // captured top-down casters too: its caller asks for the map exactly when those moved.
    // REG2_3D_VKSHADOWEACH=1 redraws everything every shot; REG2_3D_VKSHADOWNOCACHE=1 redraws everything every frame
    // (turn 317's behaviour) — the A/B switches.
    const bool shadowCaching = getenv("REG2_3D_VKSHADOWEACH") == nullptr && getenv("REG2_3D_VKSHADOWNOCACHE") == nullptr;
    auto mixKey = [](unsigned long long& h, unsigned int v) {
        h ^= v;
        h *= 1099511628211ULL;
    };
    auto hashRows = [&mixKey](unsigned long long& h, const float* pRows, int firstRow, int rowCount) {
        for (int i = 0; i < rowCount * 4; i++)
        {
            unsigned int u = 0;
            memcpy(&u, pRows + firstRow * 4 + i, sizeof(u));
            mixKey(h, u);
        }
    };
    unsigned long long baseKey = 1469598103934665603ULL;
    mixKey(baseKey, static_cast<unsigned int>(farSize));
    mixKey(baseKey, static_cast<unsigned int>(nearSize));
    mixKey(baseKey, static_cast<unsigned int>(lampSize));
    mixKey(baseKey, PortWorld3D::ShadowVersion());
    auto sliceRows = [&](int slice) {
        return reinterpret_cast<const float*>(&shadowSlices[static_cast<size_t>(slice) * kShadowSlice]);
    };
    // Turn 1083: the far map is drawn and sampled with a basis of its own (rows 28..30), which PortPass3D::StepFarLight moves
    // on twice a second (turns 476 and 912: moving it every frame redrew the whole map every frame), so it is hashed exactly.
    unsigned long long farKey = 0, nearKey = 0;
    unsigned long long lampKey[16] = {};
    // Turn 1027: what the level alone casts: the keys without the casters, with what recordShadowDraws picks its
    // batches by. A level map outlives many frames, so what a redraw every frame used to hide has to be in here.
    unsigned long long levelKey = baseKey;
    mixKey(levelKey, static_cast<unsigned int>(batchCount));
    mixKey(levelKey, static_cast<unsigned int>(tileCount));
    mixKey(levelKey, PortPass3D::TopDownFrame() ? 1u : 0u);
    unsigned long long nearLevelKey = 0;
    unsigned long long lampLevelKey[16] = {};
    // REG2_3D_VKLEVELSHADOW: 1 the near cascade, 2 the lamps, 3 both (the default), 0 neither (the A/B switch); 4 more
    // copies the whole near map every time (to look for a shadow left behind by NearCasterTiles).
    const char* pLevelShadow = getenv("REG2_3D_VKLEVELSHADOW");
    const int levelShadow = pLevelShadow && *pLevelShadow ? atoi(pLevelShadow) : 3;
    if (farSlice >= 0)
    {
        farKey = baseKey;
        const float* pFarRows = sliceRows(farSlice);
        // The tails of rows 9 and 10 (the far extent, the texel size), the box centre, the near extent, the depths.
        // Not row 11's: it holds the sky's colour, which at dawn and dusk redrew the map every frame.
        for (int row = 9; row <= 10; row++)
        {
            unsigned int u = 0;
            memcpy(&u, pFarRows + row * 4 + 3, sizeof(u));
            mixKey(farKey, u);
        }
        hashRows(farKey, pFarRows, 12, 2);
        hashRows(farKey, pFarRows, 28, 3);
        if (params.mShadowOnly)
        {
            farKey ^= CasterPassHash(0, casterModelCount, casterSpriteCount, casterCardCount);
            farKey *= 1099511628211ULL;
        }
    }
    if (nearSlice >= 0)
    {
        nearKey = levelKey;
        const float* pNearRows = sliceRows(nearSlice);
        hashRows(nearKey, pNearRows, 9, 2);
        for (int c = 0; c < 3; c++) // row 11's w is the sky's colour
        {
            unsigned int u = 0;
            memcpy(&u, pNearRows + 11 * 4 + c, sizeof(u));
            mixKey(nearKey, u);
        }
        hashRows(nearKey, pNearRows, 12, 2);
        nearLevelKey = nearKey;
        nearKey ^= CasterPassHash(1, casterModelCount, casterSpriteCount, casterCardCount);
        nearKey *= 1099511628211ULL;
    }
    for (int slot = 0; slot < 16; slot++)
    {
        if (lampSlice[slot] < 0)
        {
            continue;
        }
        lampKey[slot] = levelKey;
        hashRows(lampKey[slot], sliceRows(lampSlice[slot]), 15, 5);
        lampLevelKey[slot] = lampKey[slot];
        lampKey[slot] ^= CasterPassHash(2 + slot, casterModelCount, casterSpriteCount, casterCardCount);
        lampKey[slot] *= 1099511628211ULL;
    }
    const bool drawFar = farSlice >= 0 && o.mFarFramebuffer &&
                         !(shadowCaching && sShadowCache.mFarFresh && sShadowCache.mFarKey == farKey);
    const bool drawNear = nearSlice >= 0 && o.mNearFramebuffer &&
                          !(shadowCaching && sShadowCache.mNearFresh && sShadowCache.mNearKey == nearKey);
    // Turn 734: the frame's lamp walk may have left slots out — in Vulkan-only mode the 3D view's lamp loop walks
    // only the tiles that are due (a third of those whose casters moved, every one whose light moved; frame3d's
    // LampTileRedrawPeriod), because the walk is the capture the lamp passes draw their casters from. A slot not
    // walked this frame has no captured casters, so its key cannot be compared: it simply keeps its tile.
    const unsigned int lampCaptureMask = params.mLampCaptureMasked ? params.mLampCaptureMask : 0xFFFFu;
    bool drawLamp[16] = {};
    bool anyLamp = false;
    for (int slot = 0; slot < 16; slot++)
    {
        if (lampSlice[slot] < 0)
        {
            continue;
        }
        drawLamp[slot] = o.mLampShadowFramebuffer != VK_NULL_HANDLE && ((lampCaptureMask >> slot) & 1u) != 0 &&
                         !(shadowCaching && sShadowCache.mLampFresh[slot] && sShadowCache.mLampKey[slot] == lampKey[slot]);
        anyLamp = anyLamp || drawLamp[slot];
    }
    const bool anyShadow = drawFar || drawNear || anyLamp;
    const bool shadowReuse = !anyShadow;

    stamp("slices");
    // Colour and depth targets, the same size as the GL 3D target the frame hands this shot. Attachment 1 is the
    // scene depth as a colour sample (R32_SFLOAT, turn 339) and the D32 depth buffer is attachment 2. The reflection
    // shot draws into the persistent mirror image the colour pass samples at binding 6.
    const VkFormat colourFormat =
        params.mHdr && !params.mReflectionMode ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R8G8B8A8_UNORM;
    if (!reuse)
    {
        if (params.mReflectionMode)
        {
            if (!EnsureReflectTarget(width, height))
            {
                return false;
            }
            o.mColour = sReflectImage;
            o.mColourView = sReflectView;
            o.mColourExternal = true;
        }
        else if (!CreateImage(static_cast<unsigned int>(width), static_cast<unsigned int>(height),
                          colourFormat,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                              (params.mWithPost ? VK_IMAGE_USAGE_SAMPLED_BIT : 0u) |
                              (o.mTraced ? VK_IMAGE_USAGE_STORAGE_BIT : 0u),
                              VK_IMAGE_ASPECT_COLOR_BIT, &o.mColour, &o.mColourMemory, &o.mColourView))
        {
            Log("world targets failed");
            return false;
        }
        if (!CreateImage(static_cast<unsigned int>(width), static_cast<unsigned int>(height), VK_FORMAT_D32_SFLOAT,
                         VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                         VK_IMAGE_ASPECT_DEPTH_BIT, &o.mDepth, &o.mDepthMemory, &o.mDepthView))
        {
            Log("world targets failed");
            return false;
        }
        // Turn 593: the soft-particle copy of that depth, from the previous shot (binding 14 of the sprite sets).
        if (!CreateImage(static_cast<unsigned int>(width), static_cast<unsigned int>(height), VK_FORMAT_D32_SFLOAT,
                         VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT,
                         &o.mPrevDepth, &o.mPrevDepthMemory, &o.mPrevDepthView))
        {
            Log("world soft depth target failed");
            return false;
        }
        if (!CreateImage(static_cast<unsigned int>(width), static_cast<unsigned int>(height), VK_FORMAT_R32_SFLOAT,
                         VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_IMAGE_ASPECT_COLOR_BIT, &o.mSceneDepth, &o.mSceneDepthMemory, &o.mSceneDepthView))
        {
            Log("world scene depth target failed");
            return false;
        }
#if defined(REG2_VK_RAYS)
        if (o.mTraced)
        {
            o.mpTrace = new TracePass();
            if (!o.mpTrace->Create(width, height))
            {
                Log("path tracing: its pictures or programs failed");
                return false;
            }
        }
#endif

        VkAttachmentDescription attachments[5] = {};
        attachments[0].format = colourFormat;
        attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[0].finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        attachments[1].format = VK_FORMAT_R32_SFLOAT;
        attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[1].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        attachments[2].format = VK_FORMAT_D32_SFLOAT;
        attachments[2].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[2].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        // Turn 593: the depth is kept so the soft-particle copy can read it after the pass (store + transfer src).
        attachments[2].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[2].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[2].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[2].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[2].finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        for (int i = 3; i < 5; i++)
        {
            attachments[i] = attachments[1];
            attachments[i].format = i == 3 ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R16G16B16A16_SFLOAT;
        }
        VkAttachmentReference colourRefs[4] = {};
        for (uint32_t i = 2; i < 4; i++)
        {
            colourRefs[i] = {i + 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        }
        colourRefs[0].attachment = 0;
        colourRefs[0].layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colourRefs[1].attachment = 1;
        colourRefs[1].layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        VkAttachmentReference depthRef = {};
        depthRef.attachment = 2;
        depthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkSubpassDescription subpass = {};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = o.mTraced ? 4 : 2;
        subpass.pColorAttachments = colourRefs;
        subpass.pDepthStencilAttachment = &depthRef;
        VkSubpassDependency dependencies[2] = {};
        dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        dependencies[0].dstSubpass = 0;
        // What the second pass below needs: the two must have the same dependencies to share the framebuffer.
        dependencies[0].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                       VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT |
                                       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        dependencies[0].srcAccessMask =
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                       VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                       VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependencies[0].dstAccessMask =
            VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dependencies[1].srcSubpass = 0;
        dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        dependencies[1].srcStageMask =
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependencies[1].srcAccessMask =
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dependencies[1].dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        dependencies[1].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        VkRenderPassCreateInfo passInfo = {};
        passInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        passInfo.attachmentCount = o.mTraced ? 5 : 3;
        passInfo.pAttachments = attachments;
        passInfo.subpassCount = 1;
        passInfo.pSubpasses = &subpass;
        passInfo.dependencyCount = 2;
        passInfo.pDependencies = dependencies;
        if (sVk.vkCreateRenderPass(sDevice, &passInfo, nullptr, &o.mRenderPass) != VK_SUCCESS)
        {
            Log("world render pass failed");
            return false;
        }
        // The same pass a second time, for the sky and all that comes after it: it goes on with the pictures as they are.
        for (uint32_t i = 0; i < passInfo.attachmentCount; i++)
        {
            attachments[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            attachments[i].initialLayout = attachments[i].finalLayout;
        }
        if (!params.mReflectionMode &&
            sVk.vkCreateRenderPass(sDevice, &passInfo, nullptr, &o.mSkyRenderPass) != VK_SUCCESS)
        {
            Log("world sky render pass failed");
            return false;
        }
        VkFramebufferCreateInfo framebufferInfo = {};
        framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        framebufferInfo.renderPass = o.mRenderPass;
        framebufferInfo.attachmentCount = passInfo.attachmentCount;
        VkImageView views[5] = {o.mColourView, o.mSceneDepthView, o.mDepthView};
#if defined(REG2_VK_RAYS)
        if (o.mTraced)
        {
            views[3] = o.mpTrace->mArtView;
            views[4] = o.mpTrace->mNormalView;
        }
#endif
        framebufferInfo.pAttachments = views;
        framebufferInfo.width = static_cast<unsigned int>(width);
        framebufferInfo.height = static_cast<unsigned int>(height);
        framebufferInfo.layers = 1;
        if (sVk.vkCreateFramebuffer(sDevice, &framebufferInfo, nullptr, &o.mFramebuffer) != VK_SUCCESS)
        {
            Log("world framebuffer failed");
            return false;
        }
    }


    stamp("targets");
    // The captured casters need the depth-only render pass (no shadow maps, nothing to cast into).
    const bool haveCasterModels = casterModelCount > 0 && o.mShadowRenderPass != VK_NULL_HANDLE;
    const bool haveCasterSprites = casterSpriteCount > 0 && o.mShadowRenderPass != VK_NULL_HANDLE;

    // Descriptor set layout: set 0 = frame UBO, six samplers, the two light tables (world_frame.glsl, world.frag.glsl)
    // and (turn 292) the two ambient occlusion volumes at 9 and 10.
    if (!reuse)
    {
        VkDescriptorSetLayoutBinding bindings[13] = {};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        for (int i = 1; i <= 6; i++)
        {
            bindings[i].binding = static_cast<unsigned int>(i);
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        bindings[7].binding = 7;
        bindings[7].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[7].descriptorCount = 1;
        bindings[7].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[8].binding = 8;
        bindings[8].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[8].descriptorCount = 1;
        bindings[8].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        for (int i = 9; i <= 12; i++)
        {
            bindings[i].binding = static_cast<unsigned int>(i);
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        VkDescriptorSetLayoutCreateInfo setLayoutInfo = {};
        setLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        setLayoutInfo.bindingCount = 13;
        setLayoutInfo.pBindings = bindings;
        if (sVk.vkCreateDescriptorSetLayout(sDevice, &setLayoutInfo, nullptr, &o.mSetLayout) != VK_SUCCESS)
        {
            Log("world descriptor set layout failed");
            return false;
        }
        // The shadow pass uses the same bindings, except the frame block is a dynamic uniform buffer so one buffer holds
        // a slice per pass and the dynamic offset picks the drawn light's projection.
        VkDescriptorSetLayoutBinding shadowBindings[13];
        memcpy(shadowBindings, bindings, sizeof(shadowBindings));
        shadowBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        VkDescriptorSetLayoutCreateInfo shadowSetLayoutInfo = setLayoutInfo;
        shadowSetLayoutInfo.pBindings = shadowBindings;
        if (sVk.vkCreateDescriptorSetLayout(sDevice, &shadowSetLayoutInfo, nullptr, &o.mShadowSetLayout) != VK_SUCCESS)
        {
            Log("shadow descriptor set layout failed");
            return false;
        }
        VkPushConstantRange worldRange = {};
        worldRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        worldRange.offset = 0;
        worldRange.size = sizeof(WorldPush);
        VkPipelineLayoutCreateInfo layoutInfo = {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        if (!o.mClouds.Create(width, height, PortPass3D::CloudScale(), o.mSceneDepthView))
        {
            return false;
        }
        // Set 1 is the clouds' in every program that lights a surface.
        const VkDescriptorSetLayout worldSets[2] = {o.mSetLayout, o.mClouds.mReadLayout};
        layoutInfo.setLayoutCount = 2;
        layoutInfo.pSetLayouts = worldSets;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &worldRange;
        if (sVk.vkCreatePipelineLayout(sDevice, &layoutInfo, nullptr, &o.mWorldLayout) != VK_SUCCESS)
        {
            Log("world pipeline layout failed");
            return false;
        }
        VkPipelineLayoutCreateInfo shadowLayoutInfo = layoutInfo;
        const VkDescriptorSetLayout shadowSets[2] = {o.mShadowSetLayout, o.mClouds.mReadLayout};
        shadowLayoutInfo.pSetLayouts = shadowSets;
        if (sVk.vkCreatePipelineLayout(sDevice, &shadowLayoutInfo, nullptr, &o.mShadowLayout) != VK_SUCCESS)
        {
            Log("shadow pipeline layout failed");
            return false;
        }
        if (params.mWithModels)
        {
            // V2 model set (shared by the sprite program): 0 WorldFrame, 1 sheet/plan, 2..4 the shadow maps, 5 water spec, 6 reflection, 7 DynLights,
            // 8 LampSlots, 9 rim, 10 end, 11 class map, 12 detail, 13 ModelFrame (dynamic, per draw), 15 ModelBones
            // (dynamic, per pose — turn 717; 14 is the sprite sets' soft-particle depth).
            VkDescriptorSetLayoutBinding modelBindings[16] = {};
            modelBindings[0].binding = 0;
            modelBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            modelBindings[0].descriptorCount = 1;
            modelBindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            // Turn 593: binding 14 is the soft particles' previous-depth copy (sprite sets only).
            static const int sSamplerBindings[11] = {1, 2, 3, 4, 5, 6, 9, 10, 11, 12, 14};
            for (int i = 0; i < 11; i++)
            {
                modelBindings[sSamplerBindings[i]].binding = static_cast<unsigned int>(sSamplerBindings[i]);
                modelBindings[sSamplerBindings[i]].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                modelBindings[sSamplerBindings[i]].descriptorCount = 1;
                modelBindings[sSamplerBindings[i]].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            for (int b = 0; b < 2; b++)
            {
                const int binding = 7 + b;
                modelBindings[binding].binding = static_cast<unsigned int>(binding);
                modelBindings[binding].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                modelBindings[binding].descriptorCount = 1;
                modelBindings[binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            modelBindings[13].binding = 13;
            modelBindings[13].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            modelBindings[13].descriptorCount = 1;
            modelBindings[13].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            modelBindings[15].binding = 15;
            modelBindings[15].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            modelBindings[15].descriptorCount = 1;
            modelBindings[15].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
            VkDescriptorSetLayoutCreateInfo modelSetInfo = {};
            modelSetInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
            modelSetInfo.bindingCount = 16;
            modelSetInfo.pBindings = modelBindings;
            if (sVk.vkCreateDescriptorSetLayout(sDevice, &modelSetInfo, nullptr, &o.mModelSetLayout) != VK_SUCCESS)
            {
                Log("model descriptor set layout failed");
                return false;
            }
            VkPipelineLayoutCreateInfo modelLayoutInfo = {};
            modelLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            const VkDescriptorSetLayout modelSetLayouts[2] = {o.mModelSetLayout, o.mClouds.mReadLayout};
            modelLayoutInfo.setLayoutCount = 2;
            modelLayoutInfo.pSetLayouts = modelSetLayouts;
            if (sVk.vkCreatePipelineLayout(sDevice, &modelLayoutInfo, nullptr, &o.mModelLayout) != VK_SUCCESS)
            {
                Log("model pipeline layout failed");
                return false;
            }
        }
        VkPushConstantRange skyRange = {};
        skyRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        skyRange.offset = 0;
        skyRange.size = sizeof(SkyPush);
        VkPipelineLayoutCreateInfo skyLayoutInfo = {};
        skyLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        skyLayoutInfo.pushConstantRangeCount = 1;
        skyLayoutInfo.pPushConstantRanges = &skyRange;
        skyLayoutInfo.setLayoutCount = 1;
        skyLayoutInfo.pSetLayouts = &o.mClouds.mReadLayout;
        if (sVk.vkCreatePipelineLayout(sDevice, &skyLayoutInfo, nullptr, &o.mSkyLayout) != VK_SUCCESS)
        {
            Log("sky pipeline layout failed");
            return false;
        }
    }

    if (!reuse)
    {
        o.mVert = ShaderModule("world.vert", kWorldVertSpv);
        o.mFrag = o.mTraced ? ShaderModule("world_path.frag", kWorldPathFragSpv) : ShaderModule("world.frag", kWorldFragSpv);
        o.mSkyVert = ShaderModule("sky.vert", kSkyVertSpv);
        o.mSkyFrag = ShaderModule("sky_front.frag", kSkyFrontFragSpv);
        if (!o.mVert || !o.mFrag || !o.mSkyVert || !o.mSkyFrag)
        {
            Log("world shader module failed");
            return false;
        }
        const unsigned int targets = o.mTraced ? 4u : 2u;
        o.mWorldOpaque = BuildWorldPipeline(o.mRenderPass, o.mWorldLayout, o.mVert, o.mFrag, false, targets);
        o.mWorldCutOut = BuildWorldPipeline(o.mRenderPass, o.mWorldLayout, o.mVert, o.mFrag, true, targets);
        o.mSkyPipeline = BuildWorldSkyPipeline(o.mRenderPass, o.mSkyLayout, o.mSkyVert, o.mSkyFrag, targets);
        o.mWorldDepth = BuildWorldPipeline(o.mRenderPass, o.mWorldLayout, o.mVert, VK_NULL_HANDLE, false, targets, false,
                                           kDepthOnly);
        o.mWorldLit = BuildWorldPipeline(o.mRenderPass, o.mWorldLayout, o.mVert, o.mFrag, false, targets, false,
                                         kDepthThere);
        if (!o.mWorldOpaque || !o.mWorldCutOut || !o.mSkyPipeline || !o.mWorldDepth || !o.mWorldLit)
        {
            Log("world pipeline failed");
            return false;
        }
        // The shadow passes reuse the world shaders with the shadow-pass push flag, depth only: the sun's orthographic
        // projection (no bias, like the GL depth program) and the lamp's perspective one (glPolygonOffset(2, 2) in GL).
        if (o.mShadowRenderPass)
        {
            o.mShadowSunPipeline =
                BuildWorldPipeline(o.mShadowRenderPass, o.mShadowLayout, o.mVert, o.mFrag, false, 0, false);
            o.mShadowLampPipeline =
                BuildWorldPipeline(o.mShadowRenderPass, o.mShadowLayout, o.mVert, o.mFrag, false, 0, true);
            o.mShadowSunSolid = BuildWorldPipeline(o.mShadowRenderPass, o.mShadowLayout, o.mVert, VK_NULL_HANDLE, false, 0,
                                                   false, kDepthOnly);
            o.mShadowLampSolid = BuildWorldPipeline(o.mShadowRenderPass, o.mShadowLayout, o.mVert, VK_NULL_HANDLE, false,
                                                    0, true, kDepthOnly);
            if (!o.mShadowSunPipeline || !o.mShadowLampPipeline || !o.mShadowSunSolid || !o.mShadowLampSolid)
            {
                Log("shadow pipeline failed");
                return false;
            }
        }
    }

    stamp("world pipelines");
    // V4: the post pass. Its inputs are the colour image the world pass wrote and the depth image; its target is a
    // second colour image that is then read back (the `vkpost` command).
    if (params.mWithPost)
    {
        if (!reuse)
        {
            if (!CreateImage(static_cast<unsigned int>(outWidth), static_cast<unsigned int>(outHeight), VK_FORMAT_R8G8B8A8_UNORM,
                             VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                 (params.mEye > 0 ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0u), // EyeBlur
                             VK_IMAGE_ASPECT_COLOR_BIT, &o.mPostColour, &o.mPostMemory, &o.mPostView))
            {
                Log("post target failed");
                return false;
            }
            VkAttachmentDescription postAttachment = {};
            postAttachment.format = VK_FORMAT_R8G8B8A8_UNORM;
            postAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
            postAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            postAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            postAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            postAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            postAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            postAttachment.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            VkAttachmentReference postRef = {};
            postRef.attachment = 0;
            postRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            VkSubpassDescription postSubpass = {};
            postSubpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
            postSubpass.colorAttachmentCount = 1;
            postSubpass.pColorAttachments = &postRef;
            VkSubpassDependency postDependencies[2] = {};
            postDependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
            postDependencies[0].dstSubpass = 0;
            postDependencies[0].srcStageMask = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            postDependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            postDependencies[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            postDependencies[1].srcSubpass = 0;
            postDependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
            postDependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            postDependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            postDependencies[1].dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
            postDependencies[1].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            VkRenderPassCreateInfo postPassInfo = {};
            postPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
            postPassInfo.attachmentCount = 1;
            postPassInfo.pAttachments = &postAttachment;
            postPassInfo.subpassCount = 1;
            postPassInfo.pSubpasses = &postSubpass;
            postPassInfo.dependencyCount = 2;
            postPassInfo.pDependencies = postDependencies;
            if (sVk.vkCreateRenderPass(sDevice, &postPassInfo, nullptr, &o.mPostRenderPass) != VK_SUCCESS)
            {
                Log("post render pass failed");
                return false;
            }
            VkFramebufferCreateInfo postFramebufferInfo = {};
            postFramebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            postFramebufferInfo.renderPass = o.mPostRenderPass;
            postFramebufferInfo.attachmentCount = 1;
            postFramebufferInfo.pAttachments = &o.mPostView;
            postFramebufferInfo.width = static_cast<unsigned int>(outWidth);
            postFramebufferInfo.height = static_cast<unsigned int>(outHeight);
            postFramebufferInfo.layers = 1;
            if (sVk.vkCreateFramebuffer(sDevice, &postFramebufferInfo, nullptr, &o.mPostFramebuffer) != VK_SUCCESS)
            {
                Log("post framebuffer failed");
                return false;
            }
            // The colour image is sampled with the GL target's settings (linear, clamp to edge), the depth image nearest.
            VkSamplerCreateInfo samplerInfo = {};
            samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
            samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
            samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            samplerInfo.maxLod = 0.0f;
            samplerInfo.magFilter = VK_FILTER_LINEAR;
            samplerInfo.minFilter = VK_FILTER_LINEAR;
            if (sVk.vkCreateSampler(sDevice, &samplerInfo, nullptr, &o.mPostColourSampler) != VK_SUCCESS)
            {
                Log("post colour sampler failed");
                return false;
            }
            samplerInfo.magFilter = VK_FILTER_NEAREST;
            samplerInfo.minFilter = VK_FILTER_NEAREST;
            if (sVk.vkCreateSampler(sDevice, &samplerInfo, nullptr, &o.mPostDepthSampler) != VK_SUCCESS)
            {
                Log("post depth sampler failed");
                return false;
            }
            VkDescriptorSetLayoutBinding postBindings[6] = {};
            postBindings[0].binding = 0;
            postBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            postBindings[0].descriptorCount = 1;
            postBindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            postBindings[1].binding = 1;
            postBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            postBindings[1].descriptorCount = 1;
            postBindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            postBindings[2].binding = 2;
            postBindings[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            postBindings[2].descriptorCount = 1;
            postBindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            // Turn 1004: 3 and 4 are the light gather's two pictures, written every shot below.
            // Turn 1089: 5 the half-size distances it kept.
            for (uint32_t b = 3; b < 6; b++)
            {
                postBindings[b] = postBindings[1];
                postBindings[b].binding = b;
            }
            VkDescriptorSetLayoutCreateInfo postSetInfo = {};
            postSetInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
            postSetInfo.bindingCount = 6;
            postSetInfo.pBindings = postBindings;
            if (sVk.vkCreateDescriptorSetLayout(sDevice, &postSetInfo, nullptr, &o.mPostSetLayout) != VK_SUCCESS)
            {
                Log("post set layout failed");
                return false;
            }
            VkPipelineLayoutCreateInfo postLayoutInfo = {};
            postLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            postLayoutInfo.setLayoutCount = 1;
            postLayoutInfo.pSetLayouts = &o.mPostSetLayout;
            if (sVk.vkCreatePipelineLayout(sDevice, &postLayoutInfo, nullptr, &o.mPostLayout) != VK_SUCCESS)
            {
                Log("post pipeline layout failed");
                return false;
            }
            o.mPostVert = ShaderModule("post.vert", kPostVertSpv);
            o.mPostFrag = ShaderModule("post.frag", kPostFragSpv);
            if (!o.mPostVert || !o.mPostFrag)
            {
                Log("post shader module failed");
                return false;
            }
            o.mPostPipeline = BuildPostPipeline(o.mPostRenderPass, o.mPostLayout, o.mPostVert, o.mPostFrag);
            if (!o.mPostPipeline)
            {
                Log("post pipeline failed");
                return false;
            }
        }
        if (!o.mLaneBuilt)
        {
            VkDescriptorPoolSize postPoolSizes[3] = {};
            postPoolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            postPoolSizes[0].descriptorCount = 5;
            postPoolSizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            postPoolSizes[1].descriptorCount = 1;
            VkDescriptorPoolCreateInfo postPoolInfo = {};
            postPoolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
            postPoolInfo.maxSets = 1;
            postPoolInfo.poolSizeCount = 2;
            postPoolInfo.pPoolSizes = postPoolSizes;
            if (sVk.vkCreateDescriptorPool(sDevice, &postPoolInfo, nullptr, &o.mPostPool) != VK_SUCCESS)
            {
                Log("post descriptor pool failed");
                return false;
            }
            VkDescriptorSetAllocateInfo postAllocate = {};
            postAllocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            postAllocate.descriptorPool = o.mPostPool;
            postAllocate.descriptorSetCount = 1;
            postAllocate.pSetLayouts = &o.mPostSetLayout;
            if (sVk.vkAllocateDescriptorSets(sDevice, &postAllocate, &o.mPostSet) != VK_SUCCESS)
            {
                Log("post descriptor set failed");
                return false;
            }
            const unsigned int postBytes = static_cast<unsigned int>(sizeof(params.mPost.mRows));
            if (!CreateHostBuffer(postBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &o.mPostParamsBuffer,
                                  &o.mPostParamsMemory) ||
                !UploadBuffer(o.mPostParamsBuffer, o.mPostParamsMemory, params.mPost.mRows, postBytes))
            {
                Log("post params buffer failed");
                return false;
            }
            VkDescriptorImageInfo imageInfo = {o.mPostColourSampler, o.mColourView,
                                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            // Turn 339: binding 1 is the scene depth as a colour sample (mSceneDepthView, R32_SFLOAT); the D32_SFLOAT
            // depth image is never sampled (turn 336: its read came out as noise on AMD's Windows driver).
            // REG2_3D_VKPOSTFLAT=1 still binds the colour image there for the old A/B.
            VkDescriptorImageInfo depthInfo = {o.mPostDepthSampler,
                                               getenv("REG2_3D_VKPOSTFLAT") ? o.mColourView : o.mSceneDepthView,
                                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorBufferInfo postParamsInfo = {o.mPostParamsBuffer, 0, postBytes};
            VkWriteDescriptorSet postWrites[3] = {};
            postWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            postWrites[0].dstSet = o.mPostSet;
            postWrites[0].dstBinding = 0;
            postWrites[0].descriptorCount = 1;
            postWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            postWrites[0].pImageInfo = &imageInfo;
            postWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            postWrites[1].dstSet = o.mPostSet;
            postWrites[1].dstBinding = 1;
            postWrites[1].descriptorCount = 1;
            postWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            postWrites[1].pImageInfo = &depthInfo;
            postWrites[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            postWrites[2].dstSet = o.mPostSet;
            postWrites[2].dstBinding = 2;
            postWrites[2].descriptorCount = 1;
            postWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            postWrites[2].pBufferInfo = &postParamsInfo;
            sVk.vkUpdateDescriptorSets(sDevice, 3, postWrites, 0, nullptr);
        }
        else
        {
            const unsigned int postBytes = static_cast<unsigned int>(sizeof(params.mPost.mRows));
            if (!UploadBuffer(o.mPostParamsBuffer, o.mPostParamsMemory, params.mPost.mRows, postBytes))
            {
                Log("post params upload failed");
                return false;
            }
        }
        // The post pass reads the anti-aliased picture, which is a different one of the two every shot.
        if (params.mWithTaa)
        {
            const bool taa = o.mTaa.Ensure(width, height, outWidth, outHeight);
            sTaaRefused = sTaaRefused || !taa;
            o.mTaa.Turn();
            const VkDescriptorImageInfo picture = {
                o.mPostColourSampler, taa ? o.mTaa.mView[o.mTaa.mNow] : o.mColourView,
                taa ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet write = {};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = o.mPostSet;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo = &picture;
            sVk.vkUpdateDescriptorSets(sDevice, 1, &write, 0, nullptr);
        }
        // Without a gather the post shader does not read the two (uGatherOn is 0), but they have to name something.
        const bool gather = params.mWithGather && o.mGather.Ensure(width, height, o.mClouds.mReadLayout);
        VkDescriptorImageInfo gatherInfo[3];
        VkWriteDescriptorSet gatherWrites[3] = {};
        for (int i = 0; i < 3; i++)
        {
            gatherInfo[i] = {o.mPostDepthSampler, o.mColourView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            if (gather)
            {
                gatherInfo[i].imageView = o.mGather.mView[i == 2 ? 5 : 2 + i];
                gatherInfo[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
            }
            gatherWrites[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            gatherWrites[i].dstSet = o.mPostSet;
            gatherWrites[i].dstBinding = static_cast<uint32_t>(3 + i);
            gatherWrites[i].descriptorCount = 1;
            gatherWrites[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            gatherWrites[i].pImageInfo = &gatherInfo[i];
        }
        sVk.vkUpdateDescriptorSets(sDevice, 3, gatherWrites, 0, nullptr);
        if (params.mWithGather && !gather)
        {
            // The post block was uploaded with the gather on: this device draws without it.
            PostParams plain = params.mPost;
            plain.mRows[24][0] = 0.0f;
            UploadBuffer(o.mPostParamsBuffer, o.mPostParamsMemory, plain.mRows, sizeof(plain.mRows));
        }
    }
    if (!reuse)
    {
        // Whatever the first frame holds: the cached shot serves the later ones too.
        if (params.mWithModels)
        {
            const bool castersToo = o.mShadowRenderPass != VK_NULL_HANDLE;
            if (!CreateModelSampler(0.0f, &o.mModelLinearSampler) ||
                !CreateModelSampler(-0.5f, &o.mModelSpriteSampler) ||
                !CreateModelSampler(0.0f, &o.mModelRepeatSampler, true))
            {
                Log("model sampler failed");
                return false;
            }
            o.mModelVert = ShaderModule("model.vert", kModelVertSpv);
            const unsigned int targets = o.mTraced ? 4u : 2u;
            o.mModelFrag = o.mTraced ? ShaderModule("model_path.frag", kModelPathFragSpv) : ShaderModule("model.frag", kModelFragSpv);
            if (!o.mModelVert || !o.mModelFrag)
            {
                Log("model shader module failed");
                return false;
            }
            o.mModelPipeline = BuildModelPipeline(o.mRenderPass, o.mModelLayout, o.mModelVert, o.mModelFrag, targets);
            if (!o.mModelPipeline)
            {
                Log("model pipeline failed");
                return false;
            }
            if (castersToo)
            {
                // The depth passes: sun casters have no bias (the far and near maps share a pipeline), the lamp's
                // carry the GL path's glPolygonOffset(2, 2).
                o.mCasterModelSunPipeline = BuildModelPipeline(o.mShadowRenderPass, o.mModelLayout, o.mModelVert,
                                                               o.mModelFrag, 0, false);
                o.mCasterModelLampPipeline = BuildModelPipeline(o.mShadowRenderPass, o.mModelLayout, o.mModelVert,
                                                                o.mModelFrag, 0, true);
                o.mCasterModelSunSolid = BuildModelPipeline(o.mShadowRenderPass, o.mModelLayout, o.mModelVert,
                                                            VK_NULL_HANDLE, 0, false);
                o.mCasterModelLampSolid = BuildModelPipeline(o.mShadowRenderPass, o.mModelLayout, o.mModelVert,
                                                             VK_NULL_HANDLE, 0, true);
                if (!o.mCasterModelSunPipeline || !o.mCasterModelLampPipeline || !o.mCasterModelSunSolid ||
                    !o.mCasterModelLampSolid)
                {
                    Log("caster model pipeline failed");
                    return false;
                }
            }
            o.mSpriteVert = ShaderModule("sprite.vert", kSpriteVertSpv);
            o.mSpriteFrag = o.mTraced ? ShaderModule("sprite_path.frag", kSpritePathFragSpv) : ShaderModule("sprite.frag", kSpriteFragSpv);
            if (!o.mSpriteVert || !o.mSpriteFrag)
            {
                Log("sprite shader module failed");
                return false;
            }
            if (castersToo)
            {
                o.mCasterSpritePipeline = BuildSpritePipeline(o.mShadowRenderPass, o.mModelLayout, o.mSpriteVert,
                                                              o.mSpriteFrag, false, true, true, 0);
                if (!o.mCasterSpritePipeline)
                {
                    Log("caster sprite pipeline failed");
                    return false;
                }
            }
            // 0: sprite cards (alpha, depth write + test); 1/2: effect quads alpha with and without the depth test;
            // 3/4: flames and additive effect quads with and without the depth test.
            o.mSpritePipelines[0] = BuildSpritePipeline(o.mRenderPass, o.mModelLayout, o.mSpriteVert, o.mSpriteFrag,
                                                        false, true, true, targets);
            o.mSpritePipelines[1] = BuildSpritePipeline(o.mRenderPass, o.mModelLayout, o.mSpriteVert, o.mSpriteFrag,
                                                        false, false, true, targets);
            o.mSpritePipelines[2] = BuildSpritePipeline(o.mRenderPass, o.mModelLayout, o.mSpriteVert, o.mSpriteFrag,
                                                        false, false, false, targets);
            o.mSpritePipelines[3] = BuildSpritePipeline(o.mRenderPass, o.mModelLayout, o.mSpriteVert, o.mSpriteFrag,
                                                        true, false, true, targets);
            o.mSpritePipelines[4] = BuildSpritePipeline(o.mRenderPass, o.mModelLayout, o.mSpriteVert, o.mSpriteFrag,
                                                        true, false, false, targets);
            o.mParticleVert = ShaderModule("particles.vert", kParticlesVertSpv);
            o.mParticleFrag = o.mTraced ? ShaderModule("particles_path.frag", kParticlesPathFragSpv) : ShaderModule("particles.frag", kParticlesFragSpv);
            o.mSpritePipelines[5] = o.mParticleVert && o.mParticleFrag
                                        ? BuildSpritePipeline(o.mRenderPass, o.mModelLayout, o.mParticleVert, o.mParticleFrag, false, false,
                                                              true, targets, true)
                                        : VK_NULL_HANDLE;
            if (!o.mSpritePipelines[5] || !o.mSpritePipelines[0] || !o.mSpritePipelines[1] || !o.mSpritePipelines[2] ||
                !o.mSpritePipelines[3] || !o.mSpritePipelines[4])
            {
                Log("sprite pipeline failed");
                return false;
            }
        }
    }


    stamp("model+sprite ppl");
    // The frame block and the two light tables as uniform buffers.
    const unsigned int frameBytes = static_cast<unsigned int>(sizeof(params.mFrame));
    const unsigned int dynBytes =
        params.mDynLights.size() >= 16 ? static_cast<unsigned int>(params.mDynLights.size()) : 16u;
    const unsigned int lampBytes =
        params.mLampSlots.size() >= 16 ? static_cast<unsigned int>(params.mLampSlots.size()) : 16u;
    if (!EnsureBuffer(frameBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &o.mFrameBuffer, &o.mFrameMemory,
                      &o.mFrameCapacity) ||
        !EnsureBuffer(dynBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &o.mDynBuffer, &o.mDynMemory, &o.mDynCapacity) ||
        !EnsureBuffer(lampBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &o.mLampBuffer, &o.mLampMemory,
                      &o.mLampCapacity))
    {
        Log("world uniform buffers failed");
        return false;
    }
    std::vector<unsigned char> zeroBytes(dynBytes > lampBytes ? dynBytes : lampBytes, 0);
    float frameRows[PortPass3D::kWorldFrameRows][4];
    memcpy(frameRows, params.mFrame, sizeof(frameRows));
    const bool drawCloudMap = !params.mShadowOnly && o.mClouds.Stale(frameRows);
    if (!UploadBuffer(o.mFrameBuffer, o.mFrameMemory, frameRows, frameBytes) ||
        !UploadBuffer(o.mDynBuffer, o.mDynMemory,
                      params.mDynLights.empty() ? &zeroBytes[0] : &params.mDynLights[0], dynBytes) ||
        !UploadBuffer(o.mLampBuffer, o.mLampMemory,
                      params.mLampSlots.empty() ? &zeroBytes[0] : &params.mLampSlots[0], lampBytes))
    {
        Log("world uniform upload failed");
        return false;
    }

    stamp("ubos");
    // Upload every batch once: the colour pass and the shadow passes index the same vertex buffer (a caster
    // outside the camera's view still throws a shadow into it). The fallback floor and the sea ring follow them and
    // are drawn only by the colour pass, like the GL path. Turn 457: the batch list is cached per bake
    // (EnsureWorldBatches) instead of walking VulkanBatchAt's texture lookup for all batches on every shot.
    EnsureWorldBatches(batchCount);
    const PortWorld3D::VulkanBatch& groundBatch = sWorldBatches.mGround;
    const PortWorld3D::VulkanBatch& oceanBatch = sWorldBatches.mOcean;
    const bool hasGround = groundBatch.mVertexCount > 0 && groundBatch.mVertices != nullptr;
    const bool hasOcean = oceanBatch.mVertexCount > 0 && oceanBatch.mVertices != nullptr;
    const std::vector<PortWorld3D::VulkanBatch>& batches = sWorldBatches.mBatches;
    const std::vector<unsigned int>& batchFirst = sWorldBatches.mFirst;
    const unsigned int totalVertices = sWorldBatches.mTotalVertices;
    const unsigned int groundFirst = sWorldBatches.mGroundFirst;
    const unsigned int oceanFirst = sWorldBatches.mOceanFirst;
    if (totalVertices > 0)
    {
        if (!EnsureWorldVertexBuffer(totalVertices, &sWorldCache.mFreshVertices))
        {
            return false;
        }
        o.mVertexBuffer = sWorldCache.mVertexBuffer;
        o.mVertexMemory = sWorldCache.mVertexMemory;
        if (!PatchWorldVertexBuffer())
        {
            return false;
        }
        if (sWorldCache.mFreshVertices)
        {
            void* pMapped = nullptr;
            if (MapMemory(o.mVertexMemory, &pMapped) != VK_SUCCESS)
            {
                Log("world vertex map failed");
                return false;
            }
            // Turn 797: the copies are dropped after the upload (PortWorld3D::MarkVulkanUploaded), so a fresh
            // buffer without vertices to fill it is not a frame to draw — the bake has to run again.
            bool missing = false;
            auto copyVertices = [&](unsigned int first, const PortWorld3D::VulkanBatch& batch) {
                if (batch.mVertexCount <= 0)
                {
                    return;
                }
                if (!batch.mVertices)
                {
                    missing = true;
                    return;
                }
                PackWorldVertices(static_cast<WorldVertex*>(pMapped) + first, batch.mVertices, batch.mVertexCount);
            };
            for (int i = 0; i < batchCount; i++)
            {
                copyVertices(batchFirst[static_cast<size_t>(i)], batches[static_cast<size_t>(i)]);
            }
            if (hasGround)
            {
                copyVertices(groundFirst, groundBatch);
            }
            if (hasOcean)
            {
                copyVertices(oceanFirst, oceanBatch);
            }
            if (missing)
            {
                Log("world vertex copies are gone: re-bake needed");
                DestroyWorldCache();
                return false;
            }
        }
    }

    // The colour pass's draw list: the fallback floor and the sea ring first, then every batch the camera's box test
    // keeps (the same 8-corner test world3d.cpp Draw runs), in the same order and with the same flags.
    // Turn 668: neighbouring batches with the same texture and flags that lie back to back in the vertex buffer are
    // one draw — the batches of a tile's faces and its neighbours' are contiguous, so a street becomes a handful of
    // vkCmdDraw calls instead of one per face batch (4 233 draws in view at a junction before, see the count in the
    // shot log). The triangles, their order and the pipeline state are unchanged: one draw of N+M vertices is the
    // two draws of N and M.
    std::vector<WorldDraw> draws;
    auto appendDraw = [&draws](const WorldDraw& d) {
        if (!draws.empty())
        {
            WorldDraw& last = draws.back();
            if (last.mTexture == d.mTexture && last.mAlpha == d.mAlpha && last.mWater == d.mWater &&
                last.mFlat == d.mFlat && last.mGrass == d.mGrass && last.mFirstVertex + static_cast<unsigned int>(last.mVertexCount) == d.mFirstVertex)
            {
                last.mVertexCount += d.mVertexCount;
                last.mNear = std::min(last.mNear, d.mNear);
                return;
            }
        }
        draws.push_back(d);
    };
    // Read every shot so the API `env` command can A/B it in one process.
    const bool sNoMerge = getenv("REG2_3D_VKNOMERGE") != nullptr;
    auto pushDraw = [&](const WorldDraw& d) {
        if (sNoMerge)
        {
            draws.push_back(d);
        }
        else
        {
            appendDraw(d);
        }
    };
    if (hasGround)
    {
        pushDraw({groundFirst, groundBatch.mVertexCount, groundBatch.mTexture, false, false, groundBatch.mFlat, false, 1e30f});
    }
    // The water's mirror holds what the water shows (world3d.cpp Draw's reflection branch): the sea ring is skipped
    // there, alpha-tested batches are left out and the batches are culled to REG2_3D_REFLECTREACH cells (60) around
    // the eye.
    static const float sReflectReach =
        getenv("REG2_3D_REFLECTREACH") ? static_cast<float>(atof(getenv("REG2_3D_REFLECTREACH"))) : 60.0f;
    const float reflectReach2 = sReflectReach * sReflectReach;
    if (hasOcean && !params.mReflectionMode)
    {
        pushDraw({oceanFirst, oceanBatch.mVertexCount, oceanBatch.mTexture, false, true, false, false, 1e30f});
    }
    const float eye[3] = {params.mFrame[0][0], params.mFrame[0][1], params.mFrame[0][2]};
    const float right[3] = {params.mFrame[1][0], params.mFrame[1][1], params.mFrame[1][2]};
    const float up[3] = {params.mFrame[2][0], params.mFrame[2][1], params.mFrame[2][2]};
    const float fwd[3] = {params.mFrame[3][0], params.mFrame[3][1], params.mFrame[3][2]};
    const float tanX = params.mFrame[1][3] * params.mFrame[2][3];
    const float tanY = params.mFrame[1][3];
    int visibleBatches = 0;
    // Turn 612: the top-down 3D frame is the game's own 2D picture; the faces the bake added (collision walls,
    // road slabs, undersides) belong to the 3D view only.
    const char* pNoBakeVk = getenv("REG2_3D_NOBAKE");
    const bool bakeHiddenVk = pNoBakeVk != nullptr && *pNoBakeVk != '\0' && atoi(pNoBakeVk) != 0;
    const bool topDownBatches =
        (PortPass3D::TopDownFrame() && getenv("REG2_3D_TOPDOWNBAKE") == nullptr) || bakeHiddenVk;
    // Turn 871: the view's cluster visibility and occlusion grid, built for the shot's own camera rows (the shot
    // carries its own copy of the frame's camera). The reflection shot keeps its reach test: its camera is the
    // mirror of the frame's, which is not the view the grid and the clusters were tested against.
    const bool viewCullOn = !params.mReflectionMode && !PortWorld3D::ClusterGatesOff();
    if (viewCullOn)
    {
        PortWorld3D::EnsureViewCullFor(eye, right, up, fwd, tanX, tanY);
    }
    // The top-down 3D frame is the game's own 2D picture (an isometric projection): no screen depth order there.
    const bool occludeOn = viewCullOn && PortCull3D::OcclusionActive() && !PortPass3D::TopDownFrame();
    int occludedBatches = 0;
    for (int i = 0; i < batchCount; i++)
    {
        const PortWorld3D::VulkanBatch& batch = batches[static_cast<size_t>(i)];
        if (topDownBatches && batch.mBake)
        {
            continue;
        }
        if (viewCullOn && !PortWorld3D::BatchInViewCluster(i))
        {
            continue;
        }
        if (params.mReflectionMode)
        {
            const float rx = batch.mCentre[0] - eye[0];
            const float ry = batch.mCentre[1] - eye[1];
            const float rz = batch.mCentre[2] - eye[2];
            if (batch.mAlpha || rx * rx + ry * ry + rz * rz > reflectReach2)
            {
                continue;
            }
        }
        // Turn 668: the batch's bounding sphere first — three dot products reject the batches far behind or well
        // outside the view instead of the eight corner projections (10 542 batches at a junction, ~3 500 in view).
        // The sphere test only ever rejects what the corner test would reject too (radius = the batch's own bounding
        // radius), so the draw list stays exactly the one the corner test alone produced.
        static const bool sNoCull = getenv("REG2_3D_VKNOCULL") != nullptr;
        if (!sNoCull && batch.mRadius > 0.0f)
        {
            const float cx = batch.mCentre[0] - eye[0];
            const float cy = batch.mCentre[1] - eye[1];
            const float cz = batch.mCentre[2] - eye[2];
            const float forward = cx * fwd[0] + cy * fwd[1] + cz * fwd[2];
            // Entirely behind the plane the corner test rejects at (nearest corner < -radius): the nearest point of
            // the sphere is at forward - radius.
            if (forward < -2.0f * batch.mRadius)
            {
                continue;
            }
            // Wholly in front: the screen edges are planes side = forward*tanX (up = forward*tanY) and the sphere
            // reaches radius·(1 + tan) past its centre's value of each. Outside both edges of one axis is outside.
            if (forward > batch.mRadius)
            {
                const float side = cx * right[0] + cy * right[1] + cz * right[2];
                const float above = cx * up[0] + cy * up[1] + cz * up[2];
                const float slackX = batch.mRadius * (1.0f + tanX) + 0.05f;
                const float slackY = batch.mRadius * (1.0f + tanY) + 0.05f;
                if (side > forward * tanX + slackX || side < -(forward * tanX + slackX) ||
                    above > forward * tanY + slackY || above < -(forward * tanY + slackY))
                {
                    continue;
                }
            }
        }
        float nearest = -1e30f, rightmost = -1e30f, leftmost = -1e30f, topmost = -1e30f, bottommost = -1e30f;
        for (int corner = 0; corner < 8; corner++)
        {
            const float px = (corner & 1) ? batch.mMax[0] : batch.mMin[0];
            const float py = (corner & 2) ? batch.mMax[1] : batch.mMin[1];
            const float pz = (corner & 4) ? batch.mMax[2] : batch.mMin[2];
            const float rx = px - eye[0];
            const float ry = py - eye[1];
            const float rz = pz - eye[2];
            const float forward = rx * fwd[0] + ry * fwd[1] + rz * fwd[2];
            const float side = rx * right[0] + ry * right[1] + rz * right[2];
            const float above = rx * up[0] + ry * up[1] + rz * up[2];
            nearest = forward > nearest ? forward : nearest;
            rightmost = forward * tanX - side > rightmost ? forward * tanX - side : rightmost;
            leftmost = forward * tanX + side > leftmost ? forward * tanX + side : leftmost;
            topmost = forward * tanY - above > topmost ? forward * tanY - above : topmost;
            bottommost = forward * tanY + above > bottommost ? forward * tanY + above : bottommost;
        }
        const float kMargin = 0.05f;
        if (!sNoCull && (nearest < -batch.mRadius || rightmost < -kMargin || leftmost < -kMargin || topmost < -kMargin ||
                         bottommost < -kMargin))
        {
            continue;
        }
        // Turn 871: the occlusion grid: the batch's box wholly behind the solid mass between it and the eye.
        if (occludeOn && PortCull3D::BoxOccluded(batch.mMin, batch.mMax, batch.mRadius))
        {
            occludedBatches++;
            continue;
        }
        // Turn 797: mVertices may be null once the CPU copies were dropped after the upload; the vertex count and the
        // cached offset (batchFirst) are the draw's own.
        if (batch.mVertexCount <= 0)
        {
            continue;
        }
        float nearest2 = 0.0f;
        for (int c = 0; c < 3; c++)
        {
            const float d = std::max(std::max(batch.mMin[c] - eye[c], eye[c] - batch.mMax[c]), 0.0f);
            nearest2 += d * d;
        }
        pushDraw({batchFirst[static_cast<size_t>(i)], batch.mVertexCount, batch.mTexture, batch.mAlpha,
                  batch.mWater, false, batch.mGrass && nearest2 < PortWorld3D::kGrassReach * PortWorld3D::kGrassReach, nearest2});
        visibleBatches++;
    }
    // Turn 1027: from the eye outwards, the cut-outs after what is solid: a pixel costs relief, shadows and lamps, and
    // one behind something already drawn is dropped by the depth test before any of it. REG2_3D_VKNOSORT=1 keeps the
    // bake's order (the A/B switch, read every shot).
    const char* pNoSort = getenv("REG2_3D_VKNOSORT");
    if (!(pNoSort && atoi(pNoSort) != 0) && !PortPass3D::TopDownFrame())
    {
        std::stable_sort(draws.begin(), draws.end(), [](const WorldDraw& a, const WorldDraw& b) {
            return a.mAlpha != b.mAlpha ? b.mAlpha : a.mNear < b.mNear;
        });
    }

    stamp("cull");
    // V2: the model pass over the captured GL model draws. The meshes come from the retained model data
    // (PortModels3D, the same conversion BuildModel does), every draw's ModelFrame block goes into one slice of a
    // dynamic uniform buffer, and the textures are the bytes the GL path uploaded (vk_models.cpp).
    struct ModelDrawRange
    {
        const ShotMeshBuffers* mMesh;
        int mGroup;
    };
    std::vector<ModelDrawRange> modelRanges(static_cast<size_t>(modelDrawCount));
    std::vector<std::array<int, PortVkModels::kTextureSlots>> modelGroupKeys;
    const unsigned int kModelSlice = 512;
    const unsigned int kModelBlockBytes = static_cast<unsigned int>(sizeof(PortVkModels::Block));
    const unsigned int kModelStride = ((kModelBlockBytes + kModelSlice - 1u) / kModelSlice) * kModelSlice;
    // Turn 717: the skinning matrices — one block per pose change (the capture dedupes them; a body's meshes all
    // share one). The second dynamic offset of a model draw is its pose's block (0 for a rigid model, whose shader
    // branch never reads the bones; the descriptor still needs a valid offset).
    const unsigned int kBoneStride = ((static_cast<unsigned int>(sizeof(PortVkModels::BoneBlock)) + kModelSlice - 1u) /
                                      kModelSlice) * kModelSlice;
    const int boneBlockCount = PortVkModels::DrawBoneCount();
    auto boneOffsetOf = [&](int boneIndex) {
        return static_cast<uint32_t>(boneIndex >= 0 && boneIndex < boneBlockCount ? boneIndex : 0) *
               static_cast<uint32_t>(kBoneStride);
    };
    int modelSetCount = 0;
    if (haveModels)
    {
        // Turn 689: the three group maps here and in the caster lists were std::map trees walked once per draw; the
        // four texture slots of a model draw are hashed instead (the same key, the same groups).
        struct TextureKeyHash
        {
            size_t operator()(const std::array<int, PortVkModels::kTextureSlots>& key) const
            {
                unsigned int h = 2166136261u;
                for (int t = 0; t < PortVkModels::kTextureSlots; t++)
                {
                    h = (h ^ static_cast<unsigned int>(key[static_cast<size_t>(t)])) * 16777619u;
                }
                return static_cast<size_t>(h);
            }
        };
        std::unordered_map<std::array<int, PortVkModels::kTextureSlots>, int, TextureKeyHash> groupIndex;
        // Turn 668: written into the mapped buffer (no zeroed vector, no second copy) — see WriteModelBlock.
        const unsigned int blockBytes = static_cast<unsigned int>(modelDrawCount) * kModelStride;
        if (!EnsureBuffer(blockBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &o.mModelBuffer, &o.mModelMemory,
                          &o.mModelCapacity))
        {
            Log("model buffers failed");
            return false;
        }
        void* pMapped = nullptr;
        if (MapMemory(o.mModelMemory, &pMapped) != VK_SUCCESS)
        {
            Log("model buffer map failed");
            return false;
        }
        int usable = 0;
        for (int i = 0; i < modelDrawCount; i++)
        {
            modelRanges[static_cast<size_t>(i)].mMesh = nullptr;
            modelRanges[static_cast<size_t>(i)].mGroup = -1;
            const PortVkModels::Draw* pDraw = colourDrawAt(i);
            if (!pDraw)
            {
                continue;
            }
            const ShotMeshBuffers* pMesh = pDraw->mIndexCount > 0 ? ShotMeshFor(pDraw->mModel, pDraw->mMesh) : nullptr;
            if (!pMesh)
            {
                continue;
            }
            WriteModelBlock(static_cast<unsigned char*>(pMapped) + static_cast<size_t>(i) * kModelStride, *pDraw);
            modelRanges[static_cast<size_t>(i)].mMesh = pMesh;
            std::array<int, PortVkModels::kTextureSlots> texKey;
            for (int t = 0; t < PortVkModels::kTextureSlots; t++)
            {
                texKey[static_cast<size_t>(t)] = pDraw->mTextures[t];
            }
            auto groupIt = groupIndex.find(texKey);
            if (groupIt == groupIndex.end())
            {
                const int group = static_cast<int>(modelGroupKeys.size());
                groupIndex.emplace(texKey, group);
                modelGroupKeys.push_back(texKey);
                modelRanges[static_cast<size_t>(i)].mGroup = group;
            }
            else
            {
                modelRanges[static_cast<size_t>(i)].mGroup = groupIt->second;
            }
            usable++;
        }
        modelSetCount = usable > 0 ? static_cast<int>(modelGroupKeys.size()) : 0;
    }

    stamp("modelblocks");
    // V2 part 2: the sprite program's quads. The quad buffer is the one the GL path uploads (models3d_draw.cpp
    // SpriteVerts); each draw's SpriteFrame block (four rows) goes in a slice of its own dynamic buffer and every
    // distinct quad texture its own descriptor set under the model set layout (binding 1 is the sheet).
    std::vector<unsigned int> spriteTextures;
    std::vector<int> spriteGroupOfDraw(static_cast<size_t>(spriteDrawCount), -1);
    int spriteSetCount = 0;
    const unsigned int kSpriteSlice = 512;
    // Turn 593: five rows — row 4 x is the soft-particle fade distance of the quad (uSoftFx).
    const unsigned int kSpriteBlockBytes = static_cast<unsigned int>(sizeof(float) * 20);
    if (haveSprites || haveCasterSprites)
    {
        const std::vector<float>& verts = PortModels3DDraw::SpriteVerts();
        const unsigned int quadBytes = static_cast<unsigned int>(sizeof(float) * verts.size());
        if (!EnsureBuffer(quadBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &o.mSpriteVertexBuffer,
                          &o.mSpriteVertexMemory, &o.mSpriteQuadCapacity) ||
            !UploadBuffer(o.mSpriteVertexBuffer, o.mSpriteVertexMemory, verts.data(), quadBytes))
        {
            Log("sprite quad buffer failed");
            return false;
        }
        const std::vector<PortParticles3D::Vertex>& particles = PortModels3DDraw::ParticleVerts();
        const unsigned int particleBytes = static_cast<unsigned int>(sizeof(particles[0]) * particles.size());
        if (particleBytes > 0 && (!EnsureBuffer(particleBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &o.mParticleBuffer, &o.mParticleMemory, &o.mParticleCapacity) ||
                                  !UploadBuffer(o.mParticleBuffer, o.mParticleMemory, particles.data(), particleBytes)))
        {
            Log("particle buffer failed");
            return false;
        }
    }
    if (haveSprites)
    {
        // Turn 668: the sprite blocks go straight into the mapped buffer, as the model blocks do (no zeroed vector:
        // the twenty floats a slice uses are all written here, the rest of the 512-byte stride is padding).
        const unsigned int blockBytes = static_cast<unsigned int>(spriteDrawCount) * kSpriteSlice;
        if (!EnsureBuffer(blockBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &o.mSpriteBuffer, &o.mSpriteMemory,
                          &o.mSpriteCapacity))
        {
            Log("sprite buffers failed");
            return false;
        }
        void* pMapped = nullptr;
        if (MapMemory(o.mSpriteMemory, &pMapped) != VK_SUCCESS)
        {
            Log("sprite buffer map failed");
            return false;
        }
        std::unordered_map<int, int> spriteGroupIndex;
        for (int i = 0; i < spriteDrawCount; i++)
        {
            const PortVkModels::SpriteDraw* pDraw = colourSpriteAt(i);
            if (!pDraw)
            {
                continue;
            }
            float* pRows = reinterpret_cast<float*>(static_cast<unsigned char*>(pMapped) +
                                                     static_cast<size_t>(i) * kSpriteSlice);
            pRows[0] = pDraw->mCentre[0];
            pRows[1] = pDraw->mCentre[1];
            pRows[2] = pDraw->mCentre[2];
            pRows[3] = pDraw->mFlat;
            pRows[4] = pDraw->mSize[0];
            pRows[5] = pDraw->mSize[1];
            pRows[6] = pDraw->mAngle;
            pRows[7] = 0.0f; // uShadowPass: the colour pass
            pRows[8] = pDraw->mTint[0];
            pRows[9] = pDraw->mTint[1];
            pRows[10] = pDraw->mTint[2];
            pRows[11] = pDraw->mTint[3];
            pRows[12] = pDraw->mEmissive;
            pRows[13] = pDraw->mSoft;
            pRows[14] = pDraw->mLift;
            pRows[15] = pDraw->mPlain;
            // The copy is undefined before the shot's first pass ends: the fade waits for the second one.
            pRows[16] = o.mPrevDepthInit ? pDraw->mSoftFx : 0.0f;
            pRows[17] = pDraw->mDepthZ;
            pRows[18] = pDraw->mUnlit;
            auto groupIt = spriteGroupIndex.find(pDraw->mTexture);
            if (groupIt == spriteGroupIndex.end())
            {
                const int group = static_cast<int>(spriteTextures.size());
                spriteGroupIndex.emplace(pDraw->mTexture, group);
                spriteTextures.push_back(static_cast<unsigned int>(pDraw->mTexture));
                spriteGroupOfDraw[static_cast<size_t>(i)] = group;
            }
            else
            {
                spriteGroupOfDraw[static_cast<size_t>(i)] = groupIt->second;
            }
        }
        spriteSetCount = static_cast<int>(spriteTextures.size());
    }

    stamp("spriteblocks");
    // V3: the casters captured from the GL depth passes. Their ModelFrame / SpriteFrame blocks hold the depth-pass
    // uniform values the GL program had (uShadowPass 1 or 2, uShadowPush for glass, uFade for the dither, the sprite
    // card's projection); each pass draws its own slice of the lists.
    std::vector<ModelDrawRange> casterModelRanges(static_cast<size_t>(casterModelCount));
    std::vector<unsigned int> casterModelTextures;
    int casterModelSetCount = 0;
    std::vector<int> casterSpriteGroupOfDraw(static_cast<size_t>(casterSpriteCount), -1);
    std::vector<unsigned int> casterSpriteTextures;
    int casterSpriteSetCount = 0;
    // Turn 689: a shot whose every shadow slice is reused (the frame's first shot drew them, the second one only
    // renders the colour picture) records no caster draws at all, so its caster model and sprite blocks are dead
    // work — they were the colour shot's second biggest build step (0.7-0.9 ms) on every frame with traffic.
    if (haveCasterModels && !shadowReuse)
    {
        std::unordered_map<int, int> groupIndex;
        // Turn 668: mapped write, as in the colour pass — the caster list is the bigger of the two (a body is in
        // the near cascade three times: near, far and one lamp tile per slot it touches).
        const unsigned int blockBytes = static_cast<unsigned int>(casterModelCount) * kModelStride;
        if (!EnsureBuffer(blockBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &o.mCasterModelBuffer,
                          &o.mCasterModelMemory, &o.mCasterModelCapacity))
        {
            Log("caster model buffers failed");
            return false;
        }
        void* pMapped = nullptr;
        if (MapMemory(o.mCasterModelMemory, &pMapped) != VK_SUCCESS)
        {
            Log("caster model buffer map failed");
            return false;
        }
        int usable = 0;
        for (int i = 0; i < casterModelCount; i++)
        {
            casterModelRanges[static_cast<size_t>(i)].mMesh = nullptr;
            casterModelRanges[static_cast<size_t>(i)].mGroup = -1;
            const PortVkModels::Draw* pDraw = PortVkModels::GetCasterDraw(i);
            if (!pDraw)
            {
                continue;
            }
            const ShotMeshBuffers* pMesh = pDraw->mIndexCount > 0 ? ShotMeshFor(pDraw->mModel, pDraw->mMesh) : nullptr;
            if (!pMesh)
            {
                continue;
            }
            WriteModelBlock(static_cast<unsigned char*>(pMapped) + static_cast<size_t>(i) * kModelStride, *pDraw);
            casterModelRanges[static_cast<size_t>(i)].mMesh = pMesh;
            // The depth-pass model fragment samples only the sheet (binding 1) for the foliage cut-out, so the set
            // is grouped by that texture alone.
            const int sheet = pDraw->mTextures[0];
            auto groupIt = groupIndex.find(sheet);
            if (groupIt == groupIndex.end())
            {
                const int group = static_cast<int>(casterModelTextures.size());
                groupIndex.emplace(sheet, group);
                casterModelTextures.push_back(static_cast<unsigned int>(sheet));
                casterModelRanges[static_cast<size_t>(i)].mGroup = group;
            }
            else
            {
                casterModelRanges[static_cast<size_t>(i)].mGroup = groupIt->second;
            }
            usable++;
        }
        casterModelSetCount = usable > 0 ? static_cast<int>(casterModelTextures.size()) : 0;
    }
    stamp("caster models");
    if (haveCasterSprites && !shadowReuse)
    {
        std::vector<unsigned char> blocks(static_cast<size_t>(casterSpriteCount) * kSpriteSlice, 0);
        std::unordered_map<int, int> groupIndex;
        bool usable = false;
        for (int i = 0; i < casterSpriteCount; i++)
        {
            const PortVkModels::SpriteDraw* pDraw = PortVkModels::GetCasterSpriteDraw(i);
            if (!pDraw)
            {
                continue;
            }
            float* pRows = reinterpret_cast<float*>(&blocks[static_cast<size_t>(i) * kSpriteSlice]);
            pRows[0] = pDraw->mCentre[0];
            pRows[1] = pDraw->mCentre[1];
            pRows[2] = pDraw->mCentre[2];
            pRows[3] = pDraw->mFlat;
            pRows[4] = pDraw->mSize[0];
            pRows[5] = pDraw->mSize[1];
            pRows[6] = pDraw->mAngle;
            pRows[7] = pDraw->mPass < 2 ? 1.0f : 2.0f; // uShadowPass: the sun's maps or a lamp's tile
            pRows[8] = pDraw->mTint[0];
            pRows[9] = pDraw->mTint[1];
            pRows[10] = pDraw->mTint[2];
            pRows[11] = pDraw->mTint[3];
            pRows[12] = pDraw->mEmissive;
            pRows[13] = pDraw->mSoft;
            pRows[15] = pDraw->mPlain;
            auto groupIt = groupIndex.find(pDraw->mTexture);
            if (groupIt == groupIndex.end())
            {
                const int group = static_cast<int>(casterSpriteTextures.size());
                groupIndex.emplace(pDraw->mTexture, group);
                casterSpriteTextures.push_back(static_cast<unsigned int>(pDraw->mTexture));
                casterSpriteGroupOfDraw[static_cast<size_t>(i)] = group;
            }
            else
            {
                casterSpriteGroupOfDraw[static_cast<size_t>(i)] = groupIt->second;
            }
            usable = true;
        }
        casterSpriteSetCount = usable ? static_cast<int>(casterSpriteTextures.size()) : 0;
        if (usable)
        {
            const unsigned int blockBytes = static_cast<unsigned int>(blocks.size());
            if (!EnsureBuffer(blockBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &o.mCasterSpriteBuffer,
                              &o.mCasterSpriteMemory, &o.mCasterSpriteCapacity) ||
                !UploadBuffer(o.mCasterSpriteBuffer, o.mCasterSpriteMemory, &blocks[0], blockBytes))
            {
                Log("caster sprite buffer failed");
                return false;
            }
        }
    }
    stamp("caster sprites");
    // Turn 345: the top-down view's sprite cards (tdsprites.cpp CaptureVulkanCards): an upright quad per card in the
    // world vertex format, drawn by the shadow passes with the world's depth pipeline (the alpha cut-out is the
    // sprite's silhouette). One descriptor set per card texture, under the shadow layout.
    std::vector<int> casterCardGroupOfDraw(static_cast<size_t>(casterCardCount), -1);
    std::vector<unsigned int> casterCardTextures;
    int casterCardSetCount = 0;
    if (casterCardCount > 0 && !shadowReuse)
    {
        std::unordered_map<int, int> groupIndex;
        std::vector<PortWorld3D::VulkanVertex> verts;
        verts.reserve(static_cast<size_t>(casterCardCount) * 6u);
        const int order[6] = {0, 1, 2, 0, 2, 3};
        for (int i = 0; i < casterCardCount; i++)
        {
            const PortVkModels::CardDraw* pCard = PortVkModels::GetCasterCardDraw(i);
            if (!pCard)
            {
                continue;
            }
            const int texture = PortVkModels::FindTexture(static_cast<unsigned int>(pCard->mTexture));
            if (texture < 0)
            {
                continue;
            }
            auto groupIt = groupIndex.find(texture);
            if (groupIt == groupIndex.end())
            {
                const int group = static_cast<int>(casterCardTextures.size());
                groupIndex.emplace(texture, group);
                casterCardTextures.push_back(static_cast<unsigned int>(texture));
                casterCardGroupOfDraw[static_cast<size_t>(i)] = group;
            }
            else
            {
                casterCardGroupOfDraw[static_cast<size_t>(i)] = groupIt->second;
            }
            for (int k = 0; k < 6; k++)
            {
                const int c = order[k];
                // The normal is not read: the depth pass takes only the alpha test.
                PortWorld3D::VulkanVertex vertex = {};
                memcpy(vertex.mPos, pCard->mPos[c], sizeof(vertex.mPos));
                vertex.mNrm[2] = 1.0f;
                memcpy(vertex.mUv, pCard->mUv[c], sizeof(vertex.mUv));
                verts.push_back(vertex);
            }
        }
        casterCardSetCount = verts.empty() ? 0 : static_cast<int>(casterCardTextures.size());
        if (!verts.empty())
        {
            std::vector<WorldVertex> packed(verts.size());
            PackWorldVertices(&packed[0], &verts[0], static_cast<int>(verts.size()));
            const unsigned int bytes = static_cast<unsigned int>(packed.size() * sizeof(WorldVertex));
            if (!EnsureBuffer(bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &o.mCasterCardBuffer, &o.mCasterCardMemory,
                              &o.mCasterCardCapacity) ||
                !UploadBuffer(o.mCasterCardBuffer, o.mCasterCardMemory, &packed[0], bytes))
            {
                Log("caster card buffer failed");
                return false;
            }
        }
    }
    // Turn 717: the bone blocks, written once for the whole shot: both model set families bind this buffer and each
    // skinned draw picks its block with the second dynamic offset. A shot with no skinned draw still gets one zeroed
    // block so the descriptor stays valid.
    {
        const unsigned int boneBytes = static_cast<unsigned int>(boneBlockCount > 0 ? boneBlockCount : 1) * kBoneStride;
        if (!EnsureBuffer(boneBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &o.mModelBoneBuffer, &o.mModelBoneMemory,
                          &o.mModelBoneCapacity))
        {
            Log("model bone buffer failed");
            return false;
        }
        void* pMapped = nullptr;
        if (MapMemory(o.mModelBoneMemory, &pMapped) != VK_SUCCESS)
        {
            Log("model bone buffer map failed");
            return false;
        }
        memset(pMapped, 0, boneBytes);
        for (int i = 0; i < boneBlockCount; i++)
        {
            const float* pBones = PortVkModels::GetDrawBones(i);
            if (pBones)
            {
                WriteBoneBlock(static_cast<unsigned char*>(pMapped) + static_cast<size_t>(i) * kBoneStride, pBones);
            }
        }
    }
    stamp("buffers");
    // The captured textures (the model program's and the sprite program's share one table): the images live in the
    // device's cache (EnsureModelTexture), the shot borrows their handles and records only the uploads this shot made.
    bool freshModelTextures = false;
    o.mModelTextures.clear();
    if (haveModels || haveSprites || haveCasterModels || haveCasterSprites || casterCardCount > 0)
    {
        const int textureCount = PortVkModels::TextureCount();
        o.mModelTextures.resize(static_cast<size_t>(textureCount));
        for (int t = 0; t < textureCount; t++)
        {
            bool fresh = false;
            bool ok = true;
            const WorldTexture* pTex = EnsureModelTexture(t, &fresh, &ok);
            if (!pTex)
            {
                if (!ok)
                {
                    return false;
                }
                // A registry entry without pixels keeps the empty slot the old code left.
                continue;
            }
            o.mModelTextures[static_cast<size_t>(t)] = *pTex;
            freshModelTextures = freshModelTextures || fresh;
        }
        o.mModelTexturesBorrowed = true;
    }

    stamp("model textures");
    // One descriptor set per tile plus one that samples the dummy; the other descriptors are the same in all of them.
    // The shadow pass has the same number of sets under its own layout (dynamic frame buffer). Both families belong to
    // the cached shot: the pool and the sets are created with it.
    const int setCount = tileCount + 1;
    if (!o.mLaneBuilt)
    {
        VkDescriptorPoolSize poolSizes[3] = {};
        poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        poolSizes[0].descriptorCount = static_cast<unsigned int>(5 * setCount);
        poolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        // Turn 292: the world and shadow sets carry two more samplers (the AO volumes at 9/10). Turn 543 adds the
        // tile relief map at 11: nine samplers per set, two sets per tile.
        poolSizes[1].descriptorCount = static_cast<unsigned int>(20 * setCount);
        poolSizes[2].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        poolSizes[2].descriptorCount = static_cast<unsigned int>(setCount);
        VkDescriptorPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = static_cast<unsigned int>(2 * setCount);
        poolInfo.poolSizeCount = 3;
        poolInfo.pPoolSizes = poolSizes;
        if (sVk.vkCreateDescriptorPool(sDevice, &poolInfo, nullptr, &o.mDescriptorPool) != VK_SUCCESS)
        {
            Log("world descriptor pool failed");
            return false;
        }
        o.mWorldSets.assign(static_cast<size_t>(setCount), VK_NULL_HANDLE);
        o.mShadowSets.assign(static_cast<size_t>(setCount), VK_NULL_HANDLE);
        for (int s = 0; s < setCount; s++)
        {
            VkDescriptorSetAllocateInfo allocateInfo = {};
            allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            allocateInfo.descriptorPool = o.mDescriptorPool;
            allocateInfo.descriptorSetCount = 1;
            allocateInfo.pSetLayouts = &o.mSetLayout;
            if (sVk.vkAllocateDescriptorSets(sDevice, &allocateInfo, &o.mWorldSets[static_cast<size_t>(s)]) !=
                VK_SUCCESS)
            {
                Log("world descriptor set failed");
                return false;
            }
            if (o.mShadowSetLayout)
            {
                allocateInfo.pSetLayouts = &o.mShadowSetLayout;
                if (sVk.vkAllocateDescriptorSets(sDevice, &allocateInfo,
                                                 &o.mShadowSets[static_cast<size_t>(s)]) != VK_SUCCESS)
                {
                    Log("shadow descriptor set failed");
                    return false;
                }
            }
        }
    }
    // Turn 657: a caster model or sprite card is projected by the model program's ProjectLight / ProjectLamp, which
    // read the light's centre, extent and depth (or the lamp's rows) from the frame block — and the caster sets
    // bound the colour pass's frame block (o.mFrameBuffer), so the near cascade's casters were projected with the
    // FAR map's centre, extent and depth range: a car or a body landed at the far box's scale near its centre and
    // cast nothing where it stands (the user's "samochody i pedy nie rzucają cienia w Vulkanie"). One caster set
    // per shadow pass slice, binding that slice's own frame rows.
    const int casterPassCount = shadowPassCount;
    const int casterModelSetTotal = casterPassCount * casterModelSetCount;
    const int casterSpriteSetTotal = casterPassCount * casterSpriteSetCount;
    // The model, sprite and caster sets follow the frame's draws (how many distinct texture sets they name, which
    // buffers and textures they sample), so they are allocated from the shot pool and written every shot.
    const int passSetCount =
        modelSetCount + spriteSetCount + casterModelSetTotal + casterSpriteSetTotal + casterCardSetCount;
    if (passSetCount > 0 || o.mShotPool)
    {
        if (!EnsureShotPool(o, passSetCount) ||
            sVk.vkResetDescriptorPool(sDevice, o.mShotPool, 0) != VK_SUCCESS)
        {
            Log("shot descriptor pool failed");
            return false;
        }
    }
    std::vector<VkDescriptorSet> modelSets(static_cast<size_t>(modelSetCount), VK_NULL_HANDLE);
    for (int s = 0; s < modelSetCount; s++)
    {
        VkDescriptorSetAllocateInfo allocateInfo = {};
        allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocateInfo.descriptorPool = o.mShotPool;
        allocateInfo.descriptorSetCount = 1;
        allocateInfo.pSetLayouts = &o.mModelSetLayout;
        if (sVk.vkAllocateDescriptorSets(sDevice, &allocateInfo, &modelSets[static_cast<size_t>(s)]) != VK_SUCCESS)
        {
            Log("model descriptor set failed");
            return false;
        }
    }
    std::vector<VkDescriptorSet> spriteSets(static_cast<size_t>(spriteSetCount), VK_NULL_HANDLE);
    for (int s = 0; s < spriteSetCount; s++)
    {
        VkDescriptorSetAllocateInfo allocateInfo = {};
        allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocateInfo.descriptorPool = o.mShotPool;
        allocateInfo.descriptorSetCount = 1;
        allocateInfo.pSetLayouts = &o.mModelSetLayout;
        if (sVk.vkAllocateDescriptorSets(sDevice, &allocateInfo, &spriteSets[static_cast<size_t>(s)]) != VK_SUCCESS)
        {
            Log("sprite descriptor set failed");
            return false;
        }
    }
    std::vector<VkDescriptorSet> casterModelSets(static_cast<size_t>(casterModelSetTotal), VK_NULL_HANDLE);
    for (int s = 0; s < casterModelSetTotal; s++)
    {
        VkDescriptorSetAllocateInfo allocateInfo = {};
        allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocateInfo.descriptorPool = o.mShotPool;
        allocateInfo.descriptorSetCount = 1;
        allocateInfo.pSetLayouts = &o.mModelSetLayout;
        if (sVk.vkAllocateDescriptorSets(sDevice, &allocateInfo, &casterModelSets[static_cast<size_t>(s)]) !=
            VK_SUCCESS)
        {
            Log("caster model descriptor set failed");
            return false;
        }
    }
    std::vector<VkDescriptorSet> casterSpriteSets(static_cast<size_t>(casterSpriteSetTotal), VK_NULL_HANDLE);
    for (int s = 0; s < casterSpriteSetTotal; s++)
    {
        VkDescriptorSetAllocateInfo allocateInfo = {};
        allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocateInfo.descriptorPool = o.mShotPool;
        allocateInfo.descriptorSetCount = 1;
        allocateInfo.pSetLayouts = &o.mModelSetLayout;
        if (sVk.vkAllocateDescriptorSets(sDevice, &allocateInfo, &casterSpriteSets[static_cast<size_t>(s)]) !=
            VK_SUCCESS)
        {
            Log("caster sprite descriptor set failed");
            return false;
        }
    }
    std::vector<VkDescriptorSet> casterCardSets(static_cast<size_t>(casterCardSetCount), VK_NULL_HANDLE);
    for (int s = 0; s < casterCardSetCount; s++)
    {
        VkDescriptorSetAllocateInfo allocateInfo = {};
        allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocateInfo.descriptorPool = o.mShotPool;
        allocateInfo.descriptorSetCount = 1;
        allocateInfo.pSetLayouts = &o.mShadowSetLayout;
        if (sVk.vkAllocateDescriptorSets(sDevice, &allocateInfo, &casterCardSets[static_cast<size_t>(s)]) !=
            VK_SUCCESS)
        {
            Log("caster card descriptor set failed");
            return false;
        }
    }
    VkDescriptorBufferInfo frameInfo = {o.mFrameBuffer, 0, frameBytes};
    VkDescriptorBufferInfo dynInfo = {o.mDynBuffer, 0, dynBytes};
    VkDescriptorBufferInfo lampInfo = {o.mLampBuffer, 0, lampBytes};
    VkDescriptorBufferInfo shadowFrameInfo = {o.mShadowFrameBuffer, 0, static_cast<unsigned int>(sizeof(params.mFrame))};
    VkDescriptorBufferInfo modelFrameInfo = {o.mModelBuffer, 0, static_cast<unsigned int>(sizeof(PortVkModels::Block))};
    // The tile sets name the frame, light and shadow-slice buffers, which keep their size: written once.
    if (!o.mLaneBuilt)
    {
        for (int s = 0; s < setCount; s++)
        {
            const VkImageView tileView = s < tileCount ? o.mTiles[static_cast<size_t>(s)].mView : o.mDummy.mView;
            VkDescriptorImageInfo tileInfo = {o.mTileSampler, tileView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            const VkImageView tileNormalView =
                s < tileCount && static_cast<size_t>(s) < o.mTileNormals.size() &&
                        o.mTileNormals[static_cast<size_t>(s)].mView
                    ? o.mTileNormals[static_cast<size_t>(s)].mView
                    : o.mFlatNormal.mView;
            VkDescriptorImageInfo tileNormalInfo = {o.mBumpSampler, tileNormalView,
                                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo shadowNormalInfo = {o.mBumpSampler, o.mFlatNormal.mView,
                                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            const VkImageView tileSpecView =
                s < tileCount && static_cast<size_t>(s) < o.mTileSpecs.size() &&
                        o.mTileSpecs[static_cast<size_t>(s)].mView
                    ? o.mTileSpecs[static_cast<size_t>(s)].mView
                    : o.mFlatSpec.mView;
            VkDescriptorImageInfo tileSpecInfo = {o.mBumpSampler, tileSpecView,
                                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo dummyInfo = {o.mTileSampler, o.mDummy.mView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo waterInfo = {o.mWaterSampler, o.mWaterSpec.mView,
                                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo farInfo = {o.mShadowSampler, o.mFarView ? o.mFarView : o.mDummy.mView,
                                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo nearInfo = {o.mShadowSampler, o.mNearView ? o.mNearView : o.mDummy.mView,
                                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo lampShadowInfo = {o.mShadowSampler, o.mLampShadowView ? o.mLampShadowView : o.mDummy.mView,
                                                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo shadowDummyInfo = {o.mShadowSampler, o.mDummy.mView,
                                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            // V4 part 0: the water mirror the reflection shot left in the persistent target.
            VkDescriptorImageInfo reflectionInfo = {o.mShadowSampler, o.mDummy.mView,
                                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            if (params.mWithReflection && !params.mReflectionMode && sReflectView)
            {
                reflectionInfo = {sReflectSampler, sReflectView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            }
            // Turn 292: the ambient occlusion volumes, with the 1x1x1 zero volume standing in when AO is off.
            VkDescriptorImageInfo aoSidesInfo = {sAoCache.mSampler,
                                                 sAoCache.mHasVolumes ? sAoCache.mSides.mView : sAoCache.mDummy.mView,
                                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo aoUpInfo = {sAoCache.mSampler,
                                              sAoCache.mHasVolumes ? sAoCache.mUp.mView : sAoCache.mDummy.mView,
                                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet writes[13] = {};
            writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[0].dstSet = o.mWorldSets[static_cast<size_t>(s)];
            writes[0].dstBinding = 0;
            writes[0].descriptorCount = 1;
            writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[0].pBufferInfo = &frameInfo;
            for (int b = 1; b <= 6; b++)
            {
                writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[b].dstSet = o.mWorldSets[static_cast<size_t>(s)];
                writes[b].dstBinding = static_cast<unsigned int>(b);
                writes[b].descriptorCount = 1;
                writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                const VkDescriptorImageInfo* pImageInfo = &dummyInfo;
                if (b == 1)
                {
                    pImageInfo = &tileInfo;
                }
                else if (b == 2)
                {
                    pImageInfo = &farInfo;
                }
                else if (b == 3)
                {
                    pImageInfo = &nearInfo;
                }
                else if (b == 4)
                {
                    pImageInfo = &lampShadowInfo;
                }
                else if (b == 5)
                {
                    pImageInfo = &waterInfo;
                }
                else if (b == 6)
                {
                    pImageInfo = &reflectionInfo;
                }
                writes[b].pImageInfo = pImageInfo;
            }
            writes[7].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[7].dstSet = o.mWorldSets[static_cast<size_t>(s)];
            writes[7].dstBinding = 7;
            writes[7].descriptorCount = 1;
            writes[7].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[7].pBufferInfo = &dynInfo;
            writes[8].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[8].dstSet = o.mWorldSets[static_cast<size_t>(s)];
            writes[8].dstBinding = 8;
            writes[8].descriptorCount = 1;
            writes[8].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[8].pBufferInfo = &lampInfo;
            for (int b = 9; b <= 12; b++)
            {
                writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[b].dstSet = o.mWorldSets[static_cast<size_t>(s)];
                writes[b].dstBinding = static_cast<unsigned int>(b);
                writes[b].descriptorCount = 1;
                writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                writes[b].pImageInfo =
                    b == 9 ? &aoSidesInfo : (b == 10 ? &aoUpInfo : (b == 11 ? &tileNormalInfo : &tileSpecInfo));
            }
            sVk.vkUpdateDescriptorSets(sDevice, 13, writes, 0, nullptr);
            if (!o.mShadowSets[static_cast<size_t>(s)])
            {
                continue;
            }
            // The shadow pass reads the frame block through the dynamic descriptor and only samples the tile (alpha
            // test); the maps and the reflection are never read in a depth pass, so they bind the dummy.
            VkWriteDescriptorSet shadowWrites[13] = {};
            shadowWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            shadowWrites[0].dstSet = o.mShadowSets[static_cast<size_t>(s)];
            shadowWrites[0].dstBinding = 0;
            shadowWrites[0].descriptorCount = 1;
            shadowWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            shadowWrites[0].pBufferInfo = &shadowFrameInfo;
            for (int b = 1; b <= 6; b++)
            {
                shadowWrites[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                shadowWrites[b].dstSet = o.mShadowSets[static_cast<size_t>(s)];
                shadowWrites[b].dstBinding = static_cast<unsigned int>(b);
                shadowWrites[b].descriptorCount = 1;
                shadowWrites[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                shadowWrites[b].pImageInfo = b == 1 ? &tileInfo : &shadowDummyInfo;
            }
            shadowWrites[7].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            shadowWrites[7].dstSet = o.mShadowSets[static_cast<size_t>(s)];
            shadowWrites[7].dstBinding = 7;
            shadowWrites[7].descriptorCount = 1;
            shadowWrites[7].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            shadowWrites[7].pBufferInfo = &dynInfo;
            shadowWrites[8].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            shadowWrites[8].dstSet = o.mShadowSets[static_cast<size_t>(s)];
            shadowWrites[8].dstBinding = 8;
            shadowWrites[8].descriptorCount = 1;
            shadowWrites[8].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            shadowWrites[8].pBufferInfo = &lampInfo;
            for (int b = 9; b <= 12; b++)
            {
                shadowWrites[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                shadowWrites[b].dstSet = o.mShadowSets[static_cast<size_t>(s)];
                shadowWrites[b].dstBinding = static_cast<unsigned int>(b);
                shadowWrites[b].descriptorCount = 1;
                shadowWrites[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                shadowWrites[b].pImageInfo =
                    b == 9 ? &aoSidesInfo : (b == 10 ? &aoUpInfo : (b == 11 ? &shadowNormalInfo : &shadowDummyInfo));
            }
            sVk.vkUpdateDescriptorSets(sDevice, 13, shadowWrites, 0, nullptr);
        }
    }
    for (int s = 0; s < modelSetCount; s++)
    {
        const std::array<int, PortVkModels::kTextureSlots>& texKey = modelGroupKeys[static_cast<size_t>(s)];
        auto modelTextureInfo = [&](int textureIndex, VkSampler defaultSampler) {
            VkDescriptorImageInfo info = {defaultSampler, o.mDummy.mView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            if (textureIndex >= 0 && static_cast<size_t>(textureIndex) < o.mModelTextures.size())
            {
                const PortVkModels::TextureView view = PortVkModels::GetTexture(textureIndex);
                VkSampler sampler = o.mShadowSampler;
                if (view.mFilter == PortVkModels::kLinearMips)
                {
                    sampler = o.mModelLinearSampler;
                }
                else if (view.mFilter == PortVkModels::kSpriteMips)
                {
                    sampler = o.mModelSpriteSampler;
                }
                else if (view.mFilter == PortVkModels::kDetailRepeat)
                {
                    sampler = o.mModelRepeatSampler;
                }
                info = {sampler, o.mModelTextures[static_cast<size_t>(textureIndex)].mView,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            }
            return info;
        };
        const VkDescriptorImageInfo sheetInfo = modelTextureInfo(texKey[0], o.mShadowSampler);
        VkDescriptorImageInfo waterInfo = {o.mWaterSampler, o.mWaterSpec.mView,
                                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo farInfo = {o.mShadowSampler, o.mFarView ? o.mFarView : o.mDummy.mView,
                                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo nearInfo = {o.mShadowSampler, o.mNearView ? o.mNearView : o.mDummy.mView,
                                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo lampShadowInfo = {o.mShadowSampler,
                                                o.mLampShadowView ? o.mLampShadowView : o.mDummy.mView,
                                                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo reflectionInfo = {o.mShadowSampler, o.mDummy.mView,
                                                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet writes[16] = {};
        auto addBuffer = [&](int index, int binding, VkDescriptorType type, const VkDescriptorBufferInfo* pInfo) {
            writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[index].dstSet = modelSets[static_cast<size_t>(s)];
            writes[index].dstBinding = static_cast<unsigned int>(binding);
            writes[index].descriptorCount = 1;
            writes[index].descriptorType = type;
            writes[index].pBufferInfo = pInfo;
        };
        auto addImage = [&](int index, int binding, const VkDescriptorImageInfo* pInfo) {
            writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[index].dstSet = modelSets[static_cast<size_t>(s)];
            writes[index].dstBinding = static_cast<unsigned int>(binding);
            writes[index].descriptorCount = 1;
            writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[index].pImageInfo = pInfo;
        };
        addBuffer(0, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &frameInfo);
        addImage(1, 1, &sheetInfo);
        addImage(2, 2, &farInfo);
        addImage(3, 3, &nearInfo);
        addImage(4, 4, &lampShadowInfo);
        addImage(5, 5, &waterInfo);
        addImage(6, 6, &reflectionInfo);
        addBuffer(7, 7, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &dynInfo);
        addBuffer(8, 8, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &lampInfo);
        const VkDescriptorImageInfo rimInfo = modelTextureInfo(texKey[1], o.mShadowSampler);
        const VkDescriptorImageInfo endInfo = modelTextureInfo(texKey[2], o.mShadowSampler);
        const VkDescriptorImageInfo classInfo = modelTextureInfo(texKey[3], o.mShadowSampler);
        const VkDescriptorImageInfo detailInfo = modelTextureInfo(texKey[4], o.mShadowSampler);
        addImage(9, 9, &rimInfo);
        addImage(10, 10, &endInfo);
        addImage(11, 11, &classInfo);
        addImage(12, 12, &detailInfo);
        addBuffer(13, 13, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, &modelFrameInfo);
        // Turn 593: binding 14 is the soft-particle depth (only the sprite program reads it); the model shader does
        // not declare it, the write keeps every set under this layout complete.
        const VkDescriptorImageInfo softInfo = {o.mShadowSampler, o.mPrevDepthView ? o.mPrevDepthView : o.mDummy.mView,
                                                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        addImage(14, 14, &softInfo);
        // Turn 717: the skinning matrices at binding 15 (dynamic — the draw picks its pose's block).
        const VkDescriptorBufferInfo boneInfo = {o.mModelBoneBuffer, 0,
                                                 static_cast<unsigned int>(sizeof(PortVkModels::BoneBlock))};
        addBuffer(15, 15, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, &boneInfo);
        sVk.vkUpdateDescriptorSets(sDevice, 16, writes, 0, nullptr);
    }
    // A pass set sampling one texture at binding 1 (dummy everywhere else), for the depth passes' casters: the
    // shadow-pass fragment only reads the sheet (the foliage cut-out / the sprite silhouette's alpha).
    auto writeTexturePassSet = [&](VkDescriptorSet set, int textureIndex, const VkDescriptorBufferInfo* pFrame,
                                   const VkDescriptorBufferInfo* pDynamic) {
        VkDescriptorImageInfo sheetInfo = {o.mShadowSampler, o.mDummy.mView,
                                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        if (textureIndex >= 0 && static_cast<size_t>(textureIndex) < o.mModelTextures.size())
        {
            const PortVkModels::TextureView view = PortVkModels::GetTexture(textureIndex);
            VkSampler sampler = o.mShadowSampler;
            if (view.mFilter == PortVkModels::kLinearMips || view.mFilter == PortVkModels::kLinear)
            {
                sampler = o.mModelLinearSampler;
            }
            else if (view.mFilter == PortVkModels::kSpriteMips)
            {
                sampler = o.mModelSpriteSampler;
            }
            else if (view.mFilter == PortVkModels::kDetailRepeat)
            {
                sampler = o.mModelRepeatSampler;
            }
            sheetInfo = {sampler, o.mModelTextures[static_cast<size_t>(textureIndex)].mView,
                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        }
        // The casters are drawn into the shadow maps, which their shader declares and does not read (turn 1086).
        const VkDescriptorImageInfo farInfo = {o.mShadowSampler, o.mDummy.mView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo nearInfo = farInfo;
        const VkDescriptorImageInfo lampShadowInfo = farInfo;
        VkDescriptorImageInfo waterInfo = {o.mWaterSampler, o.mWaterSpec.mView,
                                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo dummyInfo = {o.mShadowSampler, o.mDummy.mView,
                                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        // Turn 593: a caster sprite draw uses the sprite shader, which declares the soft-particle depth at binding 14:
        // not read either (turn 1086: the image has no layout yet when a shot's first shadow pass runs).
        const VkDescriptorImageInfo softInfo = farInfo;
        // Turn 717: binding 15 is the shot's bone blocks, shared by every caster set (a skinned caster picks its
        // pose's block with the second dynamic offset).
        const VkDescriptorBufferInfo passBoneInfo = {o.mModelBoneBuffer, 0,
                                                     static_cast<unsigned int>(sizeof(PortVkModels::BoneBlock))};
        VkWriteDescriptorSet writes[16] = {};
        auto addBuffer = [&](int index, int binding, VkDescriptorType type, const VkDescriptorBufferInfo* pInfo) {
            writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[index].dstSet = set;
            writes[index].dstBinding = static_cast<unsigned int>(binding);
            writes[index].descriptorCount = 1;
            writes[index].descriptorType = type;
            writes[index].pBufferInfo = pInfo;
        };
        auto addImage = [&](int index, int binding, const VkDescriptorImageInfo* pInfo) {
            writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[index].dstSet = set;
            writes[index].dstBinding = static_cast<unsigned int>(binding);
            writes[index].descriptorCount = 1;
            writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[index].pImageInfo = pInfo;
        };
        addBuffer(0, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, pFrame);
        addImage(1, 1, &sheetInfo);
        addImage(2, 2, &farInfo);
        addImage(3, 3, &nearInfo);
        addImage(4, 4, &lampShadowInfo);
        addImage(5, 5, &waterInfo);
        addImage(6, 6, &dummyInfo);
        addBuffer(7, 7, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &dynInfo);
        addBuffer(8, 8, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &lampInfo);
        addImage(9, 9, &dummyInfo);
        addImage(10, 10, &dummyInfo);
        addImage(11, 11, &dummyInfo);
        addImage(12, 12, &dummyInfo);
        addBuffer(13, 13, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, pDynamic);
        addImage(14, 14, &softInfo);
        addBuffer(15, 15, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, &passBoneInfo);
        sVk.vkUpdateDescriptorSets(sDevice, 16, writes, 0, nullptr);
    };
    {
        // Turn 657: per shadow pass slice — the slice's own frame rows are the light projection the casters of that
        // pass are drawn with (binding 0 is a plain uniform buffer, so the slice is the descriptor's own offset).
        const VkDescriptorBufferInfo casterModelFrameInfo = {o.mCasterModelBuffer, 0,
                                                             static_cast<unsigned int>(sizeof(PortVkModels::Block))};
        const VkDescriptorBufferInfo casterSpriteFrameInfo = {o.mCasterSpriteBuffer, 0, kSpriteBlockBytes};
        for (int pass = 0; pass < casterPassCount; pass++)
        {
            const VkDescriptorBufferInfo passFrameInfo = {o.mShadowFrameBuffer,
                                                          static_cast<VkDeviceSize>(pass) * kShadowSlice,
                                                          static_cast<VkDeviceSize>(sizeof(params.mFrame))};
            for (int s = 0; s < casterModelSetCount; s++)
            {
                writeTexturePassSet(casterModelSets[static_cast<size_t>(pass * casterModelSetCount + s)],
                                    static_cast<int>(casterModelTextures[static_cast<size_t>(s)]),
                                    &passFrameInfo, &casterModelFrameInfo);
            }
            for (int s = 0; s < casterSpriteSetCount; s++)
            {
                writeTexturePassSet(casterSpriteSets[static_cast<size_t>(pass * casterSpriteSetCount + s)],
                                    static_cast<int>(casterSpriteTextures[static_cast<size_t>(s)]),
                                    &passFrameInfo, &casterSpriteFrameInfo);
            }
        }
    }
    // Turn 345: the card sets under the shadow layout — the frame block through the dynamic descriptor (the pass's
    // slice offset), the card's own texture at binding 1 (the alpha test), the dummy everywhere else the depth pass
    // never samples.
    if (casterCardSetCount > 0)
    {
        const VkDescriptorBufferInfo cardFrameInfo = {o.mShadowFrameBuffer, 0,
                                                      static_cast<unsigned int>(sizeof(params.mFrame))};
        const VkDescriptorBufferInfo cardDynInfo = {o.mDynBuffer, 0, dynBytes};
        const VkDescriptorBufferInfo cardLampInfo = {o.mLampBuffer, 0, lampBytes};
        VkDescriptorImageInfo cardDummyInfo = {o.mTileSampler, o.mDummy.mView,
                                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo cardAoSidesInfo = {sAoCache.mSampler,
                                                 sAoCache.mHasVolumes ? sAoCache.mSides.mView : sAoCache.mDummy.mView,
                                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo cardAoUpInfo = {sAoCache.mSampler,
                                              sAoCache.mHasVolumes ? sAoCache.mUp.mView : sAoCache.mDummy.mView,
                                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        for (int s = 0; s < casterCardSetCount; s++)
        {
            const WorldTexture& cardTexture = o.mModelTextures[static_cast<size_t>(
                casterCardTextures[static_cast<size_t>(s)])];
            VkDescriptorImageInfo cardInfo = {o.mTileSampler, cardTexture.mView,
                                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet writes[12] = {};
            writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[0].dstSet = casterCardSets[static_cast<size_t>(s)];
            writes[0].dstBinding = 0;
            writes[0].descriptorCount = 1;
            writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            writes[0].pBufferInfo = &cardFrameInfo;
            for (int b = 1; b <= 6; b++)
            {
                writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[b].dstSet = casterCardSets[static_cast<size_t>(s)];
                writes[b].dstBinding = static_cast<unsigned int>(b);
                writes[b].descriptorCount = 1;
                writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                writes[b].pImageInfo = b == 1 ? &cardInfo : &cardDummyInfo;
            }
            writes[7].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[7].dstSet = casterCardSets[static_cast<size_t>(s)];
            writes[7].dstBinding = 7;
            writes[7].descriptorCount = 1;
            writes[7].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[7].pBufferInfo = &cardDynInfo;
            writes[8].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[8].dstSet = casterCardSets[static_cast<size_t>(s)];
            writes[8].dstBinding = 8;
            writes[8].descriptorCount = 1;
            writes[8].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[8].pBufferInfo = &cardLampInfo;
            writes[9].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[9].dstSet = casterCardSets[static_cast<size_t>(s)];
            writes[9].dstBinding = 9;
            writes[9].descriptorCount = 1;
            writes[9].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[9].pImageInfo = &cardAoSidesInfo;
            writes[10].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[10].dstSet = casterCardSets[static_cast<size_t>(s)];
            writes[10].dstBinding = 10;
            writes[10].descriptorCount = 1;
            writes[10].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[10].pImageInfo = &cardAoUpInfo;
            writes[11].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[11].dstSet = casterCardSets[static_cast<size_t>(s)];
            writes[11].dstBinding = 11;
            writes[11].descriptorCount = 1;
            writes[11].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[11].pImageInfo = &cardDummyInfo;
            sVk.vkUpdateDescriptorSets(sDevice, 12, writes, 0, nullptr);
        }
    }
    // The sprite program's sets: binding 1 is the quad texture, the shadow maps, water spec, reflection, the light
    // tables and binding 13 the SpriteFrame slice; the model-only strips (9..12) bind the dummy.
    if (spriteSetCount > 0)
    {
        VkDescriptorBufferInfo spriteFrameInfo = {o.mSpriteBuffer, 0, kSpriteBlockBytes};
        for (int s = 0; s < spriteSetCount; s++)
        {
            const int textureIndex = static_cast<int>(spriteTextures[static_cast<size_t>(s)]);
            VkDescriptorImageInfo sheetInfo = {o.mShadowSampler, o.mDummy.mView,
                                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            if (textureIndex >= 0 && static_cast<size_t>(textureIndex) < o.mModelTextures.size())
            {
                const PortVkModels::TextureView view = PortVkModels::GetTexture(textureIndex);
                VkSampler sampler = o.mShadowSampler;
                if (view.mFilter == PortVkModels::kLinearMips || view.mFilter == PortVkModels::kLinear)
                {
                    sampler = o.mModelLinearSampler;
                }
                else if (view.mFilter == PortVkModels::kSpriteMips)
                {
                    sampler = o.mModelSpriteSampler;
                }
                else if (view.mFilter == PortVkModels::kDetailRepeat)
                {
                    sampler = o.mModelRepeatSampler;
                }
                sheetInfo = {sampler, o.mModelTextures[static_cast<size_t>(textureIndex)].mView,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            }
            VkDescriptorImageInfo farInfo = {o.mShadowSampler, o.mFarView ? o.mFarView : o.mDummy.mView,
                                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo nearInfo = {o.mShadowSampler, o.mNearView ? o.mNearView : o.mDummy.mView,
                                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo lampShadowInfo = {o.mShadowSampler,
                                                    o.mLampShadowView ? o.mLampShadowView : o.mDummy.mView,
                                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo waterInfo = {o.mWaterSampler, o.mWaterSpec.mView,
                                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo reflectionInfo = {o.mShadowSampler, o.mDummy.mView,
                                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo dummyInfo = {o.mShadowSampler, o.mDummy.mView,
                                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            // Turn 593: the soft-particle depth (binding 14): the previous shot's depth attachment.
            VkDescriptorImageInfo softInfo = {o.mShadowSampler, o.mPrevDepthView ? o.mPrevDepthView : o.mDummy.mView,
                                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            // Turn 717: binding 15 (the skinning matrices) is part of the model set layout the sprite sets share; the
            // sprite program does not read it, the write keeps the set complete.
            const VkDescriptorBufferInfo spriteBoneInfo = {o.mModelBoneBuffer, 0,
                                                           static_cast<unsigned int>(sizeof(PortVkModels::BoneBlock))};
            VkWriteDescriptorSet writes[16] = {};
            auto addBuffer = [&](int index, int binding, VkDescriptorType type, const VkDescriptorBufferInfo* pInfo) {
                writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[index].dstSet = spriteSets[static_cast<size_t>(s)];
                writes[index].dstBinding = static_cast<unsigned int>(binding);
                writes[index].descriptorCount = 1;
                writes[index].descriptorType = type;
                writes[index].pBufferInfo = pInfo;
            };
            auto addImage = [&](int index, int binding, const VkDescriptorImageInfo* pInfo) {
                writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[index].dstSet = spriteSets[static_cast<size_t>(s)];
                writes[index].dstBinding = static_cast<unsigned int>(binding);
                writes[index].descriptorCount = 1;
                writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                writes[index].pImageInfo = pInfo;
            };
            addBuffer(0, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &frameInfo);
            addImage(1, 1, &sheetInfo);
            addImage(2, 2, &farInfo);
            addImage(3, 3, &nearInfo);
            addImage(4, 4, &lampShadowInfo);
            addImage(5, 5, &waterInfo);
            addImage(6, 6, &reflectionInfo);
            addBuffer(7, 7, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &dynInfo);
            addBuffer(8, 8, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &lampInfo);
            addImage(9, 9, &dummyInfo);
            addImage(10, 10, &dummyInfo);
            addImage(11, 11, &dummyInfo);
            addImage(12, 12, &dummyInfo);
            addBuffer(13, 13, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, &spriteFrameInfo);
            addImage(14, 14, &softInfo);
            addBuffer(15, 15, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, &spriteBoneInfo);
            sVk.vkUpdateDescriptorSets(sDevice, 16, writes, 0, nullptr);
        }
    }

    const unsigned int readbackBytes = static_cast<unsigned int>(outWidth) * static_cast<unsigned int>(outHeight) * 4u;
    if ((!o.mReadback || o.mReadbackCapacity < readbackBytes) &&
        !CreateReadback(readbackBytes, &o.mReadback, &o.mReadbackMemory))
    {
        Log("world readback buffer failed");
        return false;
    }
    o.mReadbackCapacity = readbackBytes;
    if (!o.mCommands)
    {
        VkCommandBufferAllocateInfo commandInfo = {};
        commandInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        commandInfo.commandPool = sPool;
        commandInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        commandInfo.commandBufferCount = 1;
        if (sVk.vkAllocateCommandBuffers(sDevice, &commandInfo, &o.mCommands) != VK_SUCCESS)
        {
            Log("world command buffer failed");
            return false;
        }
    }
    stamp("sets+textures");
    // REG2_3D_VULKANFRAMEDBG: the shot's three parts — building the pipelines and descriptor sets, the GPU work, the
    // readback — so the next optimisation is picked from numbers (V5's persistent pipelines are the build term).
    const auto buildDone = std::chrono::steady_clock::now();
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    sVk.vkResetCommandBuffer(o.mCommands, 0);
    sVk.vkBeginCommandBuffer(o.mCommands, &beginInfo);
    // Turn 1217: the card may still be at the last frame, whose targets, shadow maps and history this one goes on with.
    {
        VkMemoryBarrier after = {};
        after.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        after.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        after.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        sVk.vkCmdPipelineBarrier(o.mCommands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &after, 0,
                                 nullptr, 0, nullptr);
    }
    if (sShadowCache.mValid && !sShadowCache.mLaidOut)
    {
        // Turn 1086: the shaders name every map, also one that no light has been drawn into yet.
        for (VkImage map : {sShadowCache.mFarImage, sShadowCache.mNearImage, sShadowCache.mLampImage})
        {
            if (map)
            {
                CmdTransition(o.mCommands, map, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED,
                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_SHADER_READ_BIT);
            }
        }
        sShadowCache.mLaidOut = true;
    }
    // Turn 479: REG2_3D_VKGPU=1 — GPU timestamps around the stages of the shot (a no-op without the switch).
    // 0 start, 1 after the shadow passes, 2 after sky+world, 3 after models+sprite cards, 4 after the post pass,
    // 5 after the readback copy, 6 between the light gather and the post pass itself.
    auto gpuStamp = [&](int index) {
        if (sGpuTimeOn && sGpuPool && index < kGpuStamps)
        {
            sVk.vkCmdWriteTimestamp(o.mCommands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, sGpuPool,
                                    static_cast<uint32_t>(index));
        }
    };
    if (sGpuTimeOn && sGpuPool)
    {
        sVk.vkCmdResetQueryPool(o.mCommands, sGpuPool, 0, static_cast<uint32_t>(kGpuStamps));
    }
    gpuStamp(0);
    const int eyeShot = sEyeClock.Begin(o.mCommands);

    // Upload the textures first (staging copy + mip chain), then render. The cached world textures were uploaded by
    // the shot that built them; their staging buffers are freed once it finished.
    if (freshTiles)
    {
        for (int i = 0; i < tileCount; i++)
        {
            RecordWorldTextureUpload(o.mCommands, &o.mTiles[static_cast<size_t>(i)]);
            if (static_cast<size_t>(i) < o.mTileNormals.size() && o.mTileNormals[static_cast<size_t>(i)].mView)
            {
                RecordWorldTextureUpload(o.mCommands, &o.mTileNormals[static_cast<size_t>(i)]);
            }
            if (static_cast<size_t>(i) < o.mTileSpecs.size() && o.mTileSpecs[static_cast<size_t>(i)].mView)
            {
                RecordWorldTextureUpload(o.mCommands, &o.mTileSpecs[static_cast<size_t>(i)]);
            }
        }
        RecordWorldTextureUpload(o.mCommands, &o.mFlatNormal);
        RecordWorldTextureUpload(o.mCommands, &o.mFlatSpec);
        RecordWorldTextureUpload(o.mCommands, &o.mDummy);
        RecordWorldTextureUpload(o.mCommands, &o.mWaterSpec);
    }
    if (sAoCache.mFresh)
    {
        if (sAoCache.mPart[2] == 0)
        {
            RecordAoVolumeUpload(o.mCommands, &sAoCache.mDummy);
        }
        if (sAoCache.mHasVolumes)
        {
            RecordAoVolumeUpload(o.mCommands, &sAoCache.mSides, sAoCache.mPart);
            RecordAoVolumeUpload(o.mCommands, &sAoCache.mUp, sAoCache.mPart);
        }
    }
    for (size_t i = 0; i < o.mModelTextures.size(); i++)
    {
        // A cached texture was uploaded by the shot that built it; only a fresh one has a staging buffer.
        if (o.mModelTextures[i].mStaging)
        {
            RecordWorldTextureUpload(o.mCommands, &o.mModelTextures[i]);
        }
    }

    // V3: the shadow maps before the colour pass — depth-only draws of the same world batches: the sun's far and
    // near maps and each active lamp's atlas tile. Only the world casts; models join with the model pass. The batches
    // drawn across all passes are counted for REG2_3D_VULKANFRAMEDBG (turn 332: the lamp cull took this from 16 × the
    // whole level to the batches each pool reaches).
    if (o.mShadowRenderPass && !shadowReuse)
    {
        int shadowBatches = 0;
        // Set 1, the clouds', for a caster with a fragment stage: that stage names their map, though a depth pass never
        // reads it. Bound again with the pipeline, as the world's and the bodies' layouts differ in set 0.
        o.mClouds.LayOut(o.mCommands);
        auto bindCloudSet = [&](VkPipelineLayout layout) {
            sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &o.mClouds.mReadSet,
                                        0, nullptr);
        };
        auto recordShadowDraws = [&](VkPipeline pipeline, int slice, float shadowPassValue, const float* pCentre,
                                     float reach, bool cull) {
            // Turn 1089: a caster without holes needs no fragment stage at all.
            const VkPipeline solid = pipeline == o.mShadowLampPipeline ? o.mShadowLampSolid : o.mShadowSunSolid;
            VkPipeline boundPipeline = VK_NULL_HANDLE;
            auto bindShadowPipeline = [&](VkPipeline wanted) {
                if (wanted != boundPipeline)
                {
                    boundPipeline = wanted;
                    sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, wanted);
                    if (wanted != solid)
                    {
                        bindCloudSet(o.mShadowLayout);
                    }
                }
            };
            if (o.mVertexBuffer)
            {
                VkDeviceSize vertexOffset = 0;
                sVk.vkCmdBindVertexBuffers(o.mCommands, 0, 1, &o.mVertexBuffer, &vertexOffset);
            }
            // Turn 476: an opaque batch never reads its tile in a depth pass (the world fragment shader's shadow
            // branch samples only under uAlphaTest), so every opaque batch of the pass shares the dummy tile's
            // descriptor set and one push constant, and only the cut-out batches bind their own tile. That turns
            // three commands a batch into one draw for most of the ~1 300 near-cascade batches a frame.
            const uint32_t dynamicOffset = static_cast<uint32_t>(slice) * kShadowSlice;
            const VkDescriptorSet opaqueSet = o.mShadowSets[static_cast<size_t>(tileCount)];
            VkDescriptorSet boundSet = VK_NULL_HANDLE;
            float boundAlpha = -1.0f;
            auto bindShadowState = [&](VkDescriptorSet set, float alphaTest) {
                if (set != boundSet)
                {
                    boundSet = set;
                    sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mShadowLayout, 0, 1,
                                                &set, 1, &dynamicOffset);
                }
                if (alphaTest != boundAlpha)
                {
                    boundAlpha = alphaTest;
                    WorldPush push = {};
                    push.mAlphaTest = alphaTest;
                    push.mShadowPass = shadowPassValue;
                    sVk.vkCmdPushConstants(o.mCommands, o.mShadowLayout,
                                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push),
                                           &push);
                }
            };
            // Turn 612: no bake-added face casts a shadow in the top-down 3D frame (the game's 2D picture).
            const char* pNoBakeVkS = getenv("REG2_3D_NOBAKE");
            const bool bakeHiddenVkS = pNoBakeVkS != nullptr && *pNoBakeVkS != '\0' && atoi(pNoBakeVkS) != 0;
            const bool topDownShadow =
                (PortPass3D::TopDownFrame() && getenv("REG2_3D_TOPDOWNBAKE") == nullptr) || bakeHiddenVkS;
            // Turn 871: the cluster gate first: a cluster whose whole box is out of the pass's reach drops its
            // batches in one test (the rule keeps every batch this pass's own centre test would keep: reach + the
            // cluster's diagonal covers reach + the batch's radius).
            const bool clusterShadow = cull && !PortWorld3D::ClusterGatesOff();
            if (clusterShadow)
            {
                PortWorld3D::PrepareShadowClustersSphere(pCentre, reach);
            }
            for (int i = 0; i < batchCount; i++)
            {
                const PortWorld3D::VulkanBatch& batch = batches[static_cast<size_t>(i)];
                if (batch.mVertexCount <= 0 || (topDownShadow && batch.mBake))
                {
                    continue;
                }
                if (cull)
                {
                    if (clusterShadow && !PortWorld3D::BatchInShadowCluster(i))
                    {
                        continue;
                    }
                    // The GL path's own cull (world3d.cpp Draw): the batch's centre must lie inside the map's box
                    // plus the 8-cell margin plus the batch's own radius. Turn 343: it was the nearest point of the
                    // box against the reach alone, which dropped whole batches at the edge of the top-down view's
                    // 32-cell box that the GL pass drew (a square missing from the 2D shadow map).
                    const float dx = batch.mCentre[0] - pCentre[0];
                    const float dy = batch.mCentre[1] - pCentre[1];
                    const float dz = batch.mCentre[2] - pCentre[2];
                    const float batchReach = reach + batch.mRadius;
                    if (dx * dx + dy * dy + dz * dz > batchReach * batchReach)
                    {
                        continue;
                    }
                }
                if (batch.mAlpha)
                {
                    // A flat-colour draw (the fallback floor) has no tile; the dummy stands in.
                    VkDescriptorSet set = o.mShadowSets[static_cast<size_t>(
                        batch.mTexture >= 0 && batch.mTexture < tileCount ? batch.mTexture : tileCount)];
                    if (!set)
                    {
                        continue;
                    }
                    bindShadowPipeline(pipeline);
                    bindShadowState(set, 1.0f);
                }
                else
                {
                    if (!opaqueSet)
                    {
                        continue;
                    }
                    bindShadowPipeline(solid);
                    bindShadowState(opaqueSet, 0.0f);
                }
                sVk.vkCmdDraw(o.mCommands, static_cast<unsigned int>(batch.mVertexCount), 1,
                              batchFirst[static_cast<size_t>(i)], 0);
                shadowBatches++;
            }
        };
        auto beginShadowPass = [&](VkFramebuffer framebuffer, int rx, int ry, int rw, int rh,
                                   VkRenderPass renderPass = VK_NULL_HANDLE) {
            VkClearValue depthClear = {};
            depthClear.depthStencil.depth = 1.0f;
            VkRenderPassBeginInfo pass = {};
            pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
            pass.renderPass = renderPass ? renderPass : o.mShadowRenderPass;
            pass.framebuffer = framebuffer;
            pass.renderArea.offset.x = rx;
            pass.renderArea.offset.y = ry;
            pass.renderArea.extent.width = static_cast<unsigned int>(rw);
            pass.renderArea.extent.height = static_cast<unsigned int>(rh);
            pass.clearValueCount = 1;
            pass.pClearValues = &depthClear;
            sVk.vkCmdBeginRenderPass(o.mCommands, &pass, VK_SUBPASS_CONTENTS_INLINE);
            VkViewport shadowViewport = {};
            shadowViewport.x = static_cast<float>(rx);
            shadowViewport.y = static_cast<float>(ry);
            shadowViewport.width = static_cast<float>(rw);
            shadowViewport.height = static_cast<float>(rh);
            shadowViewport.maxDepth = 1.0f;
            sVk.vkCmdSetViewport(o.mCommands, 0, 1, &shadowViewport);
            VkRect2D shadowScissor = {};
            shadowScissor.offset.x = rx;
            shadowScissor.offset.y = ry;
            shadowScissor.extent.width = static_cast<unsigned int>(rw);
            shadowScissor.extent.height = static_cast<unsigned int>(rh);
            sVk.vkCmdSetScissor(o.mCommands, 0, 1, &shadowScissor);
        };
        auto barrierToDrawn = [&](VkImage image, VkImageLayout oldLayout) {
            CmdTransition(o.mCommands, image, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, oldLayout,
                          VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                          VK_ACCESS_SHADER_READ_BIT,
                          VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                          VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        };
        auto barrierToSampled = [&](VkImage image) {
            VkImageMemoryBarrier imageBarrier = {};
            imageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            imageBarrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            imageBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            imageBarrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            imageBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            imageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            imageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            imageBarrier.image = image;
            imageBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            imageBarrier.subresourceRange.levelCount = 1;
            imageBarrier.subresourceRange.layerCount = 1;
            sVk.vkCmdPipelineBarrier(o.mCommands, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                                     &imageBarrier);
        };
        // V3: the depth passes' casters — the models and sprite cards captured from the GL shadow passes. The GL
        // depth pass draws the sprite cards first, then the models; `pass` is 0 far sun, 1 near sun, 2 + lamp slot.
        auto recordCasters = [&](int pass, int slice) {
            if (o.mCasterSpritePipeline && casterSpriteSetCount > 0 && o.mSpriteVertexBuffer)
            {
                bool bound = false;
                int dbgSprites = 0;
                for (int i = 0; i < casterSpriteCount; i++)
                {
                    const PortVkModels::SpriteDraw* pDraw = PortVkModels::GetCasterSpriteDraw(i);
                    if (!pDraw || pDraw->mPass != pass || casterSpriteGroupOfDraw[static_cast<size_t>(i)] < 0)
                    {
                        continue;
                    }
                    dbgSprites++;
                    if (!bound)
                    {
                        bound = true;
                        sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mCasterSpritePipeline);
                        bindCloudSet(o.mModelLayout);
                        VkDeviceSize quadOffset = 0;
                        sVk.vkCmdBindVertexBuffers(o.mCommands, 0, 1, &o.mSpriteVertexBuffer, &quadOffset);
                    }
                    VkDescriptorSet set = casterSpriteSets[static_cast<size_t>(
                        slice * casterSpriteSetCount + casterSpriteGroupOfDraw[static_cast<size_t>(i)])];
                    const uint32_t dynamicOffsets[2] = {static_cast<uint32_t>(i) * kSpriteSlice, 0u};
                    sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mModelLayout, 0, 1,
                                                &set, 2, dynamicOffsets);
                    sVk.vkCmdDraw(o.mCommands, 6, 1, 0, 0);
                }
                if (getenv("REG2_3D_VKCASTDBG"))
                {
                    fprintf(stderr, "[vk3d] casters pass %d: %d of %d sprite cards, %d sets\n", pass, dbgSprites,
                            casterSpriteCount, casterSpriteSetCount);
                }
            }
            // Turn 345: the top-down sprite cards — the world's depth pipeline on the card quads, the pass's frame
            // slice as the dynamic offset, alpha test on (the sprite's own silhouette).
            if (casterCardSetCount > 0 && o.mCasterCardBuffer && slice >= 0)
            {
                const VkPipeline cardPipeline = pass < 2 ? o.mShadowSunPipeline : o.mShadowLampPipeline;
                bool bound = false;
                int dbgCards = 0;
                for (int i = 0; i < casterCardCount; i++)
                {
                    const PortVkModels::CardDraw* pCard = PortVkModels::GetCasterCardDraw(i);
                    if (!pCard || pCard->mPass != pass || casterCardGroupOfDraw[static_cast<size_t>(i)] < 0)
                    {
                        continue;
                    }
                    if (!bound)
                    {
                        bound = true;
                        sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, cardPipeline);
                        bindCloudSet(o.mShadowLayout);
                        VkDeviceSize cardOffset = 0;
                        sVk.vkCmdBindVertexBuffers(o.mCommands, 0, 1, &o.mCasterCardBuffer, &cardOffset);
                    }
                    VkDescriptorSet set =
                        casterCardSets[static_cast<size_t>(casterCardGroupOfDraw[static_cast<size_t>(i)])];
                    const uint32_t dynamicOffset = static_cast<uint32_t>(slice) * kShadowSlice;
                    sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mShadowLayout, 0, 1,
                                                &set, 1, &dynamicOffset);
                    WorldPush push = {};
                    push.mAlphaTest = 1.0f;
                    push.mShadowPass = pass < 2 ? 1.0f : 2.0f;
                    sVk.vkCmdPushConstants(o.mCommands, o.mShadowLayout,
                                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push),
                                           &push);
                    sVk.vkCmdDraw(o.mCommands, 6, 1, static_cast<unsigned int>(i) * 6u, 0);
                    dbgCards++;
                }
                if (getenv("REG2_3D_VKCASTDBG"))
                {
                    fprintf(stderr, "[vk3d] casters pass %d: %d of %d cards\n", pass, dbgCards, casterCardCount);
                }
            }
            VkPipeline modelPipeline = pass < 2 ? o.mCasterModelSunPipeline : o.mCasterModelLampPipeline;
            // Turn 1089: the fragment stage only cuts holes here (a fading body's stipple, a leaf card), so a body with
            // neither goes without one and the chip writes depth alone.
            const VkPipeline modelSolid = pass < 2 ? o.mCasterModelSunSolid : o.mCasterModelLampSolid;
            if (modelPipeline && casterModelSetCount > 0 && o.mCasterModelBuffer)
            {
                VkPipeline boundPipeline = VK_NULL_HANDLE;
                const ShotMeshBuffers* boundCasterMesh = nullptr;
                int dbgDrawn = 0;
                for (const int i : PortVkModels::CasterPassDraws(pass))
                {
                    const PortVkModels::Draw* pDraw = PortVkModels::GetCasterDraw(i);
                    const ModelDrawRange& range = casterModelRanges[static_cast<size_t>(i)];
                    if (!pDraw || range.mGroup < 0 || !range.mMesh)
                    {
                        continue;
                    }
                    // models.frag.glsl's two discards of a shadow pass: uFade and uHasTexture 2 (the leaf atlas).
                    const bool holes = pDraw->mRows[3][3] < 0.999f || pDraw->mRows[8][0] > 1.5f;
                    const VkPipeline wantedPipeline = holes ? modelPipeline : modelSolid;
                    if (boundPipeline != wantedPipeline)
                    {
                        boundPipeline = wantedPipeline;
                        sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, wantedPipeline);
                        if (holes)
                        {
                            bindCloudSet(o.mModelLayout);
                        }
                    }
                    if (boundCasterMesh != range.mMesh)
                    {
                        boundCasterMesh = range.mMesh;
                        VkDeviceSize modelOffset = 0;
                        sVk.vkCmdBindVertexBuffers(o.mCommands, 0, 1, &range.mMesh->mVertex, &modelOffset);
                        sVk.vkCmdBindIndexBuffer(o.mCommands, range.mMesh->mIndex, 0, VK_INDEX_TYPE_UINT32);
                    }
                    VkDescriptorSet set = casterModelSets[static_cast<size_t>(
                        slice * casterModelSetCount + range.mGroup)];
                    const uint32_t dynamicOffsets[2] = {static_cast<uint32_t>(i) * kModelStride,
                                                        boneOffsetOf(pDraw->mBoneIndex)};
                    sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mModelLayout, 0, 1,
                                                &set, 2, dynamicOffsets);
                    sVk.vkCmdDrawIndexed(o.mCommands, static_cast<unsigned int>(pDraw->mIndexCount), 1,
                                         static_cast<unsigned int>(pDraw->mFirstIndex), 0, 0);
                    dbgDrawn++;
                }
                if (getenv("REG2_3D_VKCASTDBG"))
                {
                    fprintf(stderr, "[vk3d] casters pass %d: %d of %d model draws, %d sets\n", pass, dbgDrawn,
                            casterModelCount, casterModelSetCount);
                }
            }
        };
        if (drawFar)
        {
            barrierToDrawn(o.mFarImage, VK_IMAGE_LAYOUT_UNDEFINED);
            beginShadowPass(o.mFarFramebuffer, 0, 0, farSize, farSize);
            recordShadowDraws(o.mShadowSunPipeline, farSlice, 1.0f, params.mFrame[12],
                              params.mFrame[9][3] + 8.0f, true);
            recordCasters(0, farSlice);
            sVk.vkCmdEndRenderPass(o.mCommands);
        }
        const VkPipelineStageFlags kDepthStages =
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        const VkAccessFlags kDepthAccess =
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        // Turn 1027: a level map between "being drawn" and "being copied from", where it rests.
        auto levelToDrawn = [&](VkImage image, bool defined) {
            CmdTransition(o.mCommands, image, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1,
                          defined ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                          VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                          kDepthStages, kDepthAccess);
        };
        auto levelToCopied = [&](VkImage image) {
            CmdTransition(o.mCommands, image, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1,
                          VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          kDepthStages, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                          VK_ACCESS_TRANSFER_READ_BIT);
        };
        auto levelRegion = [](int x, int y, int size, int height = 0) {
            VkImageCopy region = {};
            region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            region.srcSubresource.layerCount = 1;
            region.dstSubresource = region.srcSubresource;
            region.srcOffset.x = x;
            region.srcOffset.y = y;
            region.dstOffset = region.srcOffset;
            region.extent.width = static_cast<unsigned int>(size);
            region.extent.height = static_cast<unsigned int>(height > 0 ? height : size);
            region.extent.depth = 1;
            return region;
        };
        auto copyLevel = [&](VkImage from, VkImage to, VkImageLayout oldLayout, const VkImageCopy* pRegions, int count) {
            CmdTransition(o.mCommands, to, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, oldLayout,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0,
                          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
            sVk.vkCmdCopyImage(o.mCommands, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<unsigned int>(count), pRegions);
            CmdTransition(o.mCommands, to, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
                          VK_ACCESS_TRANSFER_WRITE_BIT, kDepthStages, kDepthAccess);
        };
        bool nearLevelDrawn = false;
        if (drawNear)
        {
            const bool level = (levelShadow & 1) != 0 && shadowCaching && sShadowCache.mNearLevelFramebuffer;
            nearLevelDrawn = level;
            if (level)
            {
                if (sShadowCache.mNearLevelKey != nearLevelKey)
                {
                    levelToDrawn(sShadowCache.mNearLevelImage, false);
                    beginShadowPass(sShadowCache.mNearLevelFramebuffer, 0, 0, nearSize, nearSize);
                    recordShadowDraws(o.mShadowSunPipeline, nearSlice, 1.0f, params.mFrame[12],
                                      params.mFrame[12][3] + 8.0f, true);
                    sVk.vkCmdEndRenderPass(o.mCommands);
                    levelToCopied(sShadowCache.mNearLevelImage);
                    sShadowCache.mNearLevelKey = nearLevelKey;
                }
                // The runs of tiles the last casters left something in; at most 16 a row.
                std::vector<VkImageCopy> regions;
                const int tile = nearSize / 32;
                const bool held = sShadowCache.mNearHeldKey == nearLevelKey && sShadowCache.mNearFresh &&
                                  tile * 32 == nearSize && (levelShadow & 4) == 0;
                for (int y = 0; held && y < 32; y++)
                {
                    const unsigned int row = sShadowCache.mNearDirty[y];
                    for (int x = 0; x < 32; x++)
                    {
                        if (((row >> x) & 1u) == 0)
                        {
                            continue;
                        }
                        const int first = x;
                        while (x + 1 < 32 && ((row >> (x + 1)) & 1u) != 0)
                        {
                            x++;
                        }
                        regions.push_back(levelRegion(first * tile, y * tile, (x + 1 - first) * tile, tile));
                    }
                }
                if (!held)
                {
                    regions.push_back(levelRegion(0, 0, nearSize));
                }
                if (regions.empty())
                {
                    barrierToDrawn(o.mNearImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                }
                else
                {
                    copyLevel(sShadowCache.mNearLevelImage, o.mNearImage,
                              held ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                              regions.data(), static_cast<int>(regions.size()));
                }
                NearCasterTiles(params.mFrame, casterModelCount, casterSpriteCount, casterCardCount,
                                sShadowCache.mNearDirty);
                beginShadowPass(o.mNearFramebuffer, 0, 0, nearSize, nearSize, sShadowCache.mLoadRenderPass);
            }
            else
            {
                barrierToDrawn(o.mNearImage, VK_IMAGE_LAYOUT_UNDEFINED);
                beginShadowPass(o.mNearFramebuffer, 0, 0, nearSize, nearSize);
                recordShadowDraws(o.mShadowSunPipeline, nearSlice, 1.0f, params.mFrame[12],
                                  params.mFrame[12][3] + 8.0f, true);
            }
            recordCasters(1, nearSlice);
            sVk.vkCmdEndRenderPass(o.mCommands);
        }
        int dbgLampPasses = 0;
        if (anyLamp)
        {
            // The tiles that are not due keep the shadows of an earlier frame.
            const bool atlasDrawn = std::count(sShadowCache.mLampFresh, sShadowCache.mLampFresh + 16, true) > 0;
            const VkImageLayout atlasLayout =
                atlasDrawn ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
            // Turn 1027: the tiles whose lamp stood here the last time it was drawn take the level from its own atlas.
            // A lamp that moves (a headlight) or has just got its slot is drawn whole, as before.
            bool levelTile[16] = {};
            VkImageCopy tileRegions[16];
            int tileCopies = 0;
            bool levelOpen = false;
            for (int slot = 0; slot < 16 && (levelShadow & 2) != 0 && shadowCaching; slot++)
            {
                if (!drawLamp[slot] || !sShadowCache.mLampLevelFramebuffer)
                {
                    continue;
                }
                const bool stays = sShadowCache.mLampSeenKey[slot] == lampLevelKey[slot];
                sShadowCache.mLampSeenKey[slot] = lampLevelKey[slot];
                if (!stays)
                {
                    continue;
                }
                levelTile[slot] = true;
                const int x = (slot % 4) * lampSize, y = (slot / 4) * lampSize;
                tileRegions[tileCopies++] = levelRegion(x, y, lampSize);
                if (sShadowCache.mLampLevelKey[slot] == lampLevelKey[slot])
                {
                    continue;
                }
                if (!levelOpen)
                {
                    levelOpen = true;
                    levelToDrawn(sShadowCache.mLampLevelImage, sShadowCache.mLampLevelDrawn);
                    sShadowCache.mLampLevelDrawn = true;
                }
                beginShadowPass(sShadowCache.mLampLevelFramebuffer, x, y, lampSize, lampSize);
                recordShadowDraws(o.mShadowLampPipeline, lampSlice[slot], 2.0f, lampSlots[slot].mPos,
                                  lampSlots[slot].mReach, true);
                sVk.vkCmdEndRenderPass(o.mCommands);
                sShadowCache.mLampLevelKey[slot] = lampLevelKey[slot];
            }
            if (levelOpen)
            {
                levelToCopied(sShadowCache.mLampLevelImage);
            }
            if (tileCopies > 0)
            {
                copyLevel(sShadowCache.mLampLevelImage, o.mLampShadowImage, atlasLayout, tileRegions, tileCopies);
            }
            else
            {
                barrierToDrawn(o.mLampShadowImage, atlasLayout);
            }
            for (int slot = 0; slot < 16; slot++)
            {
                if (!drawLamp[slot])
                {
                    continue;
                }
                dbgLampPasses++;
                beginShadowPass(o.mLampShadowFramebuffer, (slot % 4) * lampSize, (slot / 4) * lampSize, lampSize,
                                lampSize, levelTile[slot] ? sShadowCache.mLoadRenderPass : o.mShadowRenderPass);
                // Turn 332: cull the lamp's casters by its own reach, the GL lamp pass's test (nearest point of the
                // batch box to the light position within the pool's reach). Without it every active lamp slot drew
                // the whole level — 16 slots × 9 061 batches on the test map — and that was 25–30 ms of GPU time in
                // the frame's first shot.
                if (!levelTile[slot])
                {
                    recordShadowDraws(o.mShadowLampPipeline, lampSlice[slot], 2.0f, lampSlots[slot].mPos,
                                      lampSlots[slot].mReach, true);
                }
                recordCasters(2 + slot, lampSlice[slot]);
                sVk.vkCmdEndRenderPass(o.mCommands);
            }
        }
        if (getenv("REG2_3D_VULKANFRAMEDBG"))
        {
            fprintf(stderr,
                    "[vk3d] shadow passes drew %d world batches in %d slices (far %d, near %d, lamp passes %d)\n",
                    shadowBatches, shadowPassCount, drawFar ? 1 : 0, drawNear ? 1 : 0, dbgLampPasses);
        }
        // Only the maps rendered now are transitioned back to the sampled layout; a cached map is already there.
        if (drawFar && o.mFarImage)
        {
            barrierToSampled(o.mFarImage);
            sShadowCache.mFarFresh = true;
            sShadowCache.mFarKey = farKey;
        }
        if (drawNear && o.mNearImage)
        {
            barrierToSampled(o.mNearImage);
            sShadowCache.mNearFresh = true;
            sShadowCache.mNearKey = nearKey;
            sShadowCache.mNearHeldKey = nearLevelDrawn ? nearLevelKey : 0;
        }
        if (anyLamp && o.mLampShadowImage)
        {
            barrierToSampled(o.mLampShadowImage);
            for (int slot = 0; slot < 16; slot++)
            {
                if (drawLamp[slot])
                {
                    sShadowCache.mLampFresh[slot] = true;
                    sShadowCache.mLampKey[slot] = lampKey[slot];
                }
            }
        }
    }

    if (params.mShadowOnly)
    {
        // Turn 342: the shadow maps read back as depth floats. The depth images are copied into one host buffer
        // (far, near, lamp atlas in that order) and the command buffer ends there: nothing of the colour pass, the
        // models, the mirror or the post runs. The maps stay in the sampled layout the colour pass wants.
        const int lampAtlas = lampSize * 4;
        const unsigned int farBytes =
            renderFar && farSize > 0 && o.mFarImage ? static_cast<unsigned int>(farSize) * farSize * 4u : 0u;
        const unsigned int nearBytes =
            renderNear && nearSize > 0 && o.mNearImage ? static_cast<unsigned int>(nearSize) * nearSize * 4u : 0u;
        const unsigned int lampBytes = renderLamp && lampAtlas > 0 && o.mLampShadowImage
                                           ? static_cast<unsigned int>(lampAtlas) * lampAtlas * 4u
                                           : 0u;
        const unsigned int totalBytes = farBytes + nearBytes + lampBytes;
        if (totalBytes == 0)
        {
            Log("shadow-only shot with no shadow map");
            return false;
        }
        if ((!o.mShadowReadback || o.mShadowReadbackCapacity < totalBytes) &&
            !CreateReadback(totalBytes, &o.mShadowReadback, &o.mShadowReadbackMemory))
        {
            Log("shadow readback buffer failed");
            return false;
        }
        o.mShadowReadbackCapacity = totalBytes;
        struct ShadowCopy
        {
            VkImage mImage;
            int mSize;
            unsigned int mOffset;
        };
        const ShadowCopy copies[3] = {{farBytes ? o.mFarImage : VK_NULL_HANDLE, farSize, 0u},
                                     {nearBytes ? o.mNearImage : VK_NULL_HANDLE, nearSize, farBytes},
                                     {lampBytes ? o.mLampShadowImage : VK_NULL_HANDLE, lampAtlas, farBytes + nearBytes}};
        auto depthBarrier = [&](VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags srcAccess,
                                VkAccessFlags dstAccess, VkPipelineStageFlags srcStage,
                                VkPipelineStageFlags dstStage) {
            VkImageMemoryBarrier barrier = {};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.srcAccessMask = srcAccess;
            barrier.dstAccessMask = dstAccess;
            barrier.oldLayout = from;
            barrier.newLayout = to;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image;
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            barrier.subresourceRange.levelCount = 1;
            barrier.subresourceRange.layerCount = 1;
            sVk.vkCmdPipelineBarrier(o.mCommands, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        };
        for (int c = 0; c < 3; c++)
        {
            if (!copies[c].mImage)
            {
                continue;
            }
            depthBarrier(copies[c].mImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                         VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkBufferImageCopy region = {};
            region.bufferOffset = copies[c].mOffset;
            region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            region.imageSubresource.layerCount = 1;
            region.imageExtent.width = static_cast<unsigned int>(copies[c].mSize);
            region.imageExtent.height = static_cast<unsigned int>(copies[c].mSize);
            region.imageExtent.depth = 1;
            sVk.vkCmdCopyImageToBuffer(o.mCommands, copies[c].mImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                       o.mShadowReadback, 1, &region);
            depthBarrier(copies[c].mImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT,
                         VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        }
        sVk.vkEndCommandBuffer(o.mCommands);
        VkSubmitInfo submit = {};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &o.mCommands;
        if (sVk.vkQueueSubmit(sQueue, 1, &submit, VK_NULL_HANDLE) != VK_SUCCESS ||
            sVk.vkQueueWaitIdle(sQueue) != VK_SUCCESS)
        {
            Log("shadow-only submit failed");
            return false;
        }
        const auto shadowGpuDone = std::chrono::steady_clock::now();
        sInFlight = false;
        if (freshTiles)
        {
            for (size_t i = 0; i < sWorldCache.mTiles.size(); i++)
            {
                FreeWorldTextureStaging(&sWorldCache.mTiles[i]);
            }
            for (size_t i = 0; i < sWorldCache.mTileNormals.size(); i++)
            {
                FreeWorldTextureStaging(&sWorldCache.mTileNormals[i]);
            }
            for (size_t i = 0; i < sWorldCache.mTileSpecs.size(); i++)
            {
                FreeWorldTextureStaging(&sWorldCache.mTileSpecs[i]);
            }
            FreeWorldTextureStaging(&sWorldCache.mFlatNormal);
            FreeWorldTextureStaging(&sWorldCache.mFlatSpec);
            FreeWorldTextureStaging(&sWorldCache.mDummy);
            FreeWorldTextureStaging(&sWorldCache.mWaterSpec);
            sWorldCache.mFreshTiles = false;
        }
        if (freshModelTextures)
        {
            for (size_t i = 0; i < sModelTextures.size(); i++)
            {
                FreeWorldTextureStaging(&sModelTextures[i].mTexture);
            }
        }
        if (sAoCache.mFresh)
        {
            FreeAoVolumeStaging(&sAoCache.mDummy);
            if (sAoCache.mHasVolumes)
            {
                FreeAoVolumeStaging(&sAoCache.mSides);
                FreeAoVolumeStaging(&sAoCache.mUp);
            }
            sAoCache.mFresh = false;
            sAoCache.mPart[2] = 0;
        }
        sWorldCache.mFreshVertices = false;
        void* pMapped = nullptr;
        if (MapMemory(o.mShadowReadbackMemory, &pMapped) != VK_SUCCESS)
        {
            Log("shadow readback map failed");
            return false;
        }
        const float* pFloats = static_cast<const float*>(pMapped);
        const size_t farCount = farBytes / 4u;
        const size_t nearCount = nearBytes / 4u;
        const size_t lampCount = lampBytes / 4u;
        if (params.mpFarDepth && farCount)
        {
            params.mpFarDepth->assign(pFloats, pFloats + farCount);
        }
        if (params.mpNearDepth && nearCount)
        {
            params.mpNearDepth->assign(pFloats + farCount, pFloats + farCount + nearCount);
        }
        if (params.mpLampDepth && lampCount)
        {
            params.mpLampDepth->assign(pFloats + farCount + nearCount, pFloats + farCount + nearCount + lampCount);
        }
        if (getenv("REG2_3D_VULKANFRAMEDBG"))
        {
            const double ms = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - shotStart)
                                  .count();
            fprintf(stderr, "[vk3d] shadow-only shot %.2f ms (build %.2f, %u kB read back)\n", ms,
                    std::chrono::duration<double, std::milli>(buildDone - shotStart).count(), totalBytes / 1024u);
        }
        if (getenv("REG2_3D_VKSHADOWLOG"))
        {
            fprintf(stderr, "[vk3d] shadow maps read back: far %d, near %d, lamp atlas %d%s\n", farSize, nearSize,
                    lampAtlas, shadowReuse ? " (reused)" : "");
        }
        // Turn 344: the shot's average cost and its build steps, one line every 120 shadow-only shots.
        {
            static double sTotalMs;
            static double sBuildMs;
            static double sGpuMs;
            static int sShots;
            const auto now = std::chrono::steady_clock::now();
            sTotalMs += std::chrono::duration<double, std::milli>(now - shotStart).count();
            sBuildMs += std::chrono::duration<double, std::milli>(buildDone - shotStart).count();
            sGpuMs += std::chrono::duration<double, std::milli>(shadowGpuDone - buildDone).count();
            if (++sShots >= 120)
            {
                fprintf(stderr, "[vk3d] shadow-only shots: %d, avg total %.2f ms (build %.2f, gpu %.2f, %u kB):",
                        sShots, sTotalMs / sShots, sBuildMs / sShots, sGpuMs / sShots, totalBytes / 1024u);
                for (int i = 0; i < sSteps.mIndex && i < kBuildSteps; i++)
                {
                    if (sSteps.mName[i])
                    {
                        fprintf(stderr, " %s %.2f", sSteps.mName[i], sSteps.mMs[i] / sShots);
                    }
                }
                fprintf(stderr, "\n");
                sTotalMs = 0.0;
                sBuildMs = 0.0;
                sGpuMs = 0.0;
                sShots = 0;
                for (int i = 0; i < kBuildSteps; i++)
                {
                    sSteps.mMs[i] = 0.0;
                }
            }
        }
        return true;
    }

    // Turn 593: soft particles — on the shot's first colour pass the previous-depth copy has no layout yet; put it
    // in the layout the sprite sets sample it in (its contents are undefined until the first copy below).
    if (o.mPrevDepth && !o.mPrevDepthInit)
    {
        o.mPrevDepthInit = true;
        CmdTransition(o.mCommands, o.mPrevDepth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0,
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    }
    const SkyPush skyPush = MakeSkyPush(params.mSky);
    o.mClouds.RecordMap(o.mCommands, o.mFrameBuffer, drawCloudMap);
    gpuStamp(1);
    VkClearValue clear[5] = {}; // the traced light's two pictures start at nothing
    if (params.mReflectionMode)
    {
        // The GL reflection target is cleared to transparent black: alpha 0 tells the water shader there is no
        // reflected geometry at that pixel and it falls back to its analytic sky reflection.
        clear[0].color.float32[0] = 0.0f;
        clear[0].color.float32[1] = 0.0f;
        clear[0].color.float32[2] = 0.0f;
        clear[0].color.float32[3] = 0.0f;
    }
    else
    {
        clear[0].color.float32[0] = params.mSky.mHorizon[0];
        clear[0].color.float32[1] = params.mSky.mHorizon[1];
        clear[0].color.float32[2] = params.mSky.mHorizon[2];
        clear[0].color.float32[3] = 1.0f;
    }
    clear[1].color.float32[0] = 1.0f;
    clear[2].depthStencil.depth = 1.0f;
    VkRenderPassBeginInfo passBegin = {};
    passBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    passBegin.renderPass = o.mRenderPass;
    passBegin.framebuffer = o.mFramebuffer;
    passBegin.renderArea.extent.width = static_cast<unsigned int>(width);
    passBegin.renderArea.extent.height = static_cast<unsigned int>(height);
    passBegin.clearValueCount = o.mTraced ? 5 : 3;
    passBegin.pClearValues = clear;
    sVk.vkCmdBeginRenderPass(o.mCommands, &passBegin, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport viewport = {};
    viewport.width = static_cast<float>(width);
    viewport.height = static_cast<float>(height);
    viewport.maxDepth = 1.0f;
    sVk.vkCmdSetViewport(o.mCommands, 0, 1, &viewport);
    const VkRect2D scissor = PartOf(params, width, height);
    sVk.vkCmdSetScissor(o.mCommands, 0, 1, &scissor);

    if (o.mVertexBuffer)
    {
        VkDeviceSize vertexOffset = 0;
        sVk.vkCmdBindVertexBuffers(o.mCommands, 0, 1, &o.mVertexBuffer, &vertexOffset);
    }
    VkPipeline boundPipeline = VK_NULL_HANDLE;
    VkDescriptorSet boundSet = VK_NULL_HANDLE;
    unsigned int boundFlags = ~0u;
    // Turn 543: the relief switch and strength, read once per shot so a test can flip them through the API.
    const char* pBump = getenv("REG2_3D_BUMP");
    const bool bumpOn = !(pBump && pBump[0] == '0');
    const char* pBumpStrength = getenv("REG2_3D_BUMPSTRENGTH");
    const float sBumpStrength =
        bumpOn ? (pBumpStrength && pBumpStrength[0] ? static_cast<float>(atof(pBumpStrength)) : 1.0f) : 0.0f;
    const char* pBumpView = getenv("REG2_3D_BUMPVIEW");
    const float sBumpView =
        pBumpView ? static_cast<float>(atoi(pBumpView)) : (PortPass3D::TileTextureFilter() == 3 ? -1.0f : 0.0f);
    const char* pParallax = getenv("REG2_3D_PARALLAX");
    const float sParallax = bumpOn ? (pParallax && pParallax[0] ? static_cast<float>(atof(pParallax)) : 6.0f) : 0.0f;
    sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mWorldLayout, 1, 1, &o.mClouds.mReadSet, 0,
                                nullptr);
    // Turn 1089: the opaque world's depth first, so that the lit program runs once a pixel (world3d.cpp, DepthFirst).
    // The mirror cuts its picture off in the fragment stage and goes without.
    const char* pDepthFirst = getenv("REG2_3D_DEPTHFIRST");
    const bool depthFirst = !params.mReflectionMode && o.mVertexBuffer && !(pDepthFirst && *pDepthFirst == '0');
    if (depthFirst)
    {
        const VkDescriptorSet set = o.mWorldSets[static_cast<size_t>(tileCount)];
        sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mWorldDepth);
        sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mWorldLayout, 0, 1, &set, 0, nullptr);
        WorldPush push = {};
        push.mShadowPass = -1.0f;
        sVk.vkCmdPushConstants(o.mCommands, o.mWorldLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                               sizeof(push), &push);
        for (const WorldDraw& draw : draws)
        {
            if (!draw.mAlpha)
            {
                sVk.vkCmdDraw(o.mCommands, static_cast<unsigned int>(draw.mVertexCount), 1, draw.mFirstVertex, 0);
            }
        }
    }
    // Turn 1208: the grass, its tips first (world3d.hpp). With the world's depth drawn it goes ahead of the lit world: the
    // ground it covers is not lit then.
    const auto drawGrass = [&]() {
        const int grassLayers = params.mReflectionMode || sBumpView > 0.5f ? 0 : PortWorld3D::GrassLayers();
        if (grassLayers <= 0 || std::none_of(draws.begin(), draws.end(), [](const WorldDraw& d) { return d.mGrass; }))
        {
            return;
        }
        {
            sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mWorldCutOut);
            for (int layer = 0; layer < grassLayers; layer++)
            {
                WorldPush push = {};
                push.mGrass = PortWorld3D::GrassLayer(layer, grassLayers);
                sVk.vkCmdPushConstants(o.mCommands, o.mWorldLayout,
                                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
                for (const WorldDraw& draw : draws)
                {
                    if (!draw.mGrass)
                    {
                        continue;
                    }
                    const VkDescriptorSet set = o.mWorldSets[static_cast<size_t>(
                        draw.mTexture >= 0 && draw.mTexture < tileCount ? draw.mTexture : tileCount)];
                    if (set != boundSet)
                    {
                        boundSet = set;
                        sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mWorldLayout, 0, 1, &set, 0,
                                                    nullptr);
                    }
                    sVk.vkCmdDraw(o.mCommands, static_cast<unsigned int>(draw.mVertexCount), 1, draw.mFirstVertex, 0);
                }
            }
        }
        boundPipeline = VK_NULL_HANDLE;
        boundFlags = ~0u;
    };
    if (depthFirst)
    {
        drawGrass();
    }
    for (size_t i = 0; i < draws.size(); i++)
    {
        const WorldDraw& draw = draws[i];
        VkPipeline pipeline = draw.mAlpha ? o.mWorldCutOut : (depthFirst ? o.mWorldLit : o.mWorldOpaque);
        if (pipeline != boundPipeline)
        {
            boundPipeline = pipeline;
            sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        }
        // Turn 476: the batches come cell by cell, so consecutive draws often carry the same tile and the same
        // flags (a run of opaque ground, a run of cut-out fence); only a change is written.
        VkDescriptorSet set = o.mWorldSets[static_cast<size_t>(
            draw.mTexture >= 0 && draw.mTexture < tileCount ? draw.mTexture : tileCount)];
        if (set != boundSet)
        {
            boundSet = set;
            sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mWorldLayout, 0, 1, &set, 0,
                                        nullptr);
        }
        const unsigned int flags =
            (draw.mAlpha ? 1u : 0u) | (draw.mWater ? 2u : 0u) | (draw.mFlat ? 4u : 0u);
        if (flags != boundFlags)
        {
            boundFlags = flags;
            WorldPush push = {};
            push.mAlphaTest = draw.mAlpha ? 1.0f : 0.0f;
            push.mWater = draw.mWater ? 1.0f : 0.0f;
            push.mFlatShade = draw.mFlat ? 1.0f : 0.0f;
            push.mShadowPass = 0.0f;
            push.mBumpStrength = sBumpStrength;
            push.mBumpView = sBumpView;
            push.mParallax = sParallax;
            sVk.vkCmdPushConstants(o.mCommands, o.mWorldLayout,
                                   VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        }
        sVk.vkCmdDraw(o.mCommands, static_cast<unsigned int>(draw.mVertexCount), 1, draw.mFirstVertex, 0);
    }
    if (!depthFirst)
    {
        drawGrass();
    }
    // Turn 786: the sky after the opaque world (before the models, which stand in front of it), at the far plane
    // with the depth test on — the cloud march runs only where nothing has written depth. The reflection target has
    // no sky: the water shader paints its own sky where the mirror holds no geometry.
    if (!params.mReflectionMode)
    {
        // Turn 1154: the clouds are marched here, between two halves of the pass, and only where the world left a hole.
        sVk.vkCmdEndRenderPass(o.mCommands);
        o.mClouds.RecordSky(o.mCommands, skyPush, params);
        passBegin.renderPass = o.mSkyRenderPass;
        passBegin.clearValueCount = 0;
        passBegin.pClearValues = nullptr;
        sVk.vkCmdBeginRenderPass(o.mCommands, &passBegin, VK_SUBPASS_CONTENTS_INLINE);
        sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mSkyPipeline);
        sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mSkyLayout, 0, 1, &o.mClouds.mReadSet,
                                    0, nullptr);
        sVk.vkCmdPushConstants(o.mCommands, o.mSkyLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(skyPush), &skyPush);
        sVk.vkCmdDraw(o.mCommands, 3, 1, 0, 0);
    }
    gpuStamp(2);
    // V2: the capture's draws after the world, in the GL frame's own order — the sprite cards before the models,
    // the flame particles and the effect quads after them (the sequence number each draw got when it was captured).
    struct PassItem
    {
        int mSeq;
        bool mSprite;
        int mIndex;
    };
    std::vector<PassItem> passItems;
    passItems.reserve(static_cast<size_t>(modelDrawCount + spriteDrawCount));
    for (int i = 0; i < modelDrawCount; i++)
    {
        const PortVkModels::Draw* pDraw = colourDrawAt(i);
        if (pDraw)
        {
            passItems.push_back({pDraw->mSeq, false, i});
        }
    }
    for (int i = 0; i < spriteDrawCount; i++)
    {
        const PortVkModels::SpriteDraw* pDraw = colourSpriteAt(i);
        if (pDraw)
        {
            passItems.push_back({pDraw->mSeq, true, i});
        }
    }
    std::sort(passItems.begin(), passItems.end(),
              [](const PassItem& a, const PassItem& b) { return a.mSeq < b.mSeq; });
    VkPipeline boundPassPipeline = VK_NULL_HANDLE;
    if (o.mModelLayout)
    {
        sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mModelLayout, 1, 1, &o.mClouds.mReadSet, 0,
                                    nullptr);
    }
    const ShotMeshBuffers* boundModelMesh = nullptr;
    for (size_t k = 0; k < passItems.size(); k++)
    {
        const PassItem& item = passItems[k];
        if (!item.mSprite)
        {
            const ModelDrawRange& range = modelRanges[static_cast<size_t>(item.mIndex)];
            const PortVkModels::Draw* pDraw = colourDrawAt(item.mIndex);
            if (!o.mModelPipeline || !pDraw || range.mGroup < 0 || !range.mMesh)
            {
                continue;
            }
            if (boundPassPipeline != o.mModelPipeline)
            {
                boundPassPipeline = o.mModelPipeline;
                sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mModelPipeline);
                boundModelMesh = nullptr;
            }
            if (boundModelMesh != range.mMesh)
            {
                boundModelMesh = range.mMesh;
                VkDeviceSize modelVertexOffset = 0;
                sVk.vkCmdBindVertexBuffers(o.mCommands, 0, 1, &range.mMesh->mVertex, &modelVertexOffset);
                sVk.vkCmdBindIndexBuffer(o.mCommands, range.mMesh->mIndex, 0, VK_INDEX_TYPE_UINT32);
            }
            VkDescriptorSet set = modelSets[static_cast<size_t>(range.mGroup)];
            const uint32_t dynamicOffsets[2] = {static_cast<uint32_t>(item.mIndex) * kModelStride,
                                                boneOffsetOf(pDraw->mBoneIndex)};
            sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mModelLayout, 0, 1, &set, 2,
                                        dynamicOffsets);
            sVk.vkCmdDrawIndexed(o.mCommands, static_cast<unsigned int>(pDraw->mIndexCount), 1,
                                 static_cast<unsigned int>(pDraw->mFirstIndex), 0, 0);
        }
        else
        {
            const PortVkModels::SpriteDraw* pDraw = colourSpriteAt(item.mIndex);
            if (!pDraw || !o.mSpriteVertexBuffer ||
                spriteGroupOfDraw[static_cast<size_t>(item.mIndex)] < 0)
            {
                continue;
            }
            const bool particles = pDraw->mBlend == 2;
            const int pipelineIndex = particles ? 5 : pDraw->mDepthWrite ? 0
                                                         : (pDraw->mBlend ? (pDraw->mDepthTest ? 3 : 4)
                                                                          : (pDraw->mDepthTest ? 1 : 2));
            VkPipeline pipeline = o.mSpritePipelines[pipelineIndex];
            if (!pipeline || (particles && !o.mParticleBuffer))
            {
                continue;
            }
            if (boundPassPipeline != pipeline)
            {
                boundPassPipeline = pipeline;
                sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
                VkDeviceSize spriteVertexOffset = 0;
                sVk.vkCmdBindVertexBuffers(o.mCommands, 0, 1, particles ? &o.mParticleBuffer : &o.mSpriteVertexBuffer, &spriteVertexOffset);
            }
            VkDescriptorSet set =
                spriteSets[static_cast<size_t>(spriteGroupOfDraw[static_cast<size_t>(item.mIndex)])];
            // Turn 717: the layout's second dynamic binding (the bones) stays at its base — the sprite program does
            // not read it.
            const uint32_t dynamicOffsets[2] = {static_cast<uint32_t>(item.mIndex) * kSpriteSlice, 0u};
            sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mModelLayout, 0, 1, &set, 2,
                                        dynamicOffsets);
            sVk.vkCmdDraw(o.mCommands, static_cast<uint32_t>(pDraw->mNumVerts), 1,
                          static_cast<uint32_t>(pDraw->mFirstVert), 0);
        }
    }
    sVk.vkCmdEndRenderPass(o.mCommands);
    gpuStamp(3);

    // Turn 593: soft particles — copy this shot's depth (the render pass left it in TRANSFER_SRC_OPTIMAL) into the
    // previous-depth image the next shot's effect quads sample (binding 14).
    if (o.mPrevDepth)
    {
        CmdTransition(o.mCommands, o.mPrevDepth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT);
        VkImageCopy softCopy = {};
        softCopy.srcSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        softCopy.srcSubresource.mipLevel = 0;
        softCopy.srcSubresource.baseArrayLayer = 0;
        softCopy.srcSubresource.layerCount = 1;
        softCopy.dstSubresource = softCopy.srcSubresource;
        softCopy.extent.width = static_cast<unsigned int>(width);
        softCopy.extent.height = static_cast<unsigned int>(height);
        softCopy.extent.depth = 1;
        sVk.vkCmdCopyImage(o.mCommands, o.mDepth, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, o.mPrevDepth,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &softCopy);
        CmdTransition(o.mCommands, o.mPrevDepth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    }

    if (params.mWithPost && o.mPostPipeline)
    {
        // V4: the post pass samples the colour image the world pass just wrote and the scene depth (turn 339: the
        // R32_SFLOAT colour attachment, which the render pass already left in SHADER_READ_ONLY), and writes the
        // finished picture into its own target.
        const VkPipelineStageFlags readers =
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        CmdTransition(o.mCommands, o.mSceneDepth, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                      readers, VK_ACCESS_SHADER_READ_BIT);
        bool traced = false;
#if defined(REG2_VK_RAYS)
        if (o.mTraced)
        {
            // Turn 1011: PATH TRACING: the light onto the picture, which so far holds only what is not light on a surface.
            TracePass::Inputs in = {};
            in.mFrame = o.mFrameBuffer;
            in.mDyn = o.mDynBuffer;
            in.mLamps = o.mLampBuffer;
            in.mVertices = o.mVertexBuffer;
            in.mNearest = o.mPostDepthSampler;
            in.mDepth = {o.mPostDepthSampler, o.mSceneDepthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            in.mAoSides = {sAoCache.mSampler, sAoCache.mHasVolumes ? sAoCache.mSides.mView : sAoCache.mDummy.mView,
                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            in.mAoUp = {sAoCache.mSampler, sAoCache.mHasVolumes ? sAoCache.mUp.mView : sAoCache.mDummy.mView,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            in.mColour = o.mColour;
            in.mColourView = o.mColourView;
            traced = o.mpTrace->Record(o.mCommands, in, params.mFrame, params.mGather[1][2] > 0.5f);
            if (!traced)
            {
                Log("path tracing: the ray scene failed, the option is off for this run");
                sTraceFailed = true;
            }
        }
#endif
        if (!traced)
        {
            CmdTransition(o.mCommands, o.mColour, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, readers, VK_ACCESS_SHADER_READ_BIT);
        }
        if (params.mWithGather && o.mGather.Ready())
        {
            GatherPass::Inputs in;
            in.mFrame = {o.mFrameBuffer, 0, VK_WHOLE_SIZE};
            in.mDyn = {o.mDynBuffer, 0, VK_WHOLE_SIZE};
            in.mLamps = {o.mLampBuffer, 0, VK_WHOLE_SIZE};
            in.mColour = {o.mPostColourSampler, o.mColourView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            in.mDepth = {o.mPostDepthSampler, o.mSceneDepthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            in.mFar = {o.mShadowSampler, o.mFarView ? o.mFarView : o.mDummy.mView,
                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            in.mNear = {o.mShadowSampler, o.mNearView ? o.mNearView : o.mDummy.mView,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            bool rays = false;
#if defined(REG2_VK_RAYS)
            if (!traced && o.mGather.mPipeline[3] && params.mGather[0][0] + params.mGather[0][1] > 0.0f &&
                params.mGather[1][3] > 0.0f &&
                sRayScene.Ensure(o.mCommands, o.mVertexBuffer, sWorldBatches.mBatches, sWorldBatches.mFirst))
            {
                rays = true;
                in.mScene = sRayScene.mTop;
            }
#endif
            o.mGather.Write(in, o.mPostDepthSampler);
            // The traced light has the occlusion and the bounce in it; the shafts, the glow and the bloom stay.
            float rows[PortPass3D::kGatherRows][4];
            memcpy(rows, params.mGather, sizeof(rows));
            if (traced) { rows[0][0] = rows[0][1] = 0.0f; }
            o.mGather.Record(o.mCommands, rows, rays, o.mClouds.mReadSet, params);
        }
        // The gather is in the picture before its history: the post pass finds uGatherOn 0 then (pass3d.cpp).
        if (params.mWithTaa && o.mTaa.Ready() &&
            !o.mTaa.Record(o.mCommands, o.mColourView, o.mSceneDepthView, params.mTaa,
                           params.mTaaJoin && params.mWithGather && o.mGather.Ready() ? &o.mGather : nullptr, o.mPostParamsBuffer))
        {
            return false;
        }
        gpuStamp(6);
        VkClearValue postClear = {};
        VkRenderPassBeginInfo postBegin = {};
        postBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        postBegin.renderPass = o.mPostRenderPass;
        postBegin.framebuffer = o.mPostFramebuffer;
        postBegin.renderArea.extent.width = static_cast<unsigned int>(outWidth);
        postBegin.renderArea.extent.height = static_cast<unsigned int>(outHeight);
        postBegin.clearValueCount = 1;
        postBegin.pClearValues = &postClear;
        sVk.vkCmdBeginRenderPass(o.mCommands, &postBegin, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport postViewport = {};
        postViewport.width = static_cast<float>(outWidth);
        postViewport.height = static_cast<float>(outHeight);
        postViewport.maxDepth = 1.0f;
        sVk.vkCmdSetViewport(o.mCommands, 0, 1, &postViewport);
        const VkRect2D postScissor = PartOf(params, outWidth, outHeight);
        sVk.vkCmdSetScissor(o.mCommands, 0, 1, &postScissor);
        sVk.vkCmdBindPipeline(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mPostPipeline);
        sVk.vkCmdBindDescriptorSets(o.mCommands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.mPostLayout, 0, 1, &o.mPostSet,
                                    0, nullptr);
        sVk.vkCmdDraw(o.mCommands, 3, 1, 0, 0);
        sVk.vkCmdEndRenderPass(o.mCommands);
    }
    else
    {
        gpuStamp(6);
    }
    gpuStamp(4);

    const bool wantPng = pPngPath && *pPngPath;
    // Turn 321: a frame-path shot writes the finished picture into the shared frame when the device can export one;
    // the readback stays for the PNG shots (vkworld/vkmodels/vkpost) and when the export is unavailable.
    sSharedFrameWritten = false;
    const bool wantShared = params.mSharedFrame && !params.mReflectionMode && !wantPng &&
                            EnsureSharedFrame(sSharedFrames[sFrameLane], outWidth, outHeight);
    const bool wantReadback = (wantPng || pPixels != nullptr) && !wantShared;
    const bool wantEye = params.mEyeImage != 0 && !params.mReflectionMode;
    if (wantReadback || wantShared || !params.mReflectionMode)
    {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        const VkImage readImage = params.mWithPost ? o.mPostColour : o.mColour;
        barrier.image = readImage;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.layerCount = 1;
        sVk.vkCmdPipelineBarrier(o.mCommands, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        VkBufferImageCopy region = {};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent.width = static_cast<unsigned int>(outWidth);
        region.imageExtent.height = static_cast<unsigned int>(outHeight);
        region.imageExtent.depth = 1;
        if (wantReadback)
        {
            sVk.vkCmdCopyImageToBuffer(o.mCommands, readImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, o.mReadback, 1,
                                       &region);
        }
        if (wantEye)
        {
            if (params.mEyeBlur > 0 && params.mWithPost)
            {
                o.mEyeBlur.Record(o.mCommands, readImage, width, height, params.mEyeBlur);
            }
            CopyPicture(o.mCommands, readImage, params.mEyeImage, width, height, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
            if (params.mMirrorImage)
            {
                CopyPicture(o.mCommands, readImage, params.mMirrorImage, width, height, VK_IMAGE_LAYOUT_GENERAL,
                            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_READ_BIT);
            }
        }
        if (wantShared)
        {
            sSharedFrameWritten = true;
            // The GPU copies the picture into the linear exportable image; a full barrier then makes the write
            // visible to the GL context that imports it (the queue is idle before anyone reads).
            VkImageMemoryBarrier inBarrier = {};
            inBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            inBarrier.srcAccessMask = 0;
            inBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            inBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            inBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            inBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            inBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            inBarrier.image = sSharedFrames[sFrameLane].mImage;
            inBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            inBarrier.subresourceRange.levelCount = 1;
            inBarrier.subresourceRange.layerCount = 1;
            sVk.vkCmdPipelineBarrier(o.mCommands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                     0, 0, nullptr, 0, nullptr, 1, &inBarrier);
            VkImageCopy imageCopy = {};
            imageCopy.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            imageCopy.srcSubresource.layerCount = 1;
            imageCopy.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            imageCopy.dstSubresource.layerCount = 1;
            imageCopy.extent.width = static_cast<unsigned int>(outWidth);
            imageCopy.extent.height = static_cast<unsigned int>(outHeight);
            imageCopy.extent.depth = 1;
            sVk.vkCmdCopyImage(o.mCommands, readImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sSharedFrames[sFrameLane].mImage,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &imageCopy);
            inBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            inBarrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
            inBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            inBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
            sVk.vkCmdPipelineBarrier(o.mCommands, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                     VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                                     &inBarrier);
        }
    }
    if (params.mReflectionMode)
    {
        // The mirror stays in the persistent target for the colour pass to sample at binding 6.
        CmdTransition(o.mCommands, o.mColour, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      wantReadback ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                      wantReadback ? VK_ACCESS_TRANSFER_READ_BIT : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    }
    gpuStamp(5);
    sEyeClock.End(o.mCommands, eyeShot);
    sVk.vkEndCommandBuffer(o.mCommands);
    // The shot's "gpu" time is the record of the command buffer plus the wait for it; the log splits the two so the
    // CPU side of the frame (the per-draw record) can be told from the GPU's own work (turn 476).
    const auto recordDone = std::chrono::steady_clock::now();
    VkSubmitInfo submit = {};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &o.mCommands;
    const bool defer = params.mDeferWait && !getenv("REG2_3D_VKNODEFER") && !pPngPath && (!pPixels || wantShared);
    // The frame's picture has a fence, which covers the mirror's shot ahead of it as well.
    VkFence fence = defer && wantShared ? sFrameFence[sFrameLane] : VK_NULL_HANDLE;
    if (fence && sVk.vkResetFences(sDevice, 1, &fence) != VK_SUCCESS)
    {
        fence = VK_NULL_HANDLE;
    }
    if (sVk.vkQueueSubmit(sQueue, 1, &submit, fence) != VK_SUCCESS)
    {
        Log("world submit failed");
        return false;
    }
    sInFlight = true;
    sUploadsInFlight = sUploadsInFlight || freshTiles || freshModelTextures || sAoCache.mFresh || sWorldCache.mFreshVertices;
    // Turn 479: a deferred shot (WorldParams::mDeferWait) submits and returns — the GPU runs it while the caller
    // records the next shot, whose own submission ends in one vkQueueWaitIdle that covers both (the shot's ending
    // barrier is a release for the queue's later commands, so the colour pass may sample the mirror; the staging
    // cleanup of both uploads runs after that wait). Only a shot with no picture to read back may defer.
    // REG2_3D_VKNODEFER=1 waits on every shot as before (the A/B switch; read every shot so the test API can flip it).
    // Turn 914: a shared-frame shot (the frame's picture) defers too — nothing comes back through the CPU, and the
    // next frame's composite waits for it (PortVk3D::WaitDeferredShot) before it samples the shared image, so the
    // GPU renders this frame while the CPU finishes it and captures the next. pass3d only sets mDeferWait for the
    // frame shot when the pipeline switch is on (REG2_3D_VKPIPELINE).
    if (defer)
    {
        sFrameRuns[sFrameLane] = fence != VK_NULL_HANDLE;
        if (getenv("REG2_3D_VULKANFRAMEDBG"))
        {
            const double buildMs = std::chrono::duration<double, std::milli>(buildDone - shotStart).count();
            const double recordMs = std::chrono::duration<double, std::milli>(recordDone - buildDone).count();
            fprintf(stderr, "[vk3d] shot %dx%d%s %.2f ms (build %.2f, record %.2f, submit only)\n", width, height,
                    params.mReflectionMode ? " reflection" : "", buildMs + recordMs, buildMs, recordMs);
        }
        return true;
    }
    if (sVk.vkQueueWaitIdle(sQueue) != VK_SUCCESS)
    {
        Log("world submit failed");
        return false;
    }
    sInFlight = sUploadsInFlight = sFrameRuns[0] = sFrameRuns[1] = false;
    const auto gpuDone = std::chrono::steady_clock::now();
    // Turn 479: the stage timestamps of this shot's command buffer (REG2_3D_VKGPU=1): shadow passes, sky+world,
    // models+sprites, post pass, readback copy, as GPU milliseconds from the first stamp.
    double gpuStageMs[6] = {}, gatherMs = 0.0;
    bool haveGpuStage = false;
    if (sGpuTimeOn && sGpuPool)
    {
        unsigned long long stamps[kGpuStamps] = {};
        if (sVk.vkGetQueryPoolResults(sDevice, sGpuPool, 0, 7, sizeof(stamps),
                                      stamps, sizeof(unsigned long long),
                                      VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) == VK_SUCCESS)
        {
            haveGpuStage = stamps[5] >= stamps[0];
            const double toMs = static_cast<double>(sGpuPeriodNs) * 1e-6;
            gatherMs = static_cast<double>(stamps[6] - stamps[3]) * toMs;
            for (int i = 1; i < 6; i++)
            {
                gpuStageMs[i - 1] = static_cast<double>(stamps[i] - stamps[i - 1]) * toMs;
            }
        }
    }
    // The uploads were submitted: the cached textures no longer need their staging buffers (and a deferred shot's
    // too — this wait covered them, turn 477).
    NoteStageTimes(sGpuPool);
    ReleaseAfterShotWait();
    (void)freshTiles;
    (void)freshModelTextures;
    if (PerShotLog())
    {
        fprintf(stderr, "[vk3d] %s: %d draws (%d batches in view of %d, %d occluded by mass), %d tiles\n",
                params.mReflectionMode ? "reflection" : "world", static_cast<int>(draws.size()), visibleBatches,
                batchCount, occludedBatches, tileCount);
    }
    bool ok = true;
    const auto readbackStart = std::chrono::steady_clock::now();
    if (wantReadback)
    {
        void* pMapped = nullptr;
        if (MapMemory(o.mReadbackMemory, &pMapped) != VK_SUCCESS)
        {
            Log("world readback map failed");
            return false;
        }
        // Turn 476: one copy from the mapped staging buffer into the caller's vector. It used to copy into a fresh
        // 14.7 MB vector (an mmap and a page fault a page, then freed) and copy that into the caller's — the
        // caller's vector keeps its allocation and its size between frames (pass3d.cpp sVkFramePixels is no longer
        // cleared), so a resize here is a no-op and no zero fill runs.
        // Turn 531 measured the alternative: leaving the readback mapped and uploading it straight into the GL
        // texture (no copy) cost 7.6 ms a frame against 1.3 ms for this copy + 0.85 ms for the textured upload from
        // the vector — the GL driver reads host memory much slower than memcpy does, so the copy stays.
        std::vector<unsigned char>* pDst = pPixels;
        if (!pDst)
        {
            static std::vector<unsigned char> sReadbackPixels;
            pDst = &sReadbackPixels;
        }
        pDst->resize(static_cast<size_t>(readbackBytes));
        memcpy(&(*pDst)[0], pMapped, readbackBytes);
        // The vertex shader negates the clip Y (REG2_CLIP_FIX), so the readback is the GL picture row for row.
        if (wantPng)
        {
            ok = PortPass3D::SavePng(pPngPath, *pDst, outWidth, outHeight, false);
        }
        // Turn 727: REG2_3D_VKFRAMEDUMP=<prefix> keeps the per-frame picture the composite receives (frame 30 and
        // every 400th after it, as <prefix>.NNNNN.png) — the only way to see a Vulkan frame of an ordinary frame
        // while the API `shot` in Vulkan-only mode is white (STATUS-3D Open item 41). Needs REG2_3D_VKSHARED=0: the
        // shared dma-buf frame never comes back through the CPU.
        if (!wantPng && pPixels)
        {
            static int sDumpN;
            const char* pDumpPath = getenv("REG2_3D_VKFRAMEDUMP");
            if (pDumpPath && *pDumpPath)
            {
                const int n = sDumpN++;
                if (n == 30 || (n > 0 && (n % 400) == 0))
                {
                    char name[1200];
                    snprintf(name, sizeof(name), "%s.%05d.png", pDumpPath, n);
                    PortPass3D::SavePng(name, *pDst, outWidth, outHeight, false);
                }
            }
        }
    }
    if (getenv("REG2_3D_VULKANFRAMEDBG"))
    {
        const double totalMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - shotStart).count();
        const double readMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - readbackStart).count();
        const double buildMs =
            std::chrono::duration<double, std::milli>(buildDone - shotStart).count();
        const double gpuMs = std::chrono::duration<double, std::milli>(gpuDone - buildDone).count();
        const double recordMs = std::chrono::duration<double, std::milli>(recordDone - buildDone).count();
        fprintf(stderr, "[vk3d] shot %dx%d%s %.2f ms (build %.2f, gpu %.2f [record %.2f, wait %.2f], readback %.2f)\n",
                width, height, params.mReflectionMode ? " reflection" : "", totalMs, buildMs, gpuMs, recordMs,
                gpuMs - recordMs, readMs);
        if (haveGpuStage)
        {
            fprintf(stderr,
                    "[vk3d]   gpu stages: shadow %.2f, sky+world %.2f, models %.2f, post %.2f, copy %.2f ms (gather %.2f of the post)\n",
                    gpuStageMs[0], gpuStageMs[1], gpuStageMs[2], gpuStageMs[3], gpuStageMs[4], gatherMs);
        }
    }
    return ok;
}

// The shot cache's front door: the configuration key, the epoch check that drops the entries when a borrowed cache
// was rebuilt, then the body with the cached objects of that configuration.
bool PathTracingAvailable()
{
    return sTraceAvailable && !sTraceFailed;
}

bool WorldShot(const WorldParams& params, int width, int height, const char* pPngPath,
               std::vector<unsigned char>* pPixels)
{
    if (!Init() || width <= 0 || height <= 0)
    {
        return false;
    }
    if (!params.mInFrame)
    {
        FlushDeferredWait(); // a shot for the test API or the top-down shadows: BeginFrame did not look after it
    }
    const int tileCount = PortWorld3D::VulkanTileCount();
    if (PortWorld3D::VulkanBatchCount() <= 0)
    {
        Log("no retained world geometry (the Vulkan path is off: REG2_3D_VULKAN=0 or a phone)");
        return false;
    }
    const bool wantFar = params.mFrame[10][3] > 0.0f;
    const bool wantNear = params.mFrame[14][0] > 0.0f;
    const bool wantLamp = params.mFrame[18][3] > 0.0f;
    const int farSize = wantFar ? static_cast<int>(1.0f / params.mFrame[10][3] + 0.5f) : 0;
    const int nearSize = wantNear ? static_cast<int>(1.0f / params.mFrame[14][0] + 0.5f) : 0;
    const int lampSize = wantLamp ? static_cast<int>(1.0f / params.mFrame[18][3] + 0.5f) : 0;
    bool lampAtlasUsed = false;
    if (wantLamp && params.mLampSlots.size() >= 16u * 9u * 16u)
    {
        for (int slot = 0; slot < 16 && !lampAtlasUsed; slot++)
        {
            int index = 0;
            memcpy(&index, &params.mLampSlots[static_cast<size_t>(slot) * 16u], sizeof(index));
            lampAtlasUsed = index >= 0;
        }
    }
    // The caches the shot borrows from are brought up to date before the epoch is compared, so the entries see the
    // handles this shot would actually borrow.
    bool freshTiles = false;
    bool freshAo = false;
    if (!EnsureWorldTextures(tileCount, &freshTiles) || !EnsureAOTextures(&freshAo) ||
        !EnsureShadowMaps(wantFar ? farSize : 0, wantNear ? nearSize : 0, lampAtlasUsed ? lampSize : 0) ||
        (params.mReflectionMode && !EnsureReflectTarget(width, height)))
    {
        return false;
    }
    const std::string epoch = ShotEpoch();
    if (epoch != sShotEpoch)
    {
        DestroyShotEntries();
        sShotEpoch = epoch;
    }
    // Turn 1011: PATH TRACING, a shot of its own beside the plain one: switched off it leaves nothing behind in the frame.
    const bool traced = params.mPathTracing && params.mWithPost && params.mHdr && params.mWithModels && !params.mReflectionMode &&
                        !params.mShadowOnly && PathTracingAvailable();
    char keyText[256];
    snprintf(keyText, sizeof(keyText), "o%dx%d e%d rt%d %dx%d p%d h%d r%d w%d m%d far%d.%d near%d.%d lamp%d.%d t%u.%u sh%d.%d",
             params.mWithTaa ? params.mOutWidth : 0, params.mWithTaa ? params.mOutHeight : 0,
             params.mEye, traced ? 1 : 0, width, height, params.mWithPost ? 1 : 0, params.mHdr ? 1 : 0, params.mReflectionMode ? 1 : 0, params.mWithReflection ? 1 : 0,
             params.mWithModels ? 1 : 0, wantFar ? 1 : 0, farSize, wantNear ? 1 : 0, nearSize, lampAtlasUsed ? 1 : 0,
             lampSize, static_cast<unsigned int>(params.mDynLights.size()),
             static_cast<unsigned int>(params.mLampSlots.size()), params.mShadowOnly ? 1 : 0,
             params.mShadowMask);
    const std::string key(keyText);
    std::map<std::string, WorldShotEntry*>::iterator it = sShotEntries.find(key);
    WorldShotEntry* pEntry = it == sShotEntries.end() ? new WorldShotEntry() : it->second;
    if (it == sShotEntries.end())
    {
        sShotEntries[key] = pEntry;
    }
    const bool reuse = pEntry->mBuilt;
    pEntry->mObjects.mTraced = traced;
    pEntry->mObjects.TurnLanes();
    if (getenv("REG2_3D_VULKANFRAMEDBG"))
    {
        fprintf(stderr, "[vk3d] shot %s reuse %d epoch %s\n", key.c_str(), reuse ? 1 : 0, epoch.c_str());
    }
    if (!WorldShotBody(params, width, height, pPngPath, pPixels, pEntry->mObjects, reuse))
    {
        WaitForCard();
        sShotEntries.erase(key);
        delete pEntry;
        if (traced && !sTraceFailed)
        {
            // Most likely its memory: the frame is drawn the plain way, and the option stays off for this run.
            sTraceFailed = true;
            return WorldShot(params, width, height, pPngPath, pPixels);
        }
        return false;
    }
    pEntry->mBuilt = true;
    pEntry->mObjects.mLaneBuilt = true;
    return true;
}

bool TaaRefused()
{
    return sTaaRefused;
}

// Turn 914: waits for a deferred shot (WorldParams::mDeferWait) and frees its upload staging — the caller does this
// just before reading the result of the deferred submission: the composite of the frame picture, one frame later.
// True when a deferred submission was pending.
float EyeFrameMs(float* pWaitedMs)
{
    *pWaitedMs = static_cast<float>(sWaitedMs);
    sWaitedMs = 0.0;
    return sEyeClock.Frame();
}

bool WaitDeferredShot()
{
    if (!sInFlight)
    {
        return false;
    }
    FlushDeferredWait();
    return true;
}

int BeginFrame(bool ahead)
{
    if (!Init())
    {
        return sFrameLane;
    }
    for (VkFence& fence : sFrameFence)
    {
        VkFenceCreateInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        if (!fence && sVk.vkCreateFence(sDevice, &info, nullptr, &fence) != VK_SUCCESS)
        {
            fence = VK_NULL_HANDLE;
        }
    }
    sFrameLane = 1 - sFrameLane;
    sGpuPool = sGpuPools[sFrameLane];
    // What the last frame uploaded is freed by the wait for it: a frame that carried something has the card to itself.
    if (!ahead || sUploadsInFlight || !sFrameFence[0] || !sFrameFence[1] || (sInFlight && !sFrameRuns[1 - sFrameLane]))
    {
        FlushDeferredWait();
    }
    else if (sFrameRuns[sFrameLane])
    {
        WaitForFrame(sFrameLane);
    }
    return sFrameLane;
}

void WaitFrame(int lane)
{
    if (sInFlight)
    {
        WaitForFrame(lane & 1);
    }
}

} // namespace PortVk3D
