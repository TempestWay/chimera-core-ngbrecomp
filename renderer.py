from pathlib import Path
import shutil
root=Path('build/d3d')
shutil.copytree('upstream/src/d3d',root,dirs_exist_ok=True)
p=root/'hle.cpp'
s=p.read_text().replace('#include "platform/vcpu.h"','#define XBOX_HAS_VCPU 0')
s=s.replace('g_mirror = !e || std::strcmp(e, "d3d") != 0;', 'g_mirror = false;')
s=s.replace('g_backend = gpu::CreateThreadedBackend(std::move(g_backend));','return;')
p.write_text(s+'\nnamespace gpu {std::atomic<int> g_interp{0};}\n')
p=root/'vk/backend.cpp'
s=p.read_text().replace(' | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT','')
s=s.replace('if (volkGetInstanceVersion() == 0 && volkInitialize() != VK_SUCCESS) return false;', '''auto lookup = (PFN_vkGetInstanceProcAddr)chimera_vk_lookup("vkGetInstanceProcAddr");
    if (!lookup) return false;
    volkInitializeCustom(lookup);''')
s=s.replace('d_.vkQueueSubmit(queue_', 'if (ring_mem_) vmaFlushAllocation(vma_,ring_mem_,0,VK_WHOLE_SIZE);\n    d_.vkQueueSubmit(queue_')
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
