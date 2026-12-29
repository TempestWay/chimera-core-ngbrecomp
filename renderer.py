from pathlib import Path
import shutil
root=Path('build/d3d')
shutil.copytree('upstream/src/d3d',root,dirs_exist_ok=True)
p=root/'hle.cpp'
s=p.read_text().replace('#include "platform/vcpu.h"','#define XBOX_HAS_VCPU 0')
s=s.replace('g_mirror = !e || std::strcmp(e, "d3d") != 0;', 'g_mirror = false;')
s=s.replace('g_backend = gpu::CreateThreadedBackend(std::move(g_backend));','return;')
p.write_text(s+'\nnamespace gpu {std::atomic<int> g_interp{0},g_vfr_cap{0};}\n')
p=root/'vk/backend.cpp'
s=p.read_text().replace(' | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT','')
s=s.replace('if (volkGetInstanceVersion() == 0 && volkInitialize() != VK_SUCCESS) return false;', '''auto lookup = (PFN_vkGetInstanceProcAddr)chimera_vk_lookup("vkGetInstanceProcAddr");
    if (!lookup) return false;
    volkInitializeCustom(lookup);''')
s=s.replace('d_.vkQueueSubmit(queue_', 'if (ring_mem_ && ring_pos_) vmaFlushAllocation(vma_,ring_mem_,VkDeviceSize(slot_)*(kRingSize/2),ring_pos_);\n    d_.vkQueueSubmit(queue_')
p.write_text('extern "C" void *chimera_vk_lookup(const char*);\n'+s)
p=root/'vk/backend_present.cpp'
s=p.read_text()
a=s.index('    static uint32_t every =')
p.write_text(s[:a]+'    {\n'+s[s.index('        Target* t = EnsureTarget(front, false);',a):])
p=root/'vk/backend_draw.cpp'
s=p.read_text()
a=s.index('    char path[1024];',s.index('void VulkanBackend::Dump('))
b=s.index('    vmaDestroyBuffer',a)
p.write_text('extern "C" void ngb_frame(void*,unsigned,unsigned);\n'+s[:a]+'''
    if (vmaInvalidateAllocation(vma_,mem,0,VK_WHOLE_SIZE)==VK_SUCCESS && info.pMappedData)
        ngb_frame(info.pMappedData,t.img.w,t.img.h);
'''+s[b:])
p=root/'hle.cpp'
s=p.read_text()
a=s.index('extern "C" void ngb_wait_us(')
p.write_text(s[:a]+s[s.index('\n}',a)+2:])
p=root/'vk/backend_textures.cpp'
s=p.read_text().replace('!std::getenv("NGB_D3D_NO_PREWARM")','false').replace('!std::getenv("NGB_D3D_SYNC_COMPILE")','false')
s=s.replace('void VulkanBackend::CacheSavePipelinesSoon() {','void VulkanBackend::CacheSavePipelinesSoon() {return;')
p.write_text(s)
p=root/'vk/backend.cpp'
p.write_text(p.read_text().replace('prewarm_ = std::thread([this, msaa] { WarmSamples(uint32_t(msaa)); });','WarmSamples(uint32_t(msaa));'))



# A loaded miniBox state contains D3D state, but its host Vulkan handles
# have all expired. Recreate the renderer without resetting g_state.
p=root/'hle.cpp'
p.write_text(p.read_text()+'''
bool ngb_discard_device;
extern "C" void ngb_restore_renderer() {
    if (!g_backend) return;
    ngb_discard_device=true;
    g_backend.reset();
    ngb_discard_device=false;
    g_backend=gpu::CreateBackend();
    if (!g_backend || !g_backend->Init(640,480))
        ngb_renderer_fatal("Cannot restore the Vulkan device");
    std::fprintf(stderr,"NGB rebuilt Vulkan after state load\\n");
}
''')
p=root/'vk/backend.cpp'
p.write_text('extern bool ngb_discard_device;\n'+p.read_text().replace(
    'VulkanBackend::~VulkanBackend() {',
    'VulkanBackend::~VulkanBackend() { if (::ngb_discard_device) return;'))
