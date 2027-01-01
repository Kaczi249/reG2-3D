// reG2-3D, PLAN-VR: a pretended OpenXR runtime for testing port/vr/xr_session.cpp where there is no headset. The game
// goes through the real loader, the real session, swapchains and actions; this library answers them with a fixed head, two
// hands and a session that starts, stops, comes back and ends. No code of the game is used here.
//
//   sh tools/vr/mock.sh <reG23D> [its arguments]
//
// REG2_MOCK_DUMP=<prefix> writes what the last frame before the first stop handed over (<prefix>_eye0.ppm, _eye1.ppm,
// _quad.ppm). REG2_MOCK_LOST=1 answers "no headset connected" to the first three questions. REG2_MOCK_API=gl offers desktop OpenGL
// only, es OpenGL ES only, vk Vulkan only: that is for the Windows game under Proton, whose OpenXR asks the runtime of Linux for a
// Vulkan session (tools/vr/mock_proton.sh). REG2_MOCK_WIDE, _TALL and _HZ: the pixels it recommends for an eye, and its frames a second.
#include <EGL/egl.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <vulkan/vulkan.h>
#define XR_USE_PLATFORM_EGL
#define XR_USE_GRAPHICS_API_VULKAN
#define XR_USE_GRAPHICS_API_OPENGL
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_loader_negotiation.h>
#include <openxr/openxr_platform.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace
{
struct Chain
{
    std::vector<GLuint> mImages;
    std::vector<VkImage> mPictures; // REG2_MOCK_API=vk
    int mW, mH;
    int mNext = 0, mAcquired = -1, mReleased = -1;
    bool mWaited = false;
};
struct Space
{
    int mWhat; // 0 the room, 1 and 2 the left and the right hand
};
struct Action
{
    std::string mName;
    XrActionType mType;
};
std::deque<XrSessionState> sEvents;
std::map<std::string, XrPath> sPaths;
std::vector<std::string> sPathNames(1);
std::set<std::string> sProfiles;
int sErrors, sFrame, sAsked, sBuzzes, sEyeFrames, sFlatFrames, sRuns;
bool sRunning, sBegun, sWaited;
XrSession const kSession = reinterpret_cast<XrSession>(0x51);
XrInstance const kInstance = reinterpret_cast<XrInstance>(0x11);

int64_t Now()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
int Number(const char* pName, int otherwise)
{
    const char* pValue = getenv(pName);
    return pValue && atoi(pValue) > 0 ? atoi(pValue) : otherwise;
}
bool Vulkan()
{
    const char* pApi = getenv("REG2_MOCK_API");
    return pApi && !strcmp(pApi, "vk");
}
XrGraphicsBindingVulkanKHR sVk;
VkQueue sVkQueue;
VkCommandPool sVkPool;
XrResult Bad(const char* pWhat, XrResult result)
{
    sErrors++;
    fprintf(stderr, "[mock] ERROR: %s\n", pWhat);
    return result;
}
template <class T> T Gl(const char* pName)
{
    return reinterpret_cast<T>(eglGetProcAddress(pName));
}
template <class T> XrResult Count(const std::vector<T>& have, uint32_t room, uint32_t* pCount, T* pOut)
{
    *pCount = static_cast<uint32_t>(have.size());
    if (room == 0)
    {
        return XR_SUCCESS;
    }
    if (room < have.size())
    {
        return XR_ERROR_SIZE_INSUFFICIENT;
    }
    for (size_t i = 0; i < have.size(); i++)
    {
        pOut[i] = have[i];
    }
    return XR_SUCCESS;
}

XRAPI_ATTR XrResult XRAPI_CALL EnumExtensions(const char*, uint32_t room, uint32_t* pCount, XrExtensionProperties* pOut)
{
    const char* pApi = getenv("REG2_MOCK_API");
    std::vector<const char*> names = {Vulkan() ? XR_KHR_VULKAN_ENABLE_EXTENSION_NAME : XR_MNDX_EGL_ENABLE_EXTENSION_NAME};
    if (!getenv("REG2_MOCK_NOPLUS"))
    {
        names.push_back(XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME);
    }
    if (!Vulkan() && (!pApi || strcmp(pApi, "es")))
    {
        names.push_back(XR_KHR_OPENGL_ENABLE_EXTENSION_NAME);
    }
    if (!Vulkan() && (!pApi || strcmp(pApi, "gl")))
    {
        names.push_back(XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME);
    }
    *pCount = static_cast<uint32_t>(names.size());
    for (uint32_t i = 0; room >= names.size() && i < names.size(); i++)
    {
        snprintf(pOut[i].extensionName, sizeof(pOut[i].extensionName), "%s", names[i]);
        pOut[i].extensionVersion = 1;
    }
    return room && room < names.size() ? XR_ERROR_SIZE_INSUFFICIENT : XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL CreateInstance(const XrInstanceCreateInfo*, XrInstance* pOut)
{
    *pOut = kInstance;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL DestroyInstance(XrInstance)
{
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL InstanceProperties(XrInstance, XrInstanceProperties* pOut)
{
    pOut->runtimeVersion = XR_MAKE_VERSION(1, 0, 0);
    snprintf(pOut->runtimeName, sizeof(pOut->runtimeName), "reG2-3D mock");
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL GetSystem(XrInstance, const XrSystemGetInfo*, XrSystemId* pOut)
{
    if (getenv("REG2_MOCK_LOST") && sAsked++ < 3)
    {
        return XR_ERROR_FORM_FACTOR_UNAVAILABLE;
    }
    *pOut = 7;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL SystemProperties(XrInstance, XrSystemId, XrSystemProperties*)
{
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL ViewConfigurations(XrInstance, XrSystemId, uint32_t room, uint32_t* pCount, XrViewConfigurationType* pOut)
{
    return Count<XrViewConfigurationType>({XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO}, room, pCount, pOut);
}
XRAPI_ATTR XrResult XRAPI_CALL ViewConfigurationViews(XrInstance, XrSystemId, XrViewConfigurationType, uint32_t room,
                                                      uint32_t* pCount, XrViewConfigurationView* pOut)
{
    *pCount = 2;
    for (uint32_t i = 0; room >= 2 && i < 2; i++)
    {
        pOut[i].recommendedImageRectWidth = Number("REG2_MOCK_WIDE", 900);
        pOut[i].recommendedImageRectHeight = Number("REG2_MOCK_TALL", 1000);
        pOut[i].maxImageRectWidth = pOut[i].maxImageRectHeight = 4096;
        pOut[i].recommendedSwapchainSampleCount = pOut[i].maxSwapchainSampleCount = 1;
    }
    return XR_SUCCESS;
}
bool sNeedsAsked;
XRAPI_ATTR XrResult XRAPI_CALL OpenGLNeeds(XrInstance, XrSystemId, XrGraphicsRequirementsOpenGLKHR* pOut)
{
    pOut->minApiVersionSupported = XR_MAKE_VERSION(3, 3, 0);
    pOut->maxApiVersionSupported = XR_MAKE_VERSION(4, 6, 0);
    sNeedsAsked = true;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL OpenGLESNeeds(XrInstance, XrSystemId, XrGraphicsRequirementsOpenGLESKHR* pOut)
{
    pOut->minApiVersionSupported = XR_MAKE_VERSION(3, 0, 0);
    pOut->maxApiVersionSupported = XR_MAKE_VERSION(3, 2, 0);
    sNeedsAsked = true;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL VulkanNeeds(XrInstance, XrSystemId, XrGraphicsRequirementsVulkanKHR* pOut)
{
    pOut->minApiVersionSupported = XR_MAKE_VERSION(1, 0, 0);
    pOut->maxApiVersionSupported = XR_MAKE_VERSION(1, 4, 0);
    sNeedsAsked = true;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL VulkanNames(XrInstance, XrSystemId, uint32_t room, uint32_t* pCount, char* pOut)
{
    const char* pNames = "VK_KHR_external_memory VK_KHR_external_semaphore"; // names the device has anyway
    *pCount = static_cast<uint32_t>(strlen(pNames) + 1);
    if (room >= *pCount)
    {
        memcpy(pOut, pNames, *pCount);
    }
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL VulkanInstanceNames(XrInstance, XrSystemId, uint32_t room, uint32_t* pCount, char* pOut)
{
    const char* pNames = "VK_KHR_external_memory_capabilities";
    *pCount = static_cast<uint32_t>(strlen(pNames) + 1);
    if (room >= *pCount)
    {
        memcpy(pOut, pNames, *pCount);
    }
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL VulkanDevice(XrInstance, XrSystemId, VkInstance instance, VkPhysicalDevice* pOut)
{
    uint32_t count = 1;
    vkEnumeratePhysicalDevices(instance, &count, pOut);
    return count ? XR_SUCCESS : XR_ERROR_RUNTIME_FAILURE;
}
XRAPI_ATTR XrResult XRAPI_CALL CreateSession(XrInstance, const XrSessionCreateInfo* pInfo, XrSession* pOut)
{
    if (Vulkan())
    {
        const XrGraphicsBindingVulkanKHR* pVulkan = static_cast<const XrGraphicsBindingVulkanKHR*>(pInfo->next);
        if (!sNeedsAsked || !pVulkan || pVulkan->type != XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR || !pVulkan->device)
        {
            return Bad("the graphics binding is not a Vulkan device", XR_ERROR_GRAPHICS_DEVICE_INVALID);
        }
        sVk = *pVulkan;
        vkGetDeviceQueue(sVk.device, sVk.queueFamilyIndex, sVk.queueIndex, &sVkQueue);
        VkCommandPoolCreateInfo pool = {};
        pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool.queueFamilyIndex = sVk.queueFamilyIndex;
        vkCreateCommandPool(sVk.device, &pool, nullptr, &sVkPool);
        fprintf(stderr, "[mock] a Vulkan session\n");
        *pOut = kSession;
        sEvents = {XR_SESSION_STATE_IDLE, XR_SESSION_STATE_READY};
        return XR_SUCCESS;
    }
    const XrGraphicsBindingEGLMNDX* pBinding = static_cast<const XrGraphicsBindingEGLMNDX*>(pInfo->next);
    if (!sNeedsAsked)
    {
        return Bad("the graphics requirements were not asked for", XR_ERROR_GRAPHICS_REQUIREMENTS_CALL_MISSING);
    }
    if (!pBinding || pBinding->type != XR_TYPE_GRAPHICS_BINDING_EGL_MNDX || !pBinding->display || !pBinding->context ||
        !pBinding->config || !pBinding->getProcAddress || pBinding->context != eglGetCurrentContext())
    {
        return Bad("the graphics binding is not the current EGL context", XR_ERROR_GRAPHICS_DEVICE_INVALID);
    }
    *pOut = kSession;
    sEvents = {XR_SESSION_STATE_IDLE, XR_SESSION_STATE_READY};
    return XR_SUCCESS;
}
bool sAttached; // a session takes its action sets once
XRAPI_ATTR XrResult XRAPI_CALL DestroySession(XrSession)
{
    sAttached = false;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL CreateReferenceSpace(XrSession, const XrReferenceSpaceCreateInfo*, XrSpace* pOut)
{
    *pOut = reinterpret_cast<XrSpace>(new Space{0});
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL CreateActionSpace(XrSession, const XrActionSpaceCreateInfo* pInfo, XrSpace* pOut)
{
    *pOut = reinterpret_cast<XrSpace>(new Space{sPathNames[pInfo->subactionPath] == "/user/hand/left" ? 1 : 2});
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL DestroySpace(XrSpace)
{
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL Formats(XrSession, uint32_t room, uint32_t* pCount, int64_t* pOut)
{
    if (Vulkan())
    {
        return Count<int64_t>({VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_R8G8B8A8_UNORM}, room, pCount, pOut);
    }
    return Count<int64_t>({GL_RGBA16F, GL_SRGB8_ALPHA8, GL_RGBA8}, room, pCount, pOut);
}
VkDeviceMemory VulkanMemory(const VkMemoryRequirements& needs, VkMemoryPropertyFlags want)
{
    VkPhysicalDeviceMemoryProperties have;
    vkGetPhysicalDeviceMemoryProperties(sVk.physicalDevice, &have);
    VkMemoryAllocateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    info.allocationSize = needs.size;
    while (info.memoryTypeIndex + 1 < have.memoryTypeCount &&
           (!(needs.memoryTypeBits & (1u << info.memoryTypeIndex)) ||
            (have.memoryTypes[info.memoryTypeIndex].propertyFlags & want) != want))
    {
        info.memoryTypeIndex++;
    }
    VkDeviceMemory memory = VK_NULL_HANDLE;
    vkAllocateMemory(sVk.device, &info, nullptr, &memory);
    return memory;
}
void VulkanPictures(const XrSwapchainCreateInfo* pInfo, Chain* pChain)
{
    if (!(pInfo->usageFlags & XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT))
    {
        Bad("Vulkan pictures that nothing may be copied into", XR_ERROR_VALIDATION_FAILURE);
    }
    pChain->mPictures.resize(3);
    for (VkImage& image : pChain->mPictures)
    {
        VkImageCreateInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = static_cast<VkFormat>(pInfo->format);
        info.extent = {pInfo->width, pInfo->height, 1};
        info.mipLevels = info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        vkCreateImage(sVk.device, &info, nullptr, &image);
        VkMemoryRequirements needs;
        vkGetImageMemoryRequirements(sVk.device, image, &needs);
        vkBindImageMemory(sVk.device, image, VulkanMemory(needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT), 0);
    }
}
// The pixels of a released picture, which has to lie in the layout OpenXR asks for.
void VulkanRead(VkImage image, int width, int height, std::vector<unsigned char>* pOut)
{
    VkBufferCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = pOut->size();
    info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VkBuffer buffer;
    vkCreateBuffer(sVk.device, &info, nullptr, &buffer);
    VkMemoryRequirements needs;
    vkGetBufferMemoryRequirements(sVk.device, buffer, &needs);
    const VkDeviceMemory memory = VulkanMemory(needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    vkBindBufferMemory(sVk.device, buffer, memory, 0);
    VkCommandBufferAllocateInfo allocate = {};
    allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate.commandPool = sVkPool;
    allocate.commandBufferCount = 1;
    VkCommandBuffer commands;
    vkAllocateCommandBuffers(sVk.device, &allocate, &commands);
    VkCommandBufferBeginInfo begin = {};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    vkBeginCommandBuffer(commands, &begin);
    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                         &barrier);
    VkBufferImageCopy copy = {};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                         &barrier);
    vkEndCommandBuffer(commands);
    VkSubmitInfo submit = {};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &commands;
    vkQueueSubmit(sVkQueue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(sVkQueue);
    void* pData = nullptr;
    if (vkMapMemory(sVk.device, memory, 0, VK_WHOLE_SIZE, 0, &pData) == VK_SUCCESS)
    {
        memcpy(pOut->data(), pData, pOut->size());
    }
    vkDestroyBuffer(sVk.device, buffer, nullptr);
    vkFreeMemory(sVk.device, memory, nullptr);
}
XRAPI_ATTR XrResult XRAPI_CALL CreateSwapchain(XrSession, const XrSwapchainCreateInfo* pInfo, XrSwapchain* pOut)
{
    Chain* pChain = new Chain;
    pChain->mW = static_cast<int>(pInfo->width);
    pChain->mH = static_cast<int>(pInfo->height);
    if (Vulkan())
    {
        VulkanPictures(pInfo, pChain);
        fprintf(stderr, "[mock] Vulkan swapchain %dx%d, format %lld\n", pChain->mW, pChain->mH, static_cast<long long>(pInfo->format));
        *pOut = reinterpret_cast<XrSwapchain>(pChain);
        return XR_SUCCESS;
    }
    pChain->mImages.resize(3);
    GLint was = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &was);
    glGenTextures(3, pChain->mImages.data());
    for (GLuint image : pChain->mImages)
    {
        glBindTexture(GL_TEXTURE_2D, image);
        Gl<PFNGLTEXSTORAGE2DPROC>("glTexStorage2D")(GL_TEXTURE_2D, 1, static_cast<GLenum>(pInfo->format), pChain->mW,
                                                    pChain->mH);
    }
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(was));
    fprintf(stderr, "[mock] swapchain %dx%d, format 0x%llx\n", pChain->mW, pChain->mH,
            static_cast<unsigned long long>(pInfo->format));
    *pOut = reinterpret_cast<XrSwapchain>(pChain);
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL DestroySwapchain(XrSwapchain)
{
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL SwapchainImages(XrSwapchain chain, uint32_t room, uint32_t* pCount, XrSwapchainImageBaseHeader* pOut)
{
    const Chain& c = *reinterpret_cast<Chain*>(chain);
    *pCount = static_cast<uint32_t>(c.mImages.size() + c.mPictures.size());
    for (size_t i = 0; room >= c.mPictures.size() && i < c.mPictures.size(); i++)
    {
        reinterpret_cast<XrSwapchainImageVulkanKHR*>(pOut)[i].image = c.mPictures[i];
    }
    for (size_t i = 0; room >= c.mImages.size() && i < c.mImages.size(); i++)
    {
        reinterpret_cast<XrSwapchainImageOpenGLKHR*>(pOut)[i].image = c.mImages[i];
    }
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL Acquire(XrSwapchain chain, const XrSwapchainImageAcquireInfo*, uint32_t* pIndex)
{
    Chain& c = *reinterpret_cast<Chain*>(chain);
    if (c.mAcquired >= 0)
    {
        return Bad("a second picture acquired before the first was released", XR_ERROR_CALL_ORDER_INVALID);
    }
    c.mAcquired = c.mNext;
    c.mNext = (c.mNext + 1) % static_cast<int>(c.mImages.size() + c.mPictures.size());
    *pIndex = static_cast<uint32_t>(c.mAcquired);
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL WaitImage(XrSwapchain chain, const XrSwapchainImageWaitInfo*)
{
    Chain& c = *reinterpret_cast<Chain*>(chain);
    c.mWaited = c.mAcquired >= 0;
    return c.mWaited ? XR_SUCCESS : Bad("a wait with no picture acquired", XR_ERROR_CALL_ORDER_INVALID);
}
XRAPI_ATTR XrResult XRAPI_CALL Release(XrSwapchain chain, const XrSwapchainImageReleaseInfo*)
{
    Chain& c = *reinterpret_cast<Chain*>(chain);
    if (!c.mWaited)
    {
        return Bad("a release with no wait", XR_ERROR_CALL_ORDER_INVALID);
    }
    c.mReleased = c.mAcquired;
    c.mAcquired = -1;
    c.mWaited = false;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL PollEvent(XrInstance, XrEventDataBuffer* pOut)
{
    if (sEvents.empty())
    {
        return XR_EVENT_UNAVAILABLE;
    }
    XrEventDataSessionStateChanged change = {};
    change.type = XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED;
    change.session = kSession;
    change.state = sEvents.front();
    change.time = Now();
    sEvents.pop_front();
    fprintf(stderr, "[mock] state %d\n", change.state);
    memcpy(static_cast<void*>(pOut), &change, sizeof(change));
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL BeginSession(XrSession, const XrSessionBeginInfo*)
{
    sRunning = true;
    sRuns++;
    sFrame = 0;
    sEvents.insert(sEvents.end(), {XR_SESSION_STATE_SYNCHRONIZED, XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_FOCUSED});
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL EndSession(XrSession)
{
    if (!sRunning)
    {
        return Bad("a session ended that does not run", XR_ERROR_SESSION_NOT_RUNNING);
    }
    sRunning = false;
    sEvents.push_back(XR_SESSION_STATE_IDLE);
    sEvents.push_back(sRuns < 2 ? XR_SESSION_STATE_READY : XR_SESSION_STATE_EXITING);
    fprintf(stderr, "[mock] run %d over: %d frames with eyes, %d flat, %d buzzes, %zu profiles, %d errors\n", sRuns, sEyeFrames,
            sFlatFrames, sBuzzes, sProfiles.size(), sErrors);
    return XR_SUCCESS;
}
int RunFrames()
{
    const char* pFrames = getenv("REG2_MOCK_FRAMES");
    return pFrames ? atoi(pFrames) : 900;
}
XRAPI_ATTR XrResult XRAPI_CALL WaitFrame(XrSession, const XrFrameWaitInfo*, XrFrameState* pOut)
{
    if (!sRunning)
    {
        return Bad("a frame waited for while no session runs", XR_ERROR_SESSION_NOT_RUNNING);
    }
    if (sWaited)
    {
        return Bad("a second wait with no begin between", XR_ERROR_CALL_ORDER_INVALID);
    }
    static int64_t sNext;
    const int64_t period = 1000000000 / Number("REG2_MOCK_HZ", 90);
    sNext = sNext + period > Now() ? sNext + period : Now();
    std::this_thread::sleep_for(std::chrono::nanoseconds(sNext - Now()));
    pOut->predictedDisplayTime = Now() + 2 * period;
    pOut->predictedDisplayPeriod = period;
    // The first frames of a session are not to be drawn, as with a real headset.
    pOut->shouldRender = sFrame > 5 ? XR_TRUE : XR_FALSE;
    sWaited = true;
    sFrame++;
    if (sFrame == RunFrames())
    {
        sEvents.insert(sEvents.end(), {XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_SYNCHRONIZED, XR_SESSION_STATE_STOPPING});
    }
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL BeginFrame(XrSession, const XrFrameBeginInfo*)
{
    if (!sWaited || sBegun)
    {
        return Bad("a frame begun out of order", XR_ERROR_CALL_ORDER_INVALID);
    }
    sWaited = false;
    sBegun = true;
    return XR_SUCCESS;
}
void Dump(XrSwapchain chain, const std::string& path)
{
    const Chain& c = *reinterpret_cast<Chain*>(chain);
    std::vector<unsigned char> pixels(static_cast<size_t>(c.mW) * static_cast<size_t>(c.mH) * 4);
    if (Vulkan())
    {
        VulkanRead(c.mPictures[static_cast<size_t>(c.mReleased)], c.mW, c.mH, &pixels);
    }
    else
    {
        GLint was = 0;
        GLuint fbo = 0;
        const auto bind = Gl<PFNGLBINDFRAMEBUFFERPROC>("glBindFramebuffer");
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &was);
        Gl<PFNGLGENFRAMEBUFFERSPROC>("glGenFramebuffers")(1, &fbo);
        bind(GL_READ_FRAMEBUFFER, fbo);
        Gl<PFNGLFRAMEBUFFERTEXTURE2DPROC>("glFramebufferTexture2D")(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                                                    c.mImages[static_cast<size_t>(c.mReleased)], 0);
        glReadPixels(0, 0, c.mW, c.mH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        bind(GL_READ_FRAMEBUFFER, static_cast<GLuint>(was));
        Gl<PFNGLDELETEFRAMEBUFFERSPROC>("glDeleteFramebuffers")(1, &fbo);
    }
    if (FILE* pFile = fopen(path.c_str(), "wb"))
    {
        fprintf(pFile, "P6\n%d %d\n255\n", c.mW, c.mH);
        for (int row = c.mH - 1; row >= 0; row--)
        {
            const int y = Vulkan() ? c.mH - 1 - row : row; // Vulkan's first row is the top one
            for (int x = 0; x < c.mW; x++)
            {
                fwrite(&pixels[(static_cast<size_t>(y) * static_cast<size_t>(c.mW) + static_cast<size_t>(x)) * 4], 1, 3, pFile);
            }
        }
        fclose(pFile);
    }
}
XRAPI_ATTR XrResult XRAPI_CALL EndFrame(XrSession, const XrFrameEndInfo* pInfo)
{
    if (!sBegun)
    {
        return Bad("a frame ended that was not begun", XR_ERROR_CALL_ORDER_INVALID);
    }
    sBegun = false;
    const char* pDump = sRuns == 1 && sFrame == RunFrames() - 2 ? getenv("REG2_MOCK_DUMP") : nullptr;
    bool eyes = false;
    for (uint32_t i = 0; i < pInfo->layerCount; i++)
    {
        const XrCompositionLayerBaseHeader* pLayer = pInfo->layers[i];
        const auto check = [](const XrSwapchainSubImage& image) {
            const Chain& c = *reinterpret_cast<Chain*>(image.swapchain);
            if (c.mReleased < 0 || c.mAcquired >= 0 || image.imageRect.extent.width > c.mW || image.imageRect.extent.height > c.mH)
            {
                fprintf(stderr, "[mock] picture %dx%d, rectangle %dx%d, released %d, acquired %d\n", c.mW, c.mH,
                        image.imageRect.extent.width, image.imageRect.extent.height, c.mReleased, c.mAcquired);
                Bad("a layer's picture is not released or the rectangle leaves it", XR_ERROR_SWAPCHAIN_RECT_INVALID);
            }
        };
        if (pLayer->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION)
        {
            const XrCompositionLayerProjection& p = *reinterpret_cast<const XrCompositionLayerProjection*>(pLayer);
            const bool first = !eyes; // the second is what lies over the eyes
            eyes = true;
            for (uint32_t eye = 0; eye < p.viewCount; eye++)
            {
                check(p.views[eye].subImage);
                if (pDump && first)
                {
                    Dump(p.views[eye].subImage.swapchain, std::string(pDump) + "_eye" + std::to_string(eye) + ".ppm");
                }
            }
        }
        else if (pLayer->type == XR_TYPE_COMPOSITION_LAYER_QUAD)
        {
            const XrCompositionLayerQuad& q = *reinterpret_cast<const XrCompositionLayerQuad*>(pLayer);
            check(q.subImage);
            if (pDump)
            {
                fprintf(stderr, "[mock] quad %.2fx%.2f m at %.2f %.2f %.2f\n", q.size.width, q.size.height, q.pose.position.x,
                        q.pose.position.y, q.pose.position.z);
                Dump(q.subImage.swapchain, std::string(pDump) + "_quad.ppm");
            }
        }
    }
    (eyes ? sEyeFrames : sFlatFrames) += pInfo->layerCount ? 1 : 0;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL LocateViews(XrSession, const XrViewLocateInfo*, XrViewState* pState, uint32_t room,
                                           uint32_t* pCount, XrView* pViews)
{
    *pCount = 2;
    pState->viewStateFlags = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
    for (uint32_t eye = 0; room >= 2 && eye < 2; eye++)
    {
        // The head is not at the room's origin and looks a little left: the game has to centre itself on it.
        const float half = 0.2f;
        pViews[eye].pose = {{0.0f, sinf(half), 0.0f, cosf(half)}, {0.3f + (eye ? 0.032f : -0.032f), 1.1f, 0.4f}};
        pViews[eye].fov = {eye ? -0.70f : -0.94f, eye ? 0.94f : 0.70f, 0.75f, -0.87f};
    }
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL StringToPath(XrInstance, const char* pText, XrPath* pOut)
{
    XrPath& path = sPaths[pText];
    if (!path)
    {
        path = sPathNames.size();
        sPathNames.push_back(pText);
    }
    *pOut = path;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL PathToString(XrInstance, XrPath path, uint32_t room, uint32_t* pCount, char* pOut)
{
    *pCount = static_cast<uint32_t>(sPathNames[path].size() + 1);
    if (room >= *pCount)
    {
        memcpy(pOut, sPathNames[path].c_str(), *pCount);
    }
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL CreateActionSet(XrInstance, const XrActionSetCreateInfo*, XrActionSet* pOut)
{
    *pOut = reinterpret_cast<XrActionSet>(0xA5);
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL DestroyActionSet(XrActionSet)
{
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL CreateAction(XrActionSet, const XrActionCreateInfo* pInfo, XrAction* pOut)
{
    *pOut = reinterpret_cast<XrAction>(new Action{pInfo->actionName, pInfo->actionType});
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL DestroyAction(XrAction)
{
    return XR_SUCCESS;
}

// What each controller has, from the OpenXR specification: a binding to anything else makes a runtime refuse the lot.
// "left:" and "right:" say that only that hand has it.
const std::map<std::string, std::vector<std::string>> kHas = {
    {"/interaction_profiles/khr/simple_controller", {"/input/select/click", "/input/menu/click"}},
    {"/interaction_profiles/oculus/touch_controller",
     {"left:/input/x/click", "left:/input/x/touch", "left:/input/y/click", "left:/input/y/touch", "left:/input/menu/click",
      "right:/input/a/click", "right:/input/a/touch", "right:/input/b/click", "right:/input/b/touch", "/input/squeeze/value",
      "/input/trigger/value", "/input/trigger/touch", "/input/thumbstick", "/input/thumbstick/click", "/input/thumbstick/touch",
      "/input/thumbrest/touch"}},
    {"/interaction_profiles/meta/touch_controller_plus",
     {"left:/input/x/click", "left:/input/x/touch", "left:/input/y/click", "left:/input/y/touch", "left:/input/menu/click",
      "right:/input/a/click", "right:/input/a/touch", "right:/input/b/click", "right:/input/b/touch", "/input/squeeze/value",
      "/input/trigger/value", "/input/trigger/touch", "/input/thumbstick", "/input/thumbstick/click", "/input/thumbstick/touch",
      "/input/thumbrest/touch"}},
    {"/interaction_profiles/valve/index_controller",
     {"/input/a/click", "/input/a/touch", "/input/b/click", "/input/b/touch", "/input/squeeze/value", "/input/squeeze/force",
      "/input/trigger/click", "/input/trigger/value", "/input/trigger/touch", "/input/thumbstick", "/input/thumbstick/click",
      "/input/thumbstick/touch", "/input/trackpad", "/input/trackpad/force", "/input/trackpad/touch"}},
    {"/interaction_profiles/microsoft/motion_controller",
     {"/input/menu/click", "/input/squeeze/click", "/input/trigger/value", "/input/thumbstick", "/input/thumbstick/click",
      "/input/trackpad", "/input/trackpad/click", "/input/trackpad/touch"}},
    {"/interaction_profiles/htc/vive_controller",
     {"/input/menu/click", "/input/squeeze/click", "/input/trigger/click", "/input/trigger/value", "/input/trackpad",
      "/input/trackpad/click", "/input/trackpad/touch"}},
};
XRAPI_ATTR XrResult XRAPI_CALL SuggestBindings(XrInstance, const XrInteractionProfileSuggestedBinding* pInfo)
{
    const std::string profile = sPathNames[pInfo->interactionProfile];
    const auto has = kHas.find(profile);
    if (has == kHas.end())
    {
        return Bad(("unknown controller " + profile).c_str(), XR_ERROR_PATH_UNSUPPORTED);
    }
    for (uint32_t i = 0; i < pInfo->countSuggestedBindings; i++)
    {
        const std::string path = sPathNames[pInfo->suggestedBindings[i].binding];
        const bool left = path.rfind("/user/hand/left/", 0) == 0, right = path.rfind("/user/hand/right/", 0) == 0;
        const std::string rest = left ? path.substr(15) : right ? path.substr(16) : std::string();
        bool ok = rest == "/input/grip/pose" || rest == "/input/aim/pose" || rest == "/output/haptic";
        for (const std::string& one : has->second)
        {
            ok = ok || one == rest || one == (left ? "left:" : "right:") + rest;
        }
        if (!ok)
        {
            return Bad((profile + " has no " + path).c_str(), XR_ERROR_PATH_UNSUPPORTED);
        }
    }
    sProfiles.insert(profile);
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL AttachSets(XrSession, const XrSessionActionSetsAttachInfo*)
{
    if (sAttached)
    {
        return Bad("the action sets are attached twice", XR_ERROR_ACTIONSETS_ALREADY_ATTACHED);
    }
    sAttached = true;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL SyncActions(XrSession, const XrActionsSyncInfo*)
{
    return XR_SUCCESS;
}
bool Left(const XrActionStateGetInfo* pInfo)
{
    return sPathNames[pInfo->subactionPath] == "/user/hand/left";
}
XRAPI_ATTR XrResult XRAPI_CALL GetBoolean(XrSession, const XrActionStateGetInfo* pInfo, XrActionStateBoolean* pOut)
{
    const Action& action = *reinterpret_cast<Action*>(pInfo->action);
    pOut->isActive = action.mName == "menu" && !Left(pInfo) ? XR_FALSE : XR_TRUE;
    pOut->currentState = action.mName == "trigger_touch" ? XR_TRUE : XR_FALSE;
    return action.mType == XR_ACTION_TYPE_BOOLEAN_INPUT ? XR_SUCCESS : Bad("boolean asked of another kind", XR_ERROR_ACTION_TYPE_MISMATCH);
}
XRAPI_ATTR XrResult XRAPI_CALL GetFloat(XrSession, const XrActionStateGetInfo* pInfo, XrActionStateFloat* pOut)
{
    const Action& action = *reinterpret_cast<Action*>(pInfo->action);
    pOut->isActive = XR_TRUE;
    // The right trigger is pulled for a second in every two: the fists swing, a gun fires.
    pOut->currentState = action.mName == "trigger" && !Left(pInfo) && (sFrame / 90) % 2 ? 1.0f : 0.0f;
    return action.mType == XR_ACTION_TYPE_FLOAT_INPUT ? XR_SUCCESS : Bad("float asked of another kind", XR_ERROR_ACTION_TYPE_MISMATCH);
}
XRAPI_ATTR XrResult XRAPI_CALL GetVector(XrSession, const XrActionStateGetInfo* pInfo, XrActionStateVector2f* pOut)
{
    const Action& action = *reinterpret_cast<Action*>(pInfo->action);
    pOut->isActive = XR_TRUE;
    pOut->currentState = {0.0f, Left(pInfo) && sFrame > 200 && sFrame < 260 ? 1.0f : 0.0f};
    return action.mType == XR_ACTION_TYPE_VECTOR2F_INPUT ? XR_SUCCESS : Bad("vector asked of another kind", XR_ERROR_ACTION_TYPE_MISMATCH);
}
XRAPI_ATTR XrResult XRAPI_CALL LocateSpace(XrSpace space, XrSpace, XrTime, XrSpaceLocation* pOut)
{
    const Space& s = *reinterpret_cast<Space*>(space);
    pOut->locationFlags = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT |
                          XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
    const float half = 0.2f;
    const float side = s.mWhat == 1 ? -0.2f : 0.2f, ahead = 0.4f;
    pOut->pose = {{0.0f, sinf(half), 0.0f, cosf(half)},
                  {0.3f + side * cosf(2 * half) - ahead * sinf(2 * half), 0.8f, 0.4f - side * sinf(2 * half) - ahead * cosf(2 * half)}};
    if (XrSpaceVelocity* pSpeed = static_cast<XrSpaceVelocity*>(pOut->next))
    {
        pSpeed->velocityFlags = XR_SPACE_VELOCITY_LINEAR_VALID_BIT | XR_SPACE_VELOCITY_ANGULAR_VALID_BIT;
        pSpeed->linearVelocity = pSpeed->angularVelocity = {0.0f, 0.0f, 0.0f};
    }
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL Haptic(XrSession, const XrHapticActionInfo*, const XrHapticBaseHeader* pData)
{
    const XrHapticVibration& shake = *reinterpret_cast<const XrHapticVibration*>(pData);
    if (!(shake.amplitude >= 0.0f && shake.amplitude <= 1.0f) || shake.duration < 0)
    {
        return Bad("a buzz out of range", XR_ERROR_VALIDATION_FAILURE);
    }
    sBuzzes++;
    return XR_SUCCESS;
}

// The controllers of a Quest, as `SuggestBindings` is given them.
XRAPI_ATTR XrResult XRAPI_CALL CurrentProfile(XrSession, XrPath, XrInteractionProfileState* pOut)
{
    return StringToPath(XR_NULL_HANDLE, "/interaction_profiles/oculus/touch_controller", &pOut->interactionProfile);
}

XRAPI_ATTR XrResult XRAPI_CALL GetProc(XrInstance, const char* pName, PFN_xrVoidFunction* pOut)
{
    static const std::map<std::string, PFN_xrVoidFunction> sTable = {
#define F(name, function) {#name, reinterpret_cast<PFN_xrVoidFunction>(static_cast<PFN_##name>(function))}
        F(xrGetInstanceProcAddr, GetProc),
        F(xrEnumerateInstanceExtensionProperties, EnumExtensions),
        F(xrCreateInstance, CreateInstance),
        F(xrDestroyInstance, DestroyInstance),
        F(xrGetInstanceProperties, InstanceProperties),
        F(xrGetSystem, GetSystem),
        F(xrGetSystemProperties, SystemProperties),
        F(xrEnumerateViewConfigurations, ViewConfigurations),
        F(xrEnumerateViewConfigurationViews, ViewConfigurationViews),
        F(xrGetOpenGLGraphicsRequirementsKHR, OpenGLNeeds),
        F(xrGetOpenGLESGraphicsRequirementsKHR, OpenGLESNeeds),
        F(xrGetVulkanGraphicsRequirementsKHR, VulkanNeeds),
        F(xrGetVulkanInstanceExtensionsKHR, VulkanInstanceNames),
        F(xrGetVulkanDeviceExtensionsKHR, VulkanNames),
        F(xrGetVulkanGraphicsDeviceKHR, VulkanDevice),
        F(xrCreateSession, CreateSession),
        F(xrDestroySession, DestroySession),
        F(xrCreateReferenceSpace, CreateReferenceSpace),
        F(xrCreateActionSpace, CreateActionSpace),
        F(xrDestroySpace, DestroySpace),
        F(xrEnumerateSwapchainFormats, Formats),
        F(xrCreateSwapchain, CreateSwapchain),
        F(xrDestroySwapchain, DestroySwapchain),
        F(xrEnumerateSwapchainImages, SwapchainImages),
        F(xrAcquireSwapchainImage, Acquire),
        F(xrWaitSwapchainImage, WaitImage),
        F(xrReleaseSwapchainImage, Release),
        F(xrPollEvent, PollEvent),
        F(xrBeginSession, BeginSession),
        F(xrEndSession, EndSession),
        F(xrWaitFrame, WaitFrame),
        F(xrBeginFrame, BeginFrame),
        F(xrEndFrame, EndFrame),
        F(xrLocateViews, LocateViews),
        F(xrStringToPath, StringToPath),
        F(xrPathToString, PathToString),
        F(xrCreateActionSet, CreateActionSet),
        F(xrDestroyActionSet, DestroyActionSet),
        F(xrCreateAction, CreateAction),
        F(xrDestroyAction, DestroyAction),
        F(xrSuggestInteractionProfileBindings, SuggestBindings),
        F(xrAttachSessionActionSets, AttachSets),
        F(xrGetCurrentInteractionProfile, CurrentProfile),
        F(xrSyncActions, SyncActions),
        F(xrGetActionStateBoolean, GetBoolean),
        F(xrGetActionStateFloat, GetFloat),
        F(xrGetActionStateVector2f, GetVector),
        F(xrLocateSpace, LocateSpace),
        F(xrApplyHapticFeedback, Haptic),
#undef F
    };
    const auto at = sTable.find(pName);
    *pOut = at == sTable.end() ? nullptr : at->second;
    return *pOut ? XR_SUCCESS : XR_ERROR_FUNCTION_UNSUPPORTED;
}
} // namespace

extern "C" __attribute__((visibility("default"))) XRAPI_ATTR XrResult XRAPI_CALL
xrNegotiateLoaderRuntimeInterface(const XrNegotiateLoaderInfo*, XrNegotiateRuntimeRequest* pRequest)
{
    pRequest->runtimeInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    pRequest->runtimeApiVersion = XR_MAKE_VERSION(1, 0, 34);
    pRequest->getInstanceProcAddr = GetProc;
    return XR_SUCCESS;
}
