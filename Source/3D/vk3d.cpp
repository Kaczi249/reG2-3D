#include "vk3d.hpp"

// The Vulkan 3D backend (turn 278, docs-3d/VULKAN-3D.md). Stage 1: the instance/device/queue, the resource helpers
// the geometry passes will use, and the sky pass — the simplest of the 3D programs (one full screen triangle, no
// vertex buffer, no texture) — rendered from SPIR-V and read back as a PNG, so the Vulkan path can be checked
// against the GL one before the world and the models move over.
#include "pass3d.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// The entry points are all loaded through SDL's Vulkan support (SDL_Vulkan_LoadLibrary): no import library, no
// libvulkan link dependency, and a machine without a Vulkan driver just does not take this path.
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include "vk3d_shaders.hpp"

namespace PortVk3D
{
namespace
{
#define REG2_VK_INSTANCE_FUNCS(X)                          \
    X(PFN_vkCreateInstance, vkCreateInstance)              \
    X(PFN_vkEnumeratePhysicalDevices, vkEnumeratePhysicalDevices) \
    X(PFN_vkGetPhysicalDeviceProperties, vkGetPhysicalDeviceProperties) \
    X(PFN_vkGetPhysicalDeviceMemoryProperties, vkGetPhysicalDeviceMemoryProperties) \
    X(PFN_vkGetPhysicalDeviceQueueFamilyProperties, vkGetPhysicalDeviceQueueFamilyProperties) \
    X(PFN_vkCreateDevice, vkCreateDevice)                  \
    X(PFN_vkDestroyInstance, vkDestroyInstance)            \
    X(PFN_vkGetDeviceProcAddr, vkGetDeviceProcAddr)

#define REG2_VK_DEVICE_FUNCS(X)                            \
    X(PFN_vkDestroyDevice, vkDestroyDevice)                \
    X(PFN_vkGetDeviceQueue, vkGetDeviceQueue)              \
    X(PFN_vkDeviceWaitIdle, vkDeviceWaitIdle)              \
    X(PFN_vkQueueSubmit, vkQueueSubmit)                    \
    X(PFN_vkQueueWaitIdle, vkQueueWaitIdle)                \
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
    X(PFN_vkCreateImage, vkCreateImage)                    \
    X(PFN_vkDestroyImage, vkDestroyImage)                  \
    X(PFN_vkGetImageMemoryRequirements, vkGetImageMemoryRequirements) \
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
    X(PFN_vkDestroyPipeline, vkDestroyPipeline)

struct Funcs
{
#define REG2_VK_DECLARE(type, name) type name = nullptr;
    REG2_VK_INSTANCE_FUNCS(REG2_VK_DECLARE)
    REG2_VK_DEVICE_FUNCS(REG2_VK_DECLARE)
#undef REG2_VK_DECLARE
};

Funcs sVk;
VkInstance sInstance = VK_NULL_HANDLE;
VkPhysicalDevice sPhysical = VK_NULL_HANDLE;
VkDevice sDevice = VK_NULL_HANDLE;
VkQueue sQueue = VK_NULL_HANDLE;
VkCommandPool sPool = VK_NULL_HANDLE;
VkPhysicalDeviceMemoryProperties sMemory = {};
unsigned int sQueueFamily = 0;
bool sTried = false;
bool sReady = false;

void Log(const char* pText)
{
    fprintf(stderr, "[vk3d] %s\n", pText);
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

// A device-local image with a view of it: the target every pass renders into.
bool CreateImage(unsigned int width, unsigned int height, VkFormat format, VkImageUsageFlags usage,
                 VkImageAspectFlags aspect, VkImage* pImage, VkDeviceMemory* pMemory, VkImageView* pView)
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
        sVk.vkAllocateMemory(sDevice, &allocate, nullptr, pMemory) != VK_SUCCESS)
    {
        return false;
    }
    if (sVk.vkBindImageMemory(sDevice, *pImage, *pMemory, 0) != VK_SUCCESS)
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
bool CreateReadback(unsigned int bytes, VkBuffer* pBuffer, VkDeviceMemory* pMemory)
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
    allocate.memoryTypeIndex =
        MemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (allocate.memoryTypeIndex == 0xFFFFFFFFu ||
        sVk.vkAllocateMemory(sDevice, &allocate, nullptr, pMemory) != VK_SUCCESS)
    {
        return false;
    }
    return sVk.vkBindBufferMemory(sDevice, *pBuffer, *pMemory, 0) == VK_SUCCESS;
}

VkShaderModule ShaderModule(const SpvCode& code)
{
    VkShaderModuleCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = static_cast<size_t>(code.mWordCount) * sizeof(unsigned int);
    info.pCode = code.mWords;
    VkShaderModule module = VK_NULL_HANDLE;
    if (sVk.vkCreateShaderModule(sDevice, &info, nullptr, &module) != VK_SUCCESS)
    {
        return VK_NULL_HANDLE;
    }
    return module;
}
} // namespace

bool Init()
{
    if (sTried)
    {
        return sReady;
    }
    sTried = true;
    if (!SDL_Vulkan_LoadLibrary(nullptr))
    {
        fprintf(stderr, "[vk3d] no Vulkan loader: %s\n", SDL_GetError());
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
        VkDeviceCreateInfo deviceInfo = {};
        deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        if (sVk.vkCreateDevice(devices[d], &deviceInfo, nullptr, &sDevice) != VK_SUCCESS)
        {
            sDevice = VK_NULL_HANDLE;
            continue;
        }
        sPhysical = devices[d];
        sQueueFamily = family;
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
        fprintf(stderr, "[vk3d] missing entry point %s\n", #name);                           \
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
    fprintf(stderr, "[vk3d] Vulkan device: %s (api %u.%u.%u)\n", properties.deviceName,
            VK_VERSION_MAJOR(properties.apiVersion), VK_VERSION_MINOR(properties.apiVersion),
            VK_VERSION_PATCH(properties.apiVersion));
    sReady = true;
    return true;
}

bool Ready()
{
    return sReady;
}

void Shutdown()
{
    if (sDevice)
    {
        sVk.vkDeviceWaitIdle(sDevice);
        if (sPool)
        {
            sVk.vkDestroyCommandPool(sDevice, sPool, nullptr);
        }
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
    VkDeviceMemory imageMemory = VK_NULL_HANDLE;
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
    // SkyParams holds them, then the two cloud march counts.
    struct Push
    {
        float mK[30];
        int mSteps;
        int mOctaves;
    } push = {};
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
    push.mK[29] = params.mHoleView;
    push.mSteps = params.mSteps;
    push.mOctaves = params.mOctaves;

    VkPushConstantRange range = {};
    range.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    range.offset = 0;
    range.size = sizeof(Push);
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
    const VkShaderModule vert = ShaderModule(kSkyVertSpv);
    const VkShaderModule frag = ShaderModule(kSkyFragSpv);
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
    if (sVk.vkCreateGraphicsPipelines(sDevice, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) != VK_SUCCESS)
    {
        Log("vkCreateGraphicsPipelines failed");
        return false;
    }
    const unsigned int bytes = static_cast<unsigned int>(width) * static_cast<unsigned int>(height) * 4u;
    VkBuffer readback = VK_NULL_HANDLE;
    VkDeviceMemory readbackMemory = VK_NULL_HANDLE;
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
    sVk.vkCmdPushConstants(commands, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push), &push);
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
    if (sVk.vkMapMemory(sDevice, readbackMemory, 0, bytes, 0, &pMapped) != VK_SUCCESS)
    {
        Log("vkMapMemory failed");
        return false;
    }
    std::vector<unsigned char> pixels(static_cast<size_t>(bytes));
    memcpy(&pixels[0], pMapped, bytes);
    sVk.vkUnmapMemory(sDevice, readbackMemory);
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
    sVk.vkFreeMemory(sDevice, readbackMemory, nullptr);
    sVk.vkDestroyPipeline(sDevice, pipeline, nullptr);
    sVk.vkDestroyShaderModule(sDevice, vert, nullptr);
    sVk.vkDestroyShaderModule(sDevice, frag, nullptr);
    sVk.vkDestroyPipelineLayout(sDevice, layout, nullptr);
    sVk.vkDestroyFramebuffer(sDevice, framebuffer, nullptr);
    sVk.vkDestroyRenderPass(sDevice, renderPass, nullptr);
    sVk.vkDestroyImageView(sDevice, view, nullptr);
    sVk.vkDestroyImage(sDevice, image, nullptr);
    sVk.vkFreeMemory(sDevice, imageMemory, nullptr);
    return ok;
}
} // namespace PortVk3D
