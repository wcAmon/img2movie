// Mac 的顯示卡：用 Metal 做出引擎會用到的那幾十個 Vulkan 函式（只做用得到的部分），render.cpp 就不必寫第二份。
//   硬體光追：Apple M3 以後的顯示卡有光追電路；M1、M2 由系統用一般的運算單元代替（會慢，但一樣能算）。
//   著色器：tools/msl.cmake 先把 GLSL 轉成 Metal 的原始碼，這裡在執行時編成顯示卡的程式。
//   同步：所有資源都自己管（untracked）。編碼器之間用同一個 MTLFence 排隊；編碼器裡面用記憶體屏障。
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <stdlib.h>

#include <algorithm>
#include <map>
#include <stdexcept>
#include <unordered_map>

#include "../vk.h"

namespace i2m {
namespace {

struct Blk { id<MTLBuffer> b; u64 addr = 0, size = 0, used = 0; int live = 0; int kind = 0; };                       // 一大塊記憶體；小的緩衝區擠在一起
struct MBuf { Blk* k = nullptr; u64 off = 0, size = 0, addr = 0; };
struct MImg { id<MTLTexture> t; u64 bytes = 0; };
struct MSamp { id<MTLSamplerState> s; };
struct MPipe { id<MTLComputePipelineState> p; MTLSize local, tg; };
struct MMod { std::string src; };
struct MSet { id<MTLBuffer> arg; };
struct MAcc { id<MTLAccelerationStructure> a; u64 size = 0; };
struct MFence { std::vector<id<MTLCommandBuffer>> cb; bool done = false; f64 ms = 0; };                                  // ms：最近等到的那一批跑了多久
struct Stamp { id<MTLCommandBuffer> cb; bool end = false; };
struct MPool { std::vector<Stamp> v; id<MTLBuffer> sizes; };
struct MDev {
    id<MTLDevice> d; id<MTLCommandQueue> q; id<MTLFence> fence; id<MTLResidencySet> res; bool dirty = false;
    std::map<u64, std::unique_ptr<Blk>> blk;                 // 位址 → 大塊
    std::vector<id<MTLCommandBuffer>> sent;                  // 送出去、還不確定做完了沒有的
    std::unordered_map<u64, u32> seg;                        // 網格的樹 → 一段幾個三角形（segOf）
    Vk* vk = nullptr;
    void add(id<MTLAllocation> a) { [res addAllocation:a]; dirty = true; }
    void del(id<MTLAllocation> a) { [res removeAllocation:a]; dirty = true; }
    Blk* find(u64 addr, u64& off) { auto it = blk.upper_bound(addr); if (it == blk.begin()) throw std::runtime_error("找不到這個位址的緩衝區"); --it; off = addr - it->first; if (off >= it->second->size) throw std::runtime_error("位址不在任何緩衝區裡"); return it->second.get(); }
};
struct MCmd {
    MDev* D = nullptr; std::vector<id<MTLCommandBuffer>> part; bool work = false;                                      // part.back()：正在錄的這一段；work：這一段錄了東西沒有
    id<MTLComputeCommandEncoder> ce; id<MTLBlitCommandEncoder> be; id<MTLAccelerationStructureCommandEncoder> ae;
    MPipe* pipe = nullptr; MSet* set = nullptr; u8 push[32] = {}; std::vector<id> keep;
    void begin() { stop(); part.clear(); keep.clear(); next(); }
    void next() { stop(); part.push_back([D->q commandBufferWithUnretainedReferences]); work = false; }
    void stop() {
        if (ce) { [ce updateFence:D->fence]; [ce endEncoding]; ce = nil; }
        if (be) { [be updateFence:D->fence]; [be endEncoding]; be = nil; }
        if (ae) { [ae updateFence:D->fence]; [ae endEncoding]; ae = nil; }
    }
    id<MTLComputeCommandEncoder> compute() { if (!ce) { stop(); ce = [part.back() computeCommandEncoder]; [ce waitForFence:D->fence]; work = true; } return ce; }
    id<MTLBlitCommandEncoder> blit() { if (!be) { stop(); be = [part.back() blitCommandEncoder]; [be waitForFence:D->fence]; work = true; } return be; }
    id<MTLAccelerationStructureCommandEncoder> accel() { if (!ae) { stop(); ae = [part.back() accelerationStructureCommandEncoder]; [ae waitForFence:D->fence]; work = true; } return ae; }
};
template <class T, class H> T* as(H h) { return reinterpret_cast<T*>(h); }
MDev* dv(VkDevice d) { return as<MDev>(d); }
const int ARG = 47;                                         // 參數緩衝區有幾格（排法見 tools/msl.cmake）

MTLAccelerationStructureUsage usageOf(VkBuildAccelerationStructureFlagsKHR f) {
    MTLAccelerationStructureUsage u = MTLAccelerationStructureUsageNone;
    if (f & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR) u |= MTLAccelerationStructureUsageRefit;
    if (f & VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR) u |= MTLAccelerationStructureUsagePreferFastBuild;
    if (f & VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR) if (@available(macOS 26.0, *)) u |= MTLAccelerationStructureUsagePreferFastIntersection;
    return u;
}
// 一個網格分成幾段交給系統（還是同一棵樹），一段 2 的幾次方個三角形。整個網格當成一段的話，同樣的三角形每次建出來的樹不一樣：系統一次平行做 256 個，
// 做完的次序不固定；超過八千個時連哪兩個併成一對都不固定。打在接縫上、或打在疊在一起的兩片上的光線就會換一個答案，同一個場景打包兩次，光的資料差幾個數字。
// 每一段不超過 256 個就每次都一樣。每一格都要重建的（人、頭髮）用大一點的段，不然段數太多、建得慢；那樣只剩疊在一起的兩片會不固定
u32 segOf(VkBuildAccelerationStructureFlagsKHR f, u32 count) { u32 s = f & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR ? 12 : 8; while (s < 12 && count >> s > 1024) s++; return s; }
MTLAccelerationStructureDescriptor* descOf(MDev* D, const VkAccelerationStructureBuildGeometryInfoKHR& b, u32 count, u32 first, bool real) {
    const VkAccelerationStructureGeometryKHR& g = b.pGeometries[0]; u64 off = 0;
    if (g.geometryType == VK_GEOMETRY_TYPE_TRIANGLES_KHR) {
        const auto& t = g.geometry.triangles; u64 at = 0; Blk *v = D->find(t.vertexData.deviceAddress, off), *i = D->find(t.indexData.deviceAddress, at); const u32 n = 1u << segOf(b.flags, count); NSMutableArray* all = [NSMutableArray new];
        for (u32 a = 0; a == 0 || a < count; a += n) {
            MTLAccelerationStructureTriangleGeometryDescriptor* m = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor]; m.vertexBuffer = v->b; m.vertexBufferOffset = off; m.vertexStride = t.vertexStride; m.vertexFormat = MTLAttributeFormatFloat3;
            m.indexBuffer = i->b; m.indexBufferOffset = at + first + (u64)a * 12; m.indexType = MTLIndexTypeUInt32; m.triangleCount = mmin(count - a, n); m.opaque = YES; [all addObject:m];
        }
        MTLPrimitiveAccelerationStructureDescriptor* p = [MTLPrimitiveAccelerationStructureDescriptor descriptor]; p.geometryDescriptors = all; p.usage = usageOf(b.flags); return p;
    }
    MTLInstanceAccelerationStructureDescriptor* p = [MTLInstanceAccelerationStructureDescriptor descriptor]; p.usage = usageOf(b.flags); p.instanceDescriptorType = MTLAccelerationStructureInstanceDescriptorTypeIndirect;
    p.instanceCount = count; p.instanceDescriptorStride = sizeof(MTLIndirectAccelerationStructureInstanceDescriptor);
    if (real) {                                             // 引擎寫的是 Vulkan 的排法（列為主、旗標擠在一起），換成 Metal 的
        Blk* k = D->find(g.geometry.instances.data.deviceAddress, off); const auto* s = (const VkAccelerationStructureInstanceKHR*)((const u8*)[k->b contents] + off);
        const u64 need = (u64)count * sizeof(MTLIndirectAccelerationStructureInstanceDescriptor); id<MTLBuffer> out = [D->d newBufferWithLength:need options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeUntracked];
        auto* o = (MTLIndirectAccelerationStructureInstanceDescriptor*)[out contents];
        parallelFor(count, [&](size_t i) {
            const VkAccelerationStructureInstanceKHR& a = s[i]; MTLIndirectAccelerationStructureInstanceDescriptor q; memset(&q, 0, sizeof q);
            for (int c = 0; c < 4; c++) q.transformationMatrix.columns[c] = MTLPackedFloat3Make(a.transform.matrix[0][c], a.transform.matrix[1][c], a.transform.matrix[2][c]);
            q.options = MTLAccelerationStructureInstanceOptionDisableTriangleCulling | MTLAccelerationStructureInstanceOptionOpaque;      // 哪一面是正面：照預設，和 Vulkan 一樣（外面看是逆時針的那一面）。烘光靠它分辨起點是不是埋在東西裡
            const auto k = D->seg.find(a.accelerationStructureReference); q.mask = a.mask; q.userID = a.instanceCustomIndex | (k == D->seg.end() ? 0 : k->second) << 24;      // 高 8 位：一段幾個三角形，trace.metal 用它換回第幾個三角形
             q.accelerationStructureID._impl = a.accelerationStructureReference; o[i] = q;
        }, 2048);
        p.instanceDescriptorBuffer = out;
    }
    return p;
}

// ───────────── 引擎直接呼叫的函式 ─────────────
bool finished(id<MTLCommandBuffer> c) { return c.status == MTLCommandBufferStatusCompleted || c.status == MTLCommandBufferStatusError; }
VkResult mDeviceWaitIdle(VkDevice d) { MDev* D = dv(d); for (auto c : D->sent) [c waitUntilCompleted]; D->sent.clear(); return VK_SUCCESS; }
VkResult mCreateShaderModule(VkDevice, const VkShaderModuleCreateInfo* i, const VkAllocationCallbacks*, VkShaderModule* o) { auto* m = new MMod; m->src.assign((const char*)i->pCode, i->codeSize); while (!m->src.empty() && !m->src.back()) m->src.pop_back(); *o = (VkShaderModule)m; return VK_SUCCESS; }
void mDestroyShaderModule(VkDevice, VkShaderModule m, const VkAllocationCallbacks*) { delete as<MMod>(m); }
VkResult mCreateComputePipelines(VkDevice dev, VkPipelineCache, u32 n, const VkComputePipelineCreateInfo* ci, const VkAllocationCallbacks*, VkPipeline* out) {
    @autoreleasepool {
        MDev* D = dv(dev);
        for (u32 i = 0; i < n; i++) {
            std::string& s = as<MMod>(ci[i].stage.module)->src; unsigned lx = 8, ly = 1; char nm[32] = ""; sscanf(s.c_str(), "//LOCAL %u %u %31s", &lx, &ly, nm);
            if (const char* dir = getenv("I2M_MSL")) if (std::string f; readFile(std::string(dir) + "/" + nm + ".msl", f)) s = f;      // 調著色器用：改讀這個資料夾裡的，不必重編
            MTLCompileOptions* o = [MTLCompileOptions new]; o.languageVersion = MTLLanguageVersion3_1; o.mathMode = MTLMathModeRelaxed;      // relaxed：可以重排運算，但著色器裡「是不是壞掉的數字」的檢查還要有效
            NSError* e = nil; id<MTLLibrary> lib = [D->d newLibraryWithSource:[NSString stringWithUTF8String:s.c_str()] options:o error:&e];
            if (!lib) { LOG("著色器編不過：%s", e.localizedDescription.UTF8String); return VK_ERROR_UNKNOWN; }
            id<MTLFunction> f = [lib newFunctionWithName:@"main0"]; auto* p = new MPipe; p->p = [D->d newComputePipelineStateWithFunction:f error:&e];
            if (!p->p) { LOG("計算管線建不起來：%s", e.localizedDescription.UTF8String); delete p; return VK_ERROR_UNKNOWN; }
            p->local = MTLSizeMake(lx, ly, 1); const NSUInteger mx = p->p.maxTotalThreadsPerThreadgroup; p->tg = p->local; while (p->tg.width * p->tg.height > mx) { if (p->tg.width >= p->tg.height) p->tg.width /= 2; else p->tg.height /= 2; }
            VLOG("  著色器：一組最多 %lu 條執行緒（一次 %lu 條）", (unsigned long)mx, (unsigned long)p->p.threadExecutionWidth);
            out[i] = (VkPipeline)p;
        }
        return VK_SUCCESS;
    }
}
void mDestroyPipeline(VkDevice, VkPipeline p, const VkAllocationCallbacks*) { delete as<MPipe>(p); }
VkResult mCreateDescriptorSetLayout(VkDevice, const VkDescriptorSetLayoutCreateInfo*, const VkAllocationCallbacks*, VkDescriptorSetLayout* o) { *o = VK_NULL_HANDLE; return VK_SUCCESS; }
void mDestroyDescriptorSetLayout(VkDevice, VkDescriptorSetLayout, const VkAllocationCallbacks*) {}
VkResult mCreatePipelineLayout(VkDevice, const VkPipelineLayoutCreateInfo*, const VkAllocationCallbacks*, VkPipelineLayout* o) { *o = VK_NULL_HANDLE; return VK_SUCCESS; }
void mDestroyPipelineLayout(VkDevice, VkPipelineLayout, const VkAllocationCallbacks*) {}
VkResult mCreateDescriptorPool(VkDevice, const VkDescriptorPoolCreateInfo*, const VkAllocationCallbacks*, VkDescriptorPool* o) { *o = (VkDescriptorPool) new std::vector<MSet*>; return VK_SUCCESS; }
VkResult mAllocateDescriptorSets(VkDevice dev, const VkDescriptorSetAllocateInfo* i, VkDescriptorSet* o) {
    MDev* D = dv(dev); for (u32 k = 0; k < i->descriptorSetCount; k++) { auto* s = new MSet; s->arg = [D->d newBufferWithLength:ARG * 8 options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeUntracked]; D->add(s->arg); as<std::vector<MSet*>>(i->descriptorPool)->push_back(s); o[k] = (VkDescriptorSet)s; }
    return VK_SUCCESS;
}
void mDestroyDescriptorPool(VkDevice dev, VkDescriptorPool p, const VkAllocationCallbacks*) { auto* v = as<std::vector<MSet*>>(p); for (MSet* s : *v) { dv(dev)->del(s->arg); delete s; } delete v; }
void mUpdateDescriptorSets(VkDevice, u32 n, const VkWriteDescriptorSet* w, u32, const VkCopyDescriptorSet*) {
    for (u32 i = 0; i < n; i++) {
        u64* a = (u64*)[as<MSet>(w[i].dstSet)->arg contents]; auto tex = [&](u32 k) { return as<MImg>(w[i].pImageInfo[k].imageView)->t.gpuResourceID._impl; }; auto smp = [&](u32 k) { return as<MSamp>(w[i].pImageInfo[k].sampler)->s.gpuResourceID._impl; };
        switch (w[i].dstBinding) {
            case 0: { auto* q = (const VkWriteDescriptorSetAccelerationStructureKHR*)w[i].pNext; if (MAcc* t = as<MAcc>(q->pAccelerationStructures[0])) a[0] = t->a.gpuResourceID._impl; break; }
            case 1: { auto& b = w[i].pBufferInfo[0]; a[1] = as<MBuf>(b.buffer)->addr + b.offset; break; }
            case 2: a[2] = tex(0); a[3] = smp(0); break;
            case 3: a[4] = tex(0); a[5] = smp(0); break;
            case 4: a[6] = tex(0); a[7] = smp(0); break;
            case 5: for (u32 k = 0; k < w[i].descriptorCount; k++) a[8 + k] = tex(k); break;
            case 6: a[32] = tex(0); a[33] = smp(0); break;
            case 7: for (u32 k = 0; k < w[i].descriptorCount; k++) { a[34 + 2 * k] = tex(k); a[35 + 2 * k] = smp(k); } break;
            case 8: { auto& b = w[i].pBufferInfo[0]; a[46] = as<MBuf>(b.buffer)->addr + b.offset; break; }
        }
    }
}
VkResult mCreateSampler(VkDevice dev, const VkSamplerCreateInfo* i, const VkAllocationCallbacks*, VkSampler* o) {
    auto ad = [](VkSamplerAddressMode m) { return m == VK_SAMPLER_ADDRESS_MODE_REPEAT ? MTLSamplerAddressModeRepeat : MTLSamplerAddressModeClampToEdge; };
    MTLSamplerDescriptor* s = [MTLSamplerDescriptor new]; s.minFilter = s.magFilter = MTLSamplerMinMagFilterLinear; s.mipFilter = MTLSamplerMipFilterLinear; s.sAddressMode = ad(i->addressModeU); s.tAddressMode = ad(i->addressModeV); s.rAddressMode = ad(i->addressModeW); s.supportArgumentBuffers = YES;
    auto* r = new MSamp; r->s = [dv(dev)->d newSamplerStateWithDescriptor:s]; *o = (VkSampler)r; return VK_SUCCESS;
}
void mDestroySampler(VkDevice, VkSampler s, const VkAllocationCallbacks*) { delete as<MSamp>(s); }
VkResult mCreateFence(VkDevice, const VkFenceCreateInfo* i, const VkAllocationCallbacks*, VkFence* o) { auto* f = new MFence; f->done = i->flags & VK_FENCE_CREATE_SIGNALED_BIT; *o = (VkFence)f; return VK_SUCCESS; }
void mDestroyFence(VkDevice, VkFence f, const VkAllocationCallbacks*) { delete as<MFence>(f); }
VkResult mResetFences(VkDevice, u32 n, const VkFence* f) { for (u32 i = 0; i < n; i++) { as<MFence>(f[i])->cb.clear(); as<MFence>(f[i])->done = false; } return VK_SUCCESS; }
VkResult mWaitForFences(VkDevice, u32 n, const VkFence* fs, VkBool32, u64) {
    VkResult r = VK_SUCCESS;
    for (u32 i = 0; i < n; i++) {
        MFence* f = as<MFence>(fs[i]); for (auto c : f->cb) { [c waitUntilCompleted]; if (c.status == MTLCommandBufferStatusError) { LOG("顯示卡回報錯誤：%s", c.error.localizedDescription.UTF8String); r = VK_ERROR_DEVICE_LOST; } }
        if (!f->cb.empty()) { f64 a = 1e30, b = 0; for (auto c : f->cb) { a = mmin(a, c.GPUStartTime); b = mmax(b, c.GPUEndTime); } f->ms = mmax(0.0, b - a) * 1e3; }
        f->cb.clear(); f->done = true;
    }
    return r;
}
VkResult mGetFenceStatus(VkDevice, VkFence x) { MFence* f = as<MFence>(x); for (auto c : f->cb) if (!finished(c)) return VK_NOT_READY; return f->done || !f->cb.empty() ? VK_SUCCESS : VK_NOT_READY; }
VkResult mAllocateCommandBuffers(VkDevice dev, const VkCommandBufferAllocateInfo* i, VkCommandBuffer* o) { for (u32 k = 0; k < i->commandBufferCount; k++) { auto* c = new MCmd; c->D = dv(dev); o[k] = (VkCommandBuffer)c; } return VK_SUCCESS; }
void mFreeCommandBuffers(VkDevice, VkCommandPool, u32 n, const VkCommandBuffer* c) { for (u32 i = 0; i < n; i++) if (c[i]) { as<MCmd>(c[i])->stop(); delete as<MCmd>(c[i]); } }
VkResult mBeginCommandBuffer(VkCommandBuffer c, const VkCommandBufferBeginInfo*) { @autoreleasepool { as<MCmd>(c)->begin(); } return VK_SUCCESS; }
VkResult mEndCommandBuffer(VkCommandBuffer c) { as<MCmd>(c)->stop(); return VK_SUCCESS; }
VkResult mResetCommandBuffer(VkCommandBuffer, VkCommandBufferResetFlags) { return VK_SUCCESS; }
VkResult mQueueSubmit(VkQueue, u32 n, const VkSubmitInfo* si, VkFence fence) {
    @autoreleasepool {
        for (u32 i = 0; i < n; i++) for (u32 k = 0; k < si[i].commandBufferCount; k++) {
            MCmd* c = as<MCmd>(si[i].pCommandBuffers[k]); if (c->D->dirty) { [c->D->res commit]; c->D->dirty = false; }
            auto& sent = c->D->sent; sent.erase(std::remove_if(sent.begin(), sent.end(), finished), sent.end());
            for (auto p : c->part) { [p commit]; sent.push_back(p); }
            if (fence) { MFence* f = as<MFence>(fence); f->cb.insert(f->cb.end(), c->part.begin(), c->part.end()); }
        }
        return VK_SUCCESS;
    }
}
void mCmdBindPipeline(VkCommandBuffer c, VkPipelineBindPoint, VkPipeline p) { as<MCmd>(c)->pipe = as<MPipe>(p); }
void mCmdBindDescriptorSets(VkCommandBuffer c, VkPipelineBindPoint, VkPipelineLayout, u32, u32, const VkDescriptorSet* s, u32, const u32*) { as<MCmd>(c)->set = as<MSet>(s[0]); }
void mCmdPushConstants(VkCommandBuffer c, VkPipelineLayout, VkShaderStageFlags, u32 off, u32 n, const void* d) { memcpy(as<MCmd>(c)->push + off, d, n); }
void mCmdDispatch(VkCommandBuffer cb, u32 x, u32 y, u32 z) {
    @autoreleasepool {
        MCmd* c = as<MCmd>(cb); id<MTLComputeCommandEncoder> e = c->compute(); [e setComputePipelineState:c->pipe->p]; if (c->set) [e setBuffer:c->set->arg offset:0 atIndex:0]; [e setBytes:c->push length:32 atIndex:1];
        [e dispatchThreads:MTLSizeMake(x * c->pipe->local.width, y * c->pipe->local.height, z) threadsPerThreadgroup:c->pipe->tg];
    }
}
void mCmdPipelineBarrier(VkCommandBuffer cb, VkPipelineStageFlags, VkPipelineStageFlags, VkDependencyFlags, u32, const VkMemoryBarrier*, u32, const VkBufferMemoryBarrier*, u32, const VkImageMemoryBarrier*) { MCmd* c = as<MCmd>(cb); if (c->ce) [c->ce memoryBarrierWithScope:MTLBarrierScopeBuffers | MTLBarrierScopeTextures]; else c->stop(); }
void mCmdCopyBuffer(VkCommandBuffer cb, VkBuffer s, VkBuffer d, u32 n, const VkBufferCopy* r) { @autoreleasepool { MBuf *a = as<MBuf>(s), *b = as<MBuf>(d); auto e = as<MCmd>(cb)->blit(); for (u32 i = 0; i < n; i++) [e copyFromBuffer:a->k->b sourceOffset:a->off + r[i].srcOffset toBuffer:b->k->b destinationOffset:b->off + r[i].dstOffset size:r[i].size]; } }
void mCmdFillBuffer(VkCommandBuffer cb, VkBuffer d, VkDeviceSize off, VkDeviceSize n, u32 v) { @autoreleasepool { MBuf* b = as<MBuf>(d); [as<MCmd>(cb)->blit() fillBuffer:b->k->b range:NSMakeRange(b->off + off, n == VK_WHOLE_SIZE ? b->size - off : n) value:(u8)v]; } }
u32 texel(id<MTLTexture> t) { return t.pixelFormat == MTLPixelFormatRGBA32Float ? 16 : 8; }
void mCmdCopyBufferToImage(VkCommandBuffer cb, VkBuffer s, VkImage im, VkImageLayout, u32 n, const VkBufferImageCopy* r) {
    @autoreleasepool { MBuf* b = as<MBuf>(s); id<MTLTexture> t = as<MImg>(im)->t; auto e = as<MCmd>(cb)->blit(); const u32 px = texel(t);
        for (u32 i = 0; i < n; i++) { const VkExtent3D x = r[i].imageExtent; [e copyFromBuffer:b->k->b sourceOffset:b->off + r[i].bufferOffset sourceBytesPerRow:x.width * px sourceBytesPerImage:(u64)x.width * x.height * px sourceSize:MTLSizeMake(x.width, x.height, x.depth) toTexture:t destinationSlice:0 destinationLevel:r[i].imageSubresource.mipLevel destinationOrigin:MTLOriginMake(0, 0, 0)]; } }
}
void mCmdCopyImageToBuffer(VkCommandBuffer cb, VkImage im, VkImageLayout, VkBuffer d, u32 n, const VkBufferImageCopy* r) {
    @autoreleasepool { MBuf* b = as<MBuf>(d); id<MTLTexture> t = as<MImg>(im)->t; auto e = as<MCmd>(cb)->blit(); const u32 px = texel(t);
        for (u32 i = 0; i < n; i++) { const VkExtent3D x = r[i].imageExtent; const VkOffset3D o = r[i].imageOffset; [e copyFromTexture:t sourceSlice:0 sourceLevel:r[i].imageSubresource.mipLevel sourceOrigin:MTLOriginMake((u32)o.x, (u32)o.y, (u32)o.z) sourceSize:MTLSizeMake(x.width, x.height, x.depth) toBuffer:b->k->b destinationOffset:b->off + r[i].bufferOffset destinationBytesPerRow:x.width * px destinationBytesPerImage:(u64)x.width * x.height * px]; } }
}
void mCmdBlitImage(VkCommandBuffer cb, VkImage im, VkImageLayout, VkImage, VkImageLayout, u32, const VkImageBlit* r, VkFilter) { if (r->dstSubresource.mipLevel == 1) @autoreleasepool { [as<MCmd>(cb)->blit() generateMipmapsForTexture:as<MImg>(im)->t]; } }      // 引擎只用它一層層縮小：第一次就全部做完
void mCmdClearColorImage(VkCommandBuffer cb, VkImage im, VkImageLayout, const VkClearColorValue*, u32, const VkImageSubresourceRange*) {
    @autoreleasepool { MCmd* c = as<MCmd>(cb); id<MTLTexture> t = as<MImg>(im)->t; const u64 row = (u64)t.width * texel(t), n = row * t.height; id<MTLBuffer> z = [c->D->d newBufferWithLength:n options:MTLResourceStorageModePrivate]; c->keep.push_back(z);
        auto e = c->blit(); [e fillBuffer:z range:NSMakeRange(0, n) value:0]; c->stop(); [c->blit() copyFromBuffer:z sourceOffset:0 sourceBytesPerRow:row sourceBytesPerImage:n sourceSize:MTLSizeMake(t.width, t.height, 1) toTexture:t destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)]; }
}
VkResult mCreateQueryPool(VkDevice dev, const VkQueryPoolCreateInfo* i, const VkAllocationCallbacks*, VkQueryPool* o) { auto* p = new MPool; p->v.resize(i->queryCount); if (i->queryType != VK_QUERY_TYPE_TIMESTAMP) p->sizes = [dv(dev)->d newBufferWithLength:i->queryCount * 8 options:MTLResourceStorageModeShared]; *o = (VkQueryPool)p; return VK_SUCCESS; }
void mDestroyQueryPool(VkDevice, VkQueryPool p, const VkAllocationCallbacks*) { delete as<MPool>(p); }
void mCmdResetQueryPool(VkCommandBuffer, VkQueryPool x, u32 a, u32 n) { MPool* p = as<MPool>(x); for (u32 i = a; i < a + n; i++) p->v[i] = Stamp(); }
void mCmdWriteTimestamp(VkCommandBuffer cb, VkPipelineStageFlagBits st, VkQueryPool x, u32 q) {      // Metal 只知道「一整段」的起訖時間：在這裡切成兩段，就是這一刻
    @autoreleasepool { MCmd* c = as<MCmd>(cb); MPool* p = as<MPool>(x); const bool top = st == VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT; if (top || !c->work) { if (!top && c->part.size() > 1) p->v[q] = {c->part[c->part.size() - 2], true}; else p->v[q] = {c->part.back(), false}; return; } p->v[q] = {c->part.back(), true}; c->next(); }
}
VkResult mGetQueryPoolResults(VkDevice, VkQueryPool x, u32 a, u32 n, size_t, void* out, VkDeviceSize stride, VkQueryResultFlags) {
    MPool* p = as<MPool>(x); if (p->sizes) { const u64* s = (const u64*)[p->sizes contents]; for (u32 i = 0; i < n; i++) memcpy((u8*)out + i * stride, s + a + i, 8); return VK_SUCCESS; }
    for (u32 i = 0; i < n; i++) { const Stamp& s = p->v[a + i]; if (!s.cb || s.cb.status != MTLCommandBufferStatusCompleted) return VK_NOT_READY; const u64 v = (u64)((s.end ? s.cb.GPUEndTime : s.cb.GPUStartTime) * 1e9); memcpy((u8*)out + i * stride, &v, 8); }
    return VK_SUCCESS;
}
VkResult mCreateAccelerationStructure(VkDevice dev, const VkAccelerationStructureCreateInfoKHR* i, const VkAllocationCallbacks*, VkAccelerationStructureKHR* o) {
    MDev* D = dv(dev); auto* a = new MAcc; a->a = [D->d newAccelerationStructureWithSize:i->size]; if (!a->a) { delete a; return VK_ERROR_OUT_OF_DEVICE_MEMORY; }
    a->size = a->a.allocatedSize; D->add(a->a); D->vk->allocated += a->size; *o = (VkAccelerationStructureKHR)a; return VK_SUCCESS;
}
void mDestroyAccelerationStructure(VkDevice dev, VkAccelerationStructureKHR x, const VkAllocationCallbacks*) { if (MAcc* a = as<MAcc>(x)) { MDev* D = dv(dev); D->del(a->a); D->seg.erase(a->a.gpuResourceID._impl); D->vk->allocated -= a->size; delete a; } }
void mGetAccelerationStructureBuildSizes(VkDevice dev, VkAccelerationStructureBuildTypeKHR, const VkAccelerationStructureBuildGeometryInfoKHR* b, const u32* n, VkAccelerationStructureBuildSizesInfoKHR* o) {
    @autoreleasepool { MDev* D = dv(dev); const MTLAccelerationStructureSizes s = [D->d accelerationStructureSizesWithDescriptor:descOf(D, *b, n[0], 0, false)]; o->accelerationStructureSize = s.accelerationStructureSize; o->buildScratchSize = s.buildScratchBufferSize; o->updateScratchSize = s.refitScratchBufferSize; }
}
VkDeviceAddress mGetAccelerationStructureDeviceAddress(VkDevice, const VkAccelerationStructureDeviceAddressInfoKHR* i) { return as<MAcc>(i->accelerationStructure)->a.gpuResourceID._impl; }
void mCmdBuildAccelerationStructures(VkCommandBuffer cb, u32 n, const VkAccelerationStructureBuildGeometryInfoKHR* b, const VkAccelerationStructureBuildRangeInfoKHR* const* r) {
    @autoreleasepool {
        MCmd* c = as<MCmd>(cb); MDev* D = c->D;
        for (u32 i = 0; i < n; i++) {
            MTLAccelerationStructureDescriptor* d = descOf(D, b[i], r[i]->primitiveCount, r[i]->primitiveOffset, true); u64 off = 0; Blk* s = D->find(b[i].scratchData.deviceAddress, off); id<MTLAccelerationStructure> t = as<MAcc>(b[i].dstAccelerationStructure)->a;
            if ([d isKindOfClass:[MTLInstanceAccelerationStructureDescriptor class]]) c->keep.push_back(((MTLInstanceAccelerationStructureDescriptor*)d).instanceDescriptorBuffer);
            else D->seg[t.gpuResourceID._impl] = segOf(b[i].flags, r[i]->primitiveCount);
            if (b[i].mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR) [c->accel() refitAccelerationStructure:t descriptor:d destination:nil scratchBuffer:s->b scratchBufferOffset:off];
            else [c->accel() buildAccelerationStructure:t descriptor:d scratchBuffer:s->b scratchBufferOffset:off];
        }
    }
}
void mCmdWriteAccelerationStructuresProperties(VkCommandBuffer cb, u32 n, const VkAccelerationStructureKHR* a, VkQueryType, VkQueryPool q, u32 first) { @autoreleasepool { auto e = as<MCmd>(cb)->accel(); for (u32 i = 0; i < n; i++) [e writeCompactedAccelerationStructureSize:as<MAcc>(a[i])->a toBuffer:as<MPool>(q)->sizes offset:(first + i) * 8 sizeDataType:MTLDataTypeULong]; } }
void mCmdCopyAccelerationStructure(VkCommandBuffer cb, const VkCopyAccelerationStructureInfoKHR* i) { @autoreleasepool { MCmd* c = as<MCmd>(cb); id<MTLAccelerationStructure> a = as<MAcc>(i->src)->a, b = as<MAcc>(i->dst)->a; c->D->seg[b.gpuResourceID._impl] = c->D->seg[a.gpuResourceID._impl]; [c->accel() copyAndCompactAccelerationStructure:a toAccelerationStructure:b]; } }
}  // namespace

// ───────────── Vk：開啟顯示卡、配記憶體 ─────────────
bool Vk::init(std::string* err) {
    @autoreleasepool {
        auto fail = [&](const std::string& m) { if (err) *err = m; return false; };
        NSArray<id<MTLDevice>>* all = MTLCopyAllDevices(); id<MTLDevice> d = nil; const char* w = getenv("I2M_GPU"); std::string seen; f64 best = -1;
        for (NSUInteger i = 0; i < all.count; i++) {
            const bool rt = all[i].supportsRaytracing, hw = [all[i] supportsFamily:MTLGPUFamilyApple9]; seen += strf("\n  [%d] %s：%s，可以用 %.1f GB", (int)i, all[i].name.UTF8String, !rt ? "沒有光追，可以自己走包圍盒樹（慢很多）" : hw ? "硬體光追" : "能光追，但沒有專用的電路（會慢很多）", all[i].recommendedMaxWorkingSetSize / 1e9);
            const f64 s = w ? (atoi(w) == (int)i ? 1 : -1) : (hw ? 1000 : rt ? 500 : 0) + all[i].recommendedMaxWorkingSetSize / 1e9; if (s > best) { best = s; d = all[i]; }
        }
        if (!d) return fail("沒有可以用的顯示卡：" + seen);
        if (@available(macOS 15.0, *)) {} else return fail("要 macOS 15 以後的版本");
        VLOG("顯示卡：%s", seen.c_str());
        auto* D = new MDev; D->d = d; D->vk = this; D->q = [d newCommandQueue]; D->fence = [d newFence]; NSError* e = nil; D->res = [d newResidencySetWithDescriptor:[MTLResidencySetDescriptor new] error:&e]; if (!D->res) { delete D; return fail("常駐清單建不起來"); }
        [D->q addResidencySet:D->res]; dev = (VkDevice)D; name = d.name.UTF8String; tsPeriod = 1; scratchAlign = 256; budgetCap = (VkDeviceSize)(freeOnDevice() * 0.85); if (const char* m = getenv("I2M_VRAM_MB")) budgetCap = (VkDeviceSize)atoll(m) << 20;
        soft = !d.supportsRaytracing || (getenv("I2M_SOFT") && atoi(getenv("I2M_SOFT"))); sliceMs = 25; if (const char* m = getenv("I2M_SLICE_MS")) sliceMs = atof(m);
        if (!d.supportsRaytracing) LOG("這張顯示卡（%s）沒有光追電路：改用自己走包圍盒樹的方法，畫面一樣，會慢很多", name.c_str());
    }
    vkDeviceWaitIdle = mDeviceWaitIdle; vkCreateShaderModule = mCreateShaderModule; vkDestroyShaderModule = mDestroyShaderModule; vkCreateComputePipelines = mCreateComputePipelines; vkDestroyPipeline = mDestroyPipeline;
    vkCreateDescriptorSetLayout = mCreateDescriptorSetLayout; vkDestroyDescriptorSetLayout = mDestroyDescriptorSetLayout; vkCreatePipelineLayout = mCreatePipelineLayout; vkDestroyPipelineLayout = mDestroyPipelineLayout;
    vkCreateDescriptorPool = mCreateDescriptorPool; vkDestroyDescriptorPool = mDestroyDescriptorPool; vkAllocateDescriptorSets = mAllocateDescriptorSets; vkUpdateDescriptorSets = mUpdateDescriptorSets; vkCreateSampler = mCreateSampler; vkDestroySampler = mDestroySampler;
    vkCreateFence = mCreateFence; vkDestroyFence = mDestroyFence; vkResetFences = mResetFences; vkWaitForFences = mWaitForFences; vkGetFenceStatus = mGetFenceStatus; vkAllocateCommandBuffers = mAllocateCommandBuffers; vkFreeCommandBuffers = mFreeCommandBuffers;
    vkBeginCommandBuffer = mBeginCommandBuffer; vkEndCommandBuffer = mEndCommandBuffer; vkResetCommandBuffer = mResetCommandBuffer; vkQueueSubmit = mQueueSubmit;
    vkCmdBindPipeline = mCmdBindPipeline; vkCmdBindDescriptorSets = mCmdBindDescriptorSets; vkCmdPushConstants = mCmdPushConstants; vkCmdDispatch = mCmdDispatch; vkCmdPipelineBarrier = mCmdPipelineBarrier; vkCmdCopyBuffer = mCmdCopyBuffer; vkCmdFillBuffer = mCmdFillBuffer;
    vkCmdCopyBufferToImage = mCmdCopyBufferToImage; vkCmdCopyImageToBuffer = mCmdCopyImageToBuffer; vkCmdBlitImage = mCmdBlitImage; vkCmdClearColorImage = mCmdClearColorImage;
    vkCreateQueryPool = mCreateQueryPool; vkDestroyQueryPool = mDestroyQueryPool; vkCmdResetQueryPool = mCmdResetQueryPool; vkCmdWriteTimestamp = mCmdWriteTimestamp; vkGetQueryPoolResults = mGetQueryPoolResults;
    vkCreateAccelerationStructureKHR = mCreateAccelerationStructure; vkDestroyAccelerationStructureKHR = mDestroyAccelerationStructure; vkGetAccelerationStructureBuildSizesKHR = mGetAccelerationStructureBuildSizes; vkGetAccelerationStructureDeviceAddressKHR = mGetAccelerationStructureDeviceAddress;
    vkCmdBuildAccelerationStructuresKHR = mCmdBuildAccelerationStructures; vkCmdWriteAccelerationStructuresPropertiesKHR = mCmdWriteAccelerationStructuresProperties; vkCmdCopyAccelerationStructureKHR = mCmdCopyAccelerationStructure;
    return true;
}
void Vk::destroy() { if (!dev) return; MDev* D = dv(dev); [D->q removeResidencySet:D->res]; delete D; dev = VK_NULL_HANDLE; }
f64 Vk::gpuMs(VkFence f) const { return as<MFence>(f)->ms; }
VkDeviceSize Vk::freeOnDevice() const { MDev* D = dv(dev); const u64 a = D->d.recommendedMaxWorkingSetSize, b = D->d.currentAllocatedSize; return a > b ? a - b : 0; }
Buf Vk::buffer(VkDeviceSize size, VkBufferUsageFlags usage, MemKind kind) {
    Buf r; r.size = mmax<VkDeviceSize>(size, 16); auto* m = new MBuf; m->size = r.size; r.b = (VkBuffer)m;
    if (usage & VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR) return r;      // 加速結構自己帶記憶體（vkCreateAccelerationStructureKHR 那裡才配）
    MDev* D = dv(dev); const u64 BS = 64ull << 20; const bool share = r.size < BS / 2; const bool gpu = kind == MEM_GPU || kind == MEM_GPU_TMP; Blk* k = nullptr;
    if (share) for (auto& it : D->blk) { Blk* b = it.second.get(); if (b->kind == kind && b->size == BS && (b->used + 255) / 256 * 256 + r.size <= BS) { k = b; break; } }
    if (!k) {
        const u64 n = share ? BS : (r.size + 255) / 256 * 256; if (gpu && budgetCap && allocated + n > budgetCap) { delete m; throw std::runtime_error(strf("場景需要的顯存超過上限（已用 %.2f GB，上限 %.2f GB）。關掉其他佔用記憶體的程式，或用環境變數 I2M_VRAM_MB 放寬", allocated / 1e9, budgetCap / 1e9)); }
        auto nb = std::make_unique<Blk>(); nb->b = [D->d newBufferWithLength:n options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeUntracked]; if (!nb->b) { delete m; vkCheck(VK_ERROR_OUT_OF_DEVICE_MEMORY, "配置記憶體"); }
        nb->size = n; nb->addr = nb->b.gpuAddress; nb->kind = kind; D->add(nb->b); if (gpu) allocated += n; k = nb.get(); D->blk[nb->addr] = std::move(nb);
    }
    m->k = k; m->off = (k->used + 255) / 256 * 256; k->used = m->off + r.size; k->live++; m->addr = k->addr + m->off; r.addr = m->addr; if (!gpu) r.map = (u8*)[k->b contents] + m->off;
    return r;
}
void Vk::free(Buf& b) {
    if (b.b) { MBuf* m = as<MBuf>(b.b); if (Blk* k = m->k; k && --k->live == 0) { MDev* D = dv(dev); D->del(k->b); if (k->kind == MEM_GPU || k->kind == MEM_GPU_TMP) allocated -= k->size; D->blk.erase(k->addr); } delete m; }
    b = Buf();
}
Img Vk::image(int w, int h, int d, VkFormat f, VkImageUsageFlags usage, int mips) {
    Img r; r.w = w; r.h = h; r.d = d; r.f = f; r.mips = mips; MDev* D = dv(dev);
    @autoreleasepool {
        MTLTextureDescriptor* t = [MTLTextureDescriptor new]; t.textureType = d > 1 ? MTLTextureType3D : MTLTextureType2D; t.pixelFormat = f == VK_FORMAT_R32G32B32A32_SFLOAT ? MTLPixelFormatRGBA32Float : MTLPixelFormatRGBA16Float; t.width = (NSUInteger)w; t.height = (NSUInteger)h; t.depth = (NSUInteger)d; t.mipmapLevelCount = (NSUInteger)mips;
        t.storageMode = MTLStorageModePrivate; t.hazardTrackingMode = MTLHazardTrackingModeUntracked; t.usage = MTLTextureUsageShaderRead | (usage & VK_IMAGE_USAGE_STORAGE_BIT ? MTLTextureUsageShaderWrite : 0);
        auto* m = new MImg; m->t = [D->d newTextureWithDescriptor:t]; if (!m->t) { delete m; vkCheck(VK_ERROR_OUT_OF_DEVICE_MEMORY, "建立影像"); } m->bytes = m->t.allocatedSize; allocated += m->bytes; D->add(m->t); r.i = (VkImage)m; r.v = (VkImageView)m;
    }
    return r;
}
void Vk::free(Img& i) { if (i.i) { MImg* m = as<MImg>(i.i); dv(dev)->del(m->t); allocated -= m->bytes; delete m; } i = Img(); }
MemBlock* Vk::alloc(const VkMemoryRequirements&, MemKind, VkDeviceSize&, bool) { return nullptr; }
void Vk::release(MemBlock*&) {}

}  // namespace i2m
