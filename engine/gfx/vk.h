// Vulkan 的薄包裝：執行時才載入 libvulkan（沒有顯示卡也能跑不需要繪圖的指令）、挑卡、配記憶體、送指令。
// Mac 沒有 Vulkan：同樣的函式由 metal/vk.mm 用 Metal 做出來，render.cpp 兩邊共用。
#pragma once
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include "../core/base.h"

namespace i2m {

#define I2M_VK_GLOBAL(X) X(vkCreateInstance) X(vkEnumerateInstanceVersion)
#define I2M_VK_INSTANCE(X) \
    X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties2) X(vkGetPhysicalDeviceFeatures2) X(vkGetPhysicalDeviceMemoryProperties2) X(vkGetPhysicalDeviceQueueFamilyProperties) \
    X(vkEnumerateDeviceExtensionProperties) X(vkCreateDevice) X(vkGetDeviceProcAddr)
#define I2M_VK_DEVICE(X) \
    X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkDeviceWaitIdle) X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) X(vkCreateBuffer) X(vkDestroyBuffer) \
    X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) X(vkGetBufferDeviceAddress) X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) X(vkCreateImageView) \
    X(vkDestroyImageView) X(vkCreateSampler) X(vkDestroySampler) X(vkCreateCommandPool) X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) X(vkFreeCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) \
    X(vkResetCommandBuffer) X(vkCreateFence) X(vkDestroyFence) X(vkWaitForFences) X(vkResetFences) X(vkGetFenceStatus) X(vkCreateShaderModule) X(vkDestroyShaderModule) X(vkCreateDescriptorSetLayout) \
    X(vkDestroyDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkDestroyPipelineLayout) X(vkCreateComputePipelines) X(vkDestroyPipeline) X(vkCreateDescriptorPool) X(vkDestroyDescriptorPool) \
    X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdPushConstants) X(vkCmdDispatch) X(vkCmdPipelineBarrier) X(vkCmdCopyBuffer) X(vkCmdCopyBufferToImage) \
    X(vkCmdCopyImageToBuffer) X(vkCmdBlitImage) X(vkCmdClearColorImage) X(vkCmdFillBuffer) X(vkCreateQueryPool) X(vkDestroyQueryPool) X(vkCmdResetQueryPool) X(vkGetQueryPoolResults) X(vkCmdWriteTimestamp) \
    X(vkCreateAccelerationStructureKHR) X(vkDestroyAccelerationStructureKHR) X(vkGetAccelerationStructureBuildSizesKHR) X(vkGetAccelerationStructureDeviceAddressKHR) X(vkCmdBuildAccelerationStructuresKHR) \
    X(vkCmdWriteAccelerationStructuresPropertiesKHR) X(vkCmdCopyAccelerationStructureKHR) X(vkCreatePipelineCache) X(vkDestroyPipelineCache) X(vkGetPipelineCacheData)
#define X(n) extern PFN_##n n;
I2M_VK_GLOBAL(X) I2M_VK_INSTANCE(X) I2M_VK_DEVICE(X)
#undef X

struct MemBlock { VkDeviceMemory mem = VK_NULL_HANDLE; VkDeviceSize size = 0, used = 0; int live = 0; u8* map = nullptr; u32 type = 0; bool tmp = false; };
struct Buf { VkBuffer b = VK_NULL_HANDLE; VkDeviceSize size = 0; VkDeviceAddress addr = 0; u8* map = nullptr; MemBlock* blk = nullptr; explicit operator bool() const { return b != VK_NULL_HANDLE; } };
struct Img { VkImage i = VK_NULL_HANDLE; VkImageView v = VK_NULL_HANDLE; VkFormat f = VK_FORMAT_UNDEFINED; int w = 0, h = 0, d = 1, mips = 1; MemBlock* blk = nullptr; VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED; };
enum MemKind { MEM_GPU, MEM_UPLOAD, MEM_READBACK, MEM_GPU_TMP };                 // TMP：用完就放掉的暫存，和長期的分開放（混在一起的話，整塊要等最長命的那個放掉才收得回來）

struct Vk {
    VkInstance inst = VK_NULL_HANDLE;
    VkPhysicalDevice pd = VK_NULL_HANDLE;
    VkDevice dev = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    u32 qf = 0;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties mp{};
    std::string name;
    f32 tsPeriod = 1;                                       // 時間戳一格幾奈秒
    VkDeviceSize allocated = 0, budgetCap = 0;              // 已配置；上限（和別人共用顯示卡時要自制）
    u32 scratchAlign = 128;
    VkPipelineCache pcache = VK_NULL_HANDLE;
    bool soft = false;                                      // 這張卡沒有光追電路（或環境變數 I2M_SOFT=1）：自己走包圍盒樹（soft.h），畫面一樣，慢很多
    f64 sliceMs = 0;                                        // 一次派工大約算幾毫秒就換氣（0：不切）。Mac 的桌面和我們用同一張顯示卡，派太久整個畫面會卡住

    bool init(std::string* err);                            // 環境變數 I2M_GPU＝編號可以指定用哪張卡
    void destroy();
    Buf buffer(VkDeviceSize size, VkBufferUsageFlags usage, MemKind kind);
    void free(Buf& b);
    Img image(int w, int h, int d, VkFormat f, VkImageUsageFlags usage, int mips = 1);
    void free(Img& i);
    VkCommandBuffer begin();
    void submit(VkCommandBuffer cb, VkFence fence);
    void endWait(VkCommandBuffer cb);                       // 送出並等它做完
    VkDeviceSize freeOnDevice() const;                      // 這張卡現在還剩多少顯存
    f64 gpuMs(VkFence done) const;                          // 等到的那一批在顯示卡上跑了幾毫秒（排隊不算）。0：這個平台沒有記
private:
    std::vector<std::unique_ptr<MemBlock>> blocks_;
    MemBlock* alloc(const VkMemoryRequirements& r, MemKind kind, VkDeviceSize& off, bool image);
    void release(MemBlock*& b);
};
void vkCheck(VkResult r, const char* what);                 // 失敗就丟 std::runtime_error

void barrierAll(VkCommandBuffer cb);                        // 計算／加速結構／傳輸之間的全域記憶體屏障

}  // namespace i2m
