// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include <stdint.h>
#include <emulibc.h>
#include <vk-bridge.h>
#include <vulkan/vulkan_core.h>
#define D3D_FUNCS_TABLE
#include "d3d_funcs.h"
static int installed;
#include "recomp_funcs.h"
const char *video_info(void) {return installed?"Vulkan / D3D8":"Vulkan bridge inactive";}
ECL_EXPORT void SetVulkanBridge(uint64_t fn) {
    installed=chimera_vk_install((chimera_vk_bridge_fn)(uintptr_t)fn);
}
extern void new_frame(void),frame_boundary(void);
extern int d3d_hle_call(int,uint32_t *);
extern void d3d_hle_after(int,const uint32_t *);
#define CAPTURE uint32_t regs[8]={g_eax,g_ecx,g_edx,g_ebx,g_esp,g_ebp,g_esi,g_edi}
static void swap(void) {new_frame();frame_boundary();}
int d3d_hook(int fn) {
    CAPTURE;
    int took=installed && d3d_hle_call(fn,regs);
    if(took) {
        g_eax=regs[0];g_esp=regs[4];
        if(fn==D3DF_D3DDevice_Swap) swap();
    }
    return took;
}
void d3d_after(int fn) {
    CAPTURE;
    if(installed) d3d_hle_after(fn,regs);
    if(fn==D3DF_D3DDevice_Swap) swap();
}
int xbox_OhciRead32(uint32_t va,uint32_t *value) {return 0;}
int xbox_OhciWrite32(uint32_t va,uint32_t value) {return 0;}
// Static translation without a separate NV2A render thread.
int g_ngb_gpu_model;
int ngb_native_log_active(void) {return 0;}
void ngb_native_d3d_wait(int64_t us) {}
extern _Noreturn void halt_at(const char *,uint32_t);
void nv2a_vk_wait_progress(const uint32_t *word,uint32_t put,uint32_t ahead) {halt_at("GPU wait",put);}
void nv2a_vk_wait_dma_get(uint32_t put,uint32_t ahead) {halt_at("DMA wait",put);}
void d3d_visibility_hook(void) { /* The original visibility routine runs next. */ }


