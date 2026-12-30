// reG2-3D, PLAN-VR: the headset on the Vulkan renderer's device (see xr_vulkan.hpp). Windows builds only.
#if defined(REG2_VR) && defined(REG2_VR_VULKAN)

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>

#include "xr_vulkan.hpp"

#include "gl_funcs.hpp"
#include "pass3d.hpp"
#include "vk3d.hpp"

#define XR_USE_GRAPHICS_API_VULKAN
#include <openxr/openxr_platform.h>

#include <SDL3/SDL.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

void port_LogText(const char* text); // compat/src/log.cpp

namespace PortVR
{
namespace VulkanBridge
{
namespace
{
#define REG2_VK_INSTANCE_FUNCS(X)                                                                                      \
    X(vkGetDeviceProcAddr)                                                                                             \
    X(vkGetPhysicalDeviceProperties)                                                                                   \
    X(vkGetPhysicalDeviceMemoryProperties)
#define REG2_VK_DEVICE_FUNCS(X)                                                                                        \
    X(vkDeviceWaitIdle)                                                                                                \
    X(vkCreateCommandPool)                                                                                             \
    X(vkDestroyCommandPool)                                                                                            \
    X(vkAllocateCommandBuffers)                                                                                        \
    X(vkBeginCommandBuffer)                                                                                            \
    X(vkEndCommandBuffer)                                                                                              \
    X(vkCmdPipelineBarrier)                                                                                            \
    X(vkCmdBlitImage)                                                                                                  \
    X(vkQueueSubmit)                                                                                                   \
    X(vkCreateFence)                                                                                                   \
    X(vkDestroyFence)                                                                                                  \
    X(vkWaitForFences)                                                                                                 \
    X(vkResetFences)                                                                                                   \
    X(vkCreateSemaphore)                                                                                               \
    X(vkDestroySemaphore)                                                                                              \
    X(vkCreateImage)                                                                                                   \
    X(vkDestroyImage)                                                                                                  \
    X(vkGetImageMemoryRequirements)                                                                                    \
    X(vkAllocateMemory)                                                                                                \
    X(vkFreeMemory)                                                                                                    \
    X(vkBindImageMemory)                                                                                               \
    X(vkGetMemoryWin32HandleKHR)                                                                                       \
    X(vkGetSemaphoreWin32HandleKHR)
struct Functions
{
#define X(name) PFN_##name name = nullptr;
    REG2_VK_INSTANCE_FUNCS(X)
    REG2_VK_DEVICE_FUNCS(X)
#undef X
};
Functions vk;

// GL_EXT_memory_object_win32 and GL_EXT_semaphore_win32, which are not in the renderer's table.
const GLenum kDedicatedMemory = 0x9581, kOpaqueWin32 = 0x9587, kLayoutGeneral = 0x958D;
struct GlFunctions
{
    void(APIENTRY* mCreateMemory)(GLsizei, GLuint*) = nullptr;
    void(APIENTRY* mMemoryParameter)(GLuint, GLenum, const GLint*) = nullptr;
    void(APIENTRY* mImportMemory)(GLuint, GLuint64, GLenum, void*) = nullptr;
    void(APIENTRY* mTextureStorage)(GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLuint, GLuint64) = nullptr;
    void(APIENTRY* mGenSemaphores)(GLsizei, GLuint*) = nullptr;
    void(APIENTRY* mImportSemaphore)(GLuint, GLenum, void*) = nullptr;
    void(APIENTRY* mSignalSemaphore)(GLuint, GLuint, const GLuint*, GLuint, const GLuint*, const GLenum*) = nullptr;
    void(APIENTRY* mDeleteMemory)(GLsizei, const GLuint*) = nullptr;
    void(APIENTRY* mDeleteSemaphores)(GLsizei, const GLuint*) = nullptr;
    void(APIENTRY* mFlush)() = nullptr;
    void(APIENTRY* mFinish)() = nullptr;
};
GlFunctions sGl;

struct Shared
{
    int mW = 0, mH = 0;
    std::vector<VkImage> mPictures; // the headset's
    VkImage mImage = VK_NULL_HANDLE; // the one OpenGL draws into
    VkDeviceMemory mMemory = VK_NULL_HANDLE;
    GLuint mTexture = 0, mMemoryGl = 0;
    VkSemaphore mDrawn = VK_NULL_HANDLE; // OpenGL is done with it; without one the bridge waits with glFinish
    GLuint mDrawnGl = 0;
    VkCommandBuffer mCommands = VK_NULL_HANDLE;
    VkFence mCopied = VK_NULL_HANDLE;
};
std::vector<Shared> sShared;
Shared sMirror[2]; // what the window shows of the headset: written by one frame, read by the next
int sMirrorNow;

PFN_xrGetInstanceProcAddr sGetProc;
XrInstance sXrInstance = XR_NULL_HANDLE;
VkPhysicalDevice sPhysical = VK_NULL_HANDLE;
VkDevice sDevice = VK_NULL_HANDLE;
VkQueue sQueue = VK_NULL_HANDLE;
VkCommandPool sPool = VK_NULL_HANDLE;
XrGraphicsBindingVulkanKHR sBinding = {XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR};

void Log(const char* pFormat, ...)
{
    char text[512];
    va_list args;
    va_start(args, pFormat);
    vsnprintf(text, sizeof(text), pFormat, args);
    va_end(args);
    fputs(text, stderr);
    port_LogText(text);
}

template <class T> bool XrFunction(const char* pName, T* pOut)
{
    return XR_SUCCEEDED(sGetProc(sXrInstance, pName, reinterpret_cast<PFN_xrVoidFunction*>(pOut))) && *pOut;
}

template <class T> bool GlFunction(const char* pName, T* pOut)
{
    *pOut = reinterpret_cast<T>(SDL_GL_GetProcAddress(pName));
    return *pOut != nullptr;
}

// The runtime's list of extensions: names with a space between.
template <class T> bool Names(T function, XrSystemId system, std::vector<std::string>* pOut)
{
    uint32_t size = 0;
    if (XR_FAILED(function(sXrInstance, system, 0, &size, nullptr)))
    {
        return false;
    }
    std::string text(size, '\0');
    if (size && XR_FAILED(function(sXrInstance, system, size, &size, &text[0])))
    {
        return false;
    }
    std::string name;
    for (const char c : text + " ")
    {
        if (c != ' ' && c != '\0')
        {
            name += c;
            continue;
        }
        if (!name.empty())
        {
            pOut->push_back(name);
        }
        name.clear();
    }
    return true;
}

bool LoadGl()
{
    if (!SDL_GL_ExtensionSupported("GL_EXT_memory_object_win32") ||
        !GlFunction("glCreateMemoryObjectsEXT", &sGl.mCreateMemory) ||
        !GlFunction("glMemoryObjectParameterivEXT", &sGl.mMemoryParameter) ||
        !GlFunction("glImportMemoryWin32HandleEXT", &sGl.mImportMemory) ||
        !GlFunction("glDeleteMemoryObjectsEXT", &sGl.mDeleteMemory) ||
        !GlFunction("glTexStorageMem2DEXT", &sGl.mTextureStorage) || !GlFunction("glFlush", &sGl.mFlush) ||
        !GlFunction("glFinish", &sGl.mFinish))
    {
        Log("[vr] OpenGL cannot share its pictures with Vulkan (GL_EXT_memory_object_win32)\n");
        return false;
    }
    if (!SDL_GL_ExtensionSupported("GL_EXT_semaphore_win32") || !GlFunction("glGenSemaphoresEXT", &sGl.mGenSemaphores) ||
        !GlFunction("glImportSemaphoreWin32HandleEXT", &sGl.mImportSemaphore) ||
        !GlFunction("glDeleteSemaphoresEXT", &sGl.mDeleteSemaphores) ||
        !GlFunction("glSignalSemaphoreEXT", &sGl.mSignalSemaphore))
    {
        sGl.mSignalSemaphore = nullptr;
    }
    return true;
}

void Barrier(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags before,
             VkAccessFlags after, VkPipelineStageFlags stageBefore, VkPipelineStageFlags stageAfter)
{
    VkImageMemoryBarrier barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcAccessMask = before;
    barrier.dstAccessMask = after;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vk.vkCmdPipelineBarrier(commands, stageBefore, stageAfter, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

bool Begin(VkCommandBuffer commands)
{
    VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    return vk.vkBeginCommandBuffer(commands, &begin) == VK_SUCCESS;
}

bool Submit(Shared* pShared, bool waitForGl)
{
    if (vk.vkEndCommandBuffer(pShared->mCommands) != VK_SUCCESS)
    {
        return false;
    }
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &pShared->mCommands;
    submit.waitSemaphoreCount = waitForGl ? 1 : 0;
    submit.pWaitSemaphores = &pShared->mDrawn;
    submit.pWaitDstStageMask = &stage;
    vk.vkResetFences(sDevice, 1, &pShared->mCopied);
    const VkResult result = vk.vkQueueSubmit(sQueue, 1, &submit, pShared->mCopied);
    if (result != VK_SUCCESS)
    {
        static bool sSaid;
        if (!sSaid)
        {
            Log("[vr] vkQueueSubmit failed (%d)\n", result);
        }
        sSaid = true;
        return false;
    }
    return true;
}

// The picture both sides know: an image of Vulkan whose memory OpenGL takes as a texture's.
bool MakeImage(Shared* pShared, VkFormat format)
{
    VkExternalMemoryImageCreateInfo external = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
    external.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.pNext = &external;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {static_cast<uint32_t>(pShared->mW), static_cast<uint32_t>(pShared->mH), 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                 VK_IMAGE_USAGE_SAMPLED_BIT;
    VkResult result = vk.vkCreateImage(sDevice, &info, nullptr, &pShared->mImage);
    if (result != VK_SUCCESS)
    {
        Log("[vr] the shared picture is not made (%d)\n", result);
        return false;
    }
    VkMemoryRequirements needs;
    vk.vkGetImageMemoryRequirements(sDevice, pShared->mImage, &needs);
    VkPhysicalDeviceMemoryProperties memory;
    vk.vkGetPhysicalDeviceMemoryProperties(sPhysical, &memory);
    uint32_t type = 0;
    while (type < memory.memoryTypeCount && !((needs.memoryTypeBits & (1u << type)) &&
                                              (memory.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)))
    {
        type++;
    }
    VkMemoryDedicatedAllocateInfo dedicated = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    dedicated.image = pShared->mImage;
    VkExportMemoryAllocateInfo exported = {VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO};
    exported.pNext = &dedicated;
    exported.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    VkMemoryAllocateInfo allocate = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocate.pNext = &exported;
    allocate.allocationSize = needs.size;
    allocate.memoryTypeIndex = type;
    VkDeviceMemory& block = pShared->mMemory;
    HANDLE handle = nullptr;
    VkMemoryGetWin32HandleInfoKHR get = {VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR};
    get.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    result = type < memory.memoryTypeCount ? vk.vkAllocateMemory(sDevice, &allocate, nullptr, &block) : VK_ERROR_OUT_OF_DEVICE_MEMORY;
    if (result == VK_SUCCESS)
    {
        result = vk.vkBindImageMemory(sDevice, pShared->mImage, block, 0);
    }
    if (result == VK_SUCCESS)
    {
        get.memory = block;
        result = vk.vkGetMemoryWin32HandleKHR(sDevice, &get, &handle);
    }
    if (result != VK_SUCCESS)
    {
        Log("[vr] the shared picture has no memory (%d)\n", result);
        return false;
    }

    const GLFuncs& gl = PortPass3D::Funcs();
    while (gl.glGetError() != GL_NO_ERROR) // earlier passes' errors would read as ours
    {
    }
    GLuint& object = pShared->mMemoryGl;
    const GLint yes = 1;
    sGl.mCreateMemory(1, &object);
    sGl.mMemoryParameter(object, kDedicatedMemory, &yes);
    sGl.mImportMemory(object, needs.size, kOpaqueWin32, handle);
    GLenum error = gl.glGetError();
    CloseHandle(handle);
    GLint was = 0;
    gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &was);
    gl.glGenTextures(1, &pShared->mTexture);
    gl.glBindTexture(GL_TEXTURE_2D, pShared->mTexture);
    if (error == GL_NO_ERROR)
    {
        sGl.mTextureStorage(GL_TEXTURE_2D, 1, format == VK_FORMAT_R8G8B8A8_SRGB ? GL_SRGB8_ALPHA8 : GL_RGBA8, pShared->mW,
                            pShared->mH, object, 0);
        error = gl.glGetError();
    }
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(was));
    if (error != GL_NO_ERROR)
    {
        Log("[vr] OpenGL does not take Vulkan's memory (0x%x)\n", error);
        return false;
    }
    return true;
}

// Without it the bridge works too, only slower: it waits for the graphics card.
void MakeSemaphore(Shared* pShared)
{
    if (!sGl.mSignalSemaphore)
    {
        return;
    }
    VkExportSemaphoreCreateInfo exported = {VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO};
    exported.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    VkSemaphoreCreateInfo info = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    info.pNext = &exported;
    HANDLE handle = nullptr;
    if (vk.vkCreateSemaphore(sDevice, &info, nullptr, &pShared->mDrawn) == VK_SUCCESS)
    {
        VkSemaphoreGetWin32HandleInfoKHR get = {VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR};
        get.semaphore = pShared->mDrawn;
        get.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        if (vk.vkGetSemaphoreWin32HandleKHR(sDevice, &get, &handle) != VK_SUCCESS)
        {
            handle = nullptr;
        }
    }
    if (handle)
    {
        sGl.mGenSemaphores(1, &pShared->mDrawnGl);
        sGl.mImportSemaphore(pShared->mDrawnGl, kOpaqueWin32, handle);
        CloseHandle(handle);
    }
    if (!handle || PortPass3D::Funcs().glGetError() != GL_NO_ERROR)
    {
        Log("[vr] OpenGL and Vulkan share no semaphore: each picture is waited for\n");
        pShared->mDrawnGl = 0;
    }
}

// The commands, the fence and the shared picture, brought into the layout OpenGL knows it in.
bool MakeShared(Shared* pShared, VkFormat format)
{
    VkCommandBufferAllocateInfo commands = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    commands.commandPool = sPool;
    commands.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commands.commandBufferCount = 1;
    VkFenceCreateInfo fence = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    if (vk.vkAllocateCommandBuffers(sDevice, &commands, &pShared->mCommands) != VK_SUCCESS ||
        vk.vkCreateFence(sDevice, &fence, nullptr, &pShared->mCopied) != VK_SUCCESS || !MakeImage(pShared, format) ||
        !Begin(pShared->mCommands))
    {
        return false;
    }
    Barrier(pShared->mCommands, pShared->mImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
            VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    return Submit(pShared, false);
}

void Destroy(Shared* pShared)
{
    if (pShared->mTexture)
    {
        PortPass3D::Funcs().glDeleteTextures(1, &pShared->mTexture);
    }
    if (pShared->mMemoryGl)
    {
        sGl.mDeleteMemory(1, &pShared->mMemoryGl);
    }
    if (pShared->mDrawnGl)
    {
        sGl.mDeleteSemaphores(1, &pShared->mDrawnGl);
    }
    vk.vkDestroySemaphore(sDevice, pShared->mDrawn, nullptr);
    vk.vkDestroyFence(sDevice, pShared->mCopied, nullptr);
    vk.vkDestroyImage(sDevice, pShared->mImage, nullptr);
    vk.vkFreeMemory(sDevice, pShared->mMemory, nullptr);
    *pShared = Shared();
}

// The graphics card the headset hangs on (PortVk3D::HeadsetNeeds).
PFN_xrGetVulkanGraphicsDeviceKHR sDeviceOf;
XrSystemId sSystemId;
void* CardOf(void* pInstance)
{
    VkPhysicalDevice device = VK_NULL_HANDLE;
    const XrResult found = sDeviceOf(sXrInstance, sSystemId, static_cast<VkInstance>(pInstance), &device);
    if (XR_FAILED(found))
    {
        Log("[vr] the headset names no graphics card (%d)\n", static_cast<int>(found));
        return nullptr;
    }
    return device;
}
} // namespace

const void* Open(PFN_xrGetInstanceProcAddr getProc, XrInstance instance, XrSystemId system)
{
    sGetProc = getProc;
    sXrInstance = instance;
    sSystemId = system;
    PFN_xrGetVulkanGraphicsRequirementsKHR needsOf = nullptr;
    PFN_xrGetVulkanInstanceExtensionsKHR instanceNames = nullptr;
    PFN_xrGetVulkanDeviceExtensionsKHR deviceNames = nullptr;
    if (!XrFunction("xrGetVulkanGraphicsRequirementsKHR", &needsOf) ||
        !XrFunction("xrGetVulkanInstanceExtensionsKHR", &instanceNames) ||
        !XrFunction("xrGetVulkanDeviceExtensionsKHR", &deviceNames) ||
        !XrFunction("xrGetVulkanGraphicsDeviceKHR", &sDeviceOf))
    {
        Log("[vr] the OpenXR runtime lacks a function of XR_KHR_vulkan_enable\n");
        return nullptr;
    }
    XrGraphicsRequirementsVulkanKHR needs = {XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN_KHR};
    PortVk3D::HeadsetNeeds headset;
    if (XR_FAILED(needsOf(instance, system, &needs)) || !Names(instanceNames, system, &headset.mInstanceNames) ||
        !Names(deviceNames, system, &headset.mDeviceNames) || !LoadGl())
    {
        Log("[vr] the headset cannot be reached through Vulkan\n");
        return nullptr;
    }
    for (const char* pName : {VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME})
    {
        headset.mDeviceNames.push_back(pName); // for the pictures OpenGL draws: the HUD and the menus
    }
    headset.mpfDevice = CardOf;
    // The renderer starts again, on the device the headset wants.
    PortPass3D::StopVulkan();
    PortVk3D::SetHeadset(&headset);
    PortVk3D::DeviceHandles handles;
    if (!PortVk3D::Init() || !PortVk3D::GetDeviceHandles(&handles))
    {
        Log("[vr] the Vulkan renderer does not start on the headset's graphics card\n");
        Close();
        return nullptr;
    }
    const PFN_vkGetInstanceProcAddr getInstanceProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(handles.mpGetInstanceProc);
    const VkInstance vkInstance = static_cast<VkInstance>(handles.mpInstance);
    const VkDevice device = static_cast<VkDevice>(handles.mpDevice);
    bool ok = true;
#define X(name)                                                                                                        \
    vk.name = reinterpret_cast<PFN_##name>(getInstanceProc(vkInstance, #name));                                        \
    ok = ok && vk.name;
    REG2_VK_INSTANCE_FUNCS(X)
#undef X
#define X(name)                                                                                                        \
    vk.name = ok ? reinterpret_cast<PFN_##name>(vk.vkGetDeviceProcAddr(device, #name)) : nullptr;                      \
    ok = ok && vk.name;
    REG2_VK_DEVICE_FUNCS(X)
#undef X
    VkCommandPoolCreateInfo pool = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool.queueFamilyIndex = handles.mFamily;
    if (!ok || vk.vkCreateCommandPool(device, &pool, nullptr, &sPool) != VK_SUCCESS)
    {
        Log("[vr] the Vulkan device lacks a function the headset's pictures need\n");
        Close();
        return nullptr;
    }
    sDevice = device;
    sPhysical = static_cast<VkPhysicalDevice>(handles.mpPhysical);
    sQueue = static_cast<VkQueue>(handles.mpQueue);
    VkPhysicalDeviceProperties properties;
    vk.vkGetPhysicalDeviceProperties(sPhysical, &properties);
    Log("[vr] the Vulkan renderer draws for the headset, on %s\n", properties.deviceName);
    sBinding.instance = vkInstance;
    sBinding.physicalDevice = sPhysical;
    sBinding.device = sDevice;
    sBinding.queueFamilyIndex = handles.mFamily;
    sBinding.queueIndex = 0;
    return &sBinding;
}

void Close()
{
    if (sDevice != VK_NULL_HANDLE)
    {
        vk.vkDeviceWaitIdle(sDevice);
        for (Shared& shared : sShared)
        {
            Destroy(&shared);
        }
        Destroy(&sMirror[0]);
        Destroy(&sMirror[1]);
        vk.vkDestroyCommandPool(sDevice, sPool, nullptr);
    }
    sShared.clear();
    sPool = VK_NULL_HANDLE;
    sDevice = VK_NULL_HANDLE;
    PortVk3D::SetHeadset(nullptr);
    PortPass3D::StopVulkan(); // the renderer makes itself a device of its own when it is next asked for a picture
}

int FormatKind(int64_t format)
{
    return format == VK_FORMAT_R8G8B8A8_SRGB ? 1 : format == VK_FORMAT_R8G8B8A8_UNORM ? 0 : -1;
}

bool Pictures(XrSwapchain chain, std::vector<unsigned long long>* pOut)
{
    PFN_xrEnumerateSwapchainImages list = nullptr;
    uint32_t count = 0;
    if (!XrFunction("xrEnumerateSwapchainImages", &list) || XR_FAILED(list(chain, 0, &count, nullptr)) || !count)
    {
        Log("[vr] the headset lists no pictures\n");
        return false;
    }
    XrSwapchainImageVulkanKHR blank = {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR};
    std::vector<XrSwapchainImageVulkanKHR> images(count, blank);
    const XrResult listed = list(chain, count, &count, reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data()));
    if (XR_FAILED(listed))
    {
        Log("[vr] xrEnumerateSwapchainImages failed (%d)\n", static_cast<int>(listed));
        return false;
    }
    pOut->clear();
    for (const XrSwapchainImageVulkanKHR& image : images)
    {
        unsigned long long picture = 0;
        memcpy(&picture, &image.image, sizeof(image.image));
        pOut->push_back(picture);
    }
    return true;
}

bool MakeChain(XrSwapchain chain, int width, int height, int64_t format, unsigned int* pTexture, int* pNumber)
{
    std::vector<unsigned long long> pictures;
    if (!Pictures(chain, &pictures))
    {
        return false;
    }
    Shared shared;
    shared.mW = width;
    shared.mH = height;
    for (const unsigned long long picture : pictures)
    {
        VkImage image;
        memcpy(&image, &picture, sizeof(image));
        shared.mPictures.push_back(image);
    }
    const bool ok = MakeShared(&shared, static_cast<VkFormat>(format));
    if (ok)
    {
        MakeSemaphore(&shared);
    }
    *pTexture = shared.mTexture;
    *pNumber = static_cast<int>(sShared.size());
    sShared.push_back(shared); // also a half-made one: Close takes it away
    return ok;
}

unsigned long long NextMirror(int width, int height)
{
    sMirrorNow ^= 1;
    Shared& mirror = sMirror[sMirrorNow];
    if (mirror.mW != width || mirror.mH != height)
    {
        vk.vkDeviceWaitIdle(sDevice);
        Destroy(&mirror);
        mirror.mW = width;
        mirror.mH = height;
        if (!MakeShared(&mirror, VK_FORMAT_R8G8B8A8_UNORM))
        {
            Destroy(&mirror);
            mirror.mW = width; // not tried again for this size
            mirror.mH = height;
        }
    }
    unsigned long long picture = 0;
    memcpy(&picture, &mirror.mImage, sizeof(mirror.mImage));
    return mirror.mTexture ? picture : 0;
}

unsigned int LastMirror()
{
    return sMirror[sMirrorNow ^ 1].mTexture;
}

void BeforeDraw(int number)
{
    // A second at the most: a lost device would never answer.
    vk.vkWaitForFences(sDevice, 1, &sShared[static_cast<size_t>(number)].mCopied, VK_TRUE, 1000000000ull);
}

bool AfterDraw(int number, uint32_t index)
{
    Shared& shared = sShared[static_cast<size_t>(number)];
    if (index >= shared.mPictures.size() || !Begin(shared.mCommands))
    {
        return false;
    }
    const VkImage picture = shared.mPictures[index];
    Barrier(shared.mCommands, shared.mImage, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_MEMORY_WRITE_BIT,
            VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    Barrier(shared.mCommands, picture, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    // OpenGL's first row is the picture's bottom one, Vulkan's the top one.
    VkImageBlit blit = {};
    blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[0] = {0, shared.mH, 0};
    blit.srcOffsets[1] = {shared.mW, 0, 1};
    blit.dstOffsets[1] = {shared.mW, shared.mH, 1};
    vk.vkCmdBlitImage(shared.mCommands, shared.mImage, VK_IMAGE_LAYOUT_GENERAL, picture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                      &blit, VK_FILTER_NEAREST);
    // The layout OpenXR takes a colour picture back in.
    Barrier(shared.mCommands, picture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    if (shared.mDrawnGl)
    {
        sGl.mSignalSemaphore(shared.mDrawnGl, 0, nullptr, 1, &shared.mTexture, &kLayoutGeneral);
        sGl.mFlush();
    }
    else
    {
        sGl.mFinish();
    }
    return Submit(&shared, shared.mDrawnGl != 0);
}
} // namespace VulkanBridge
} // namespace PortVR

#endif
