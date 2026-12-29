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


// The standalone backend owns its queue. Chimera supplies presentation and UI.
int nv2a_vk_share(void *out){return 0;}
void nv2a_vk_queue_lock(void){}
void nv2a_vk_queue_unlock(void){}
void nv2a_vk_set_draws_off(_Bool off){}
void nv2a_quality_get(int *a,int *b,int *c,int *d){*a=*b=*c=*d=1;}
void nv2a_present_set_external(VkImage img,unsigned w,unsigned h){}
void nv2a_present_set_external_at(VkImage img,unsigned w,unsigned h,int64_t at){}
void nv2a_present_flush_held(void){}
int nv2a_present_refresh_hz(void){return 60;}
_Bool nv2a_present_show_fps(void){return 0;}
volatile int nv2a_fps_drawn_outside,ngb_nv2a_logdraws,ngb_fps_target_h;
int nv2a_dirty_stamp(const void *p,size_t n,uint64_t *stamp){return 0;}
int ngb_pc_setting(int i){return 0;}
void ngb_pc_set_setting(int i,int v){}
int ngb_2d_screen_flags(void){return 0;}
int ngb_2d_stretched(void){return 0;}
double ngb_aspect_21_9(void){return 21./9;}
float ngb_fov_screen_scale(void){return 1;}
float ngb_hud_shape(void){return 1;}
void ngb_menu_box(float *x,float *y){*x=*y=1;}
int ngb_gameover_recent(void){return 0;}
int ngb_fps_picture(uint32_t *p,size_t n,int *w,int *h,unsigned *s){return 0;}
int ngb_fps_cap(int h,float *s){return 0;}
int ngb_version_shown(void){return 0;}
int ngb_version_picture(uint32_t *p,size_t n,int *w,int *h,unsigned *s){return 0;}
int ngb_quick_layer(uint32_t *p){return 0;}
void ngb_quick_motion(float *a,float *b,int *c){*a=*b=0;*c=0;}
int ngb_crosshair_picture(uint32_t *p,int size){return 0;}
int ngb_bow_aiming(void){return 0;}
int ngb_native_normals(const float *m,float *o){return 0;}
float ngb_native_t_at(const float a[3],float t){return t;}
_Noreturn void ngb_renderer_fatal(const char *why){fprintf(stderr,"D3D: %s\n",why);halt_at("Vulkan",0);}
// Stock disc textures only. No desktop texture-pack service.
_Bool pgraph_vk_texpack_active(void){return 0;}
_Bool pgraph_vk_texpack_enabled(void){return 0;}
_Bool pgraph_vk_texpack_has(uint64_t id){return 0;}
uint8_t *pgraph_vk_texpack_load(uint64_t id,int *w,int *h){return NULL;}
void pgraph_vk_texpack_free(uint8_t *px){}
int pgraph_vk_texpack_kind(uint64_t id){return 0;}
_Bool pgraph_vk_texpack_is_mem(uint64_t id){return 0;}
uint8_t *pgraph_vk_texpack_read(uint64_t id,size_t *len){return NULL;}
void pgraph_vk_texpack_free_read(uint8_t *p){}
_Bool pgraph_vk_texpack_is_own(uint32_t addr){return 0;}
void pgraph_vk_texpack_dump(uint64_t id,const void *data,int w,int h,VkFormat fmt,VkComponentMapping map){}

extern void ngb_restore_renderer(void);
ECL_INVISIBLE static uint64_t previous_context;
void ngb_check_context(void) {
    if (!installed) return;
    uint64_t current=chimera_vk_context_id();
    if (current!=previous_context || !previous_context) {
        previous_context=current;
        ngb_restore_renderer();
    }
}
