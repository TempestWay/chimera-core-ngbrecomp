// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include <stdint.h>
#include <emulibc.h>
#include <vk-bridge.h>
#include <vulkan/vulkan_core.h>
#define D3D_FUNCS_TABLE
#include "d3d_funcs.h"
static int installed;
static VkInstance instance;
static VkDevice device;
static VkQueue queue;
static uint64_t context;
static char info[256]="Vulkan bridge inactive";
const char *video_info(void) {return info;}
ECL_EXPORT void SetVulkanBridge(uint64_t fn) {
    installed=chimera_vk_install((chimera_vk_bridge_fn)(uintptr_t)fn);
}
#define LOAD(x) PFN_##x x=(PFN_##x)chimera_vk_lookup(#x); if (!x) return -1
static int graphics_init(void) {
    if (!installed) return -2;
    if (device && context==chimera_vk_context_id()) return 0;
    LOAD(vkCreateInstance);
    LOAD(vkEnumeratePhysicalDevices);
    LOAD(vkGetPhysicalDeviceProperties);
    LOAD(vkGetPhysicalDeviceQueueFamilyProperties);
    LOAD(vkCreateDevice);
    LOAD(vkGetDeviceQueue);
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.pApplicationName="ngbrecomp",.apiVersion=VK_API_VERSION_1_3};
    VkInstanceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    if (vkCreateInstance(&ci,NULL,&instance)) return -3;
    VkPhysicalDevice gpu[8];
    uint32_t count=8;
    if (vkEnumeratePhysicalDevices(instance,&count,gpu)<0) return -4;
    for (unsigned i=0;i<count;i++) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(gpu[i],&props);
        VkQueueFamilyProperties families[32];
        uint32_t n=32;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu[i],&n,families);
        for (unsigned j=0;j<n;j++) {
            if (!(families[j].queueFlags&VK_QUEUE_GRAPHICS_BIT)) continue;
            float priority=1;
            VkDeviceQueueCreateInfo q={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=j,.queueCount=1,.pQueuePriorities=&priority};
            VkDeviceCreateInfo d={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&q};
            if (vkCreateDevice(gpu[i],&d,NULL,&device)) continue;
            vkGetDeviceQueue(device,j,0,&queue);
            if (!queue) return -5;
            context=chimera_vk_context_id();
            snprintf(info,sizeof info,"Vulkan %u.%u / %.39s",VK_VERSION_MAJOR(props.apiVersion),VK_VERSION_MINOR(props.apiVersion),props.deviceName);
            return 0;
        }
    }
    return -6;
}
int d3d_hook(int fn) {
    if (fn==D3DF_Direct3D_CreateDevice) {
        int rc=graphics_init();
        if (rc) snprintf(info,sizeof info,"Vulkan initialization unavailable (%d)",rc);
        fprintf(stderr,"%s\n",info);
    }
    fprintf(stderr,"D3D %s\n",d3d_funcs[fn].name);
    return 0;
}
extern void frame_boundary(void);
void d3d_after(int fn) {
    if (fn==D3DF_D3DDevice_Swap) frame_boundary();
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

