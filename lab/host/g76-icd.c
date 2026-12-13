// SPDX-License-Identifier: MIT
// Headless, single-ICD adapter for a standalone GPU host probe.
// Deliberately excludes Android presentation (no swapchain or WSI emulation).
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <stdio.h>
#include <pthread.h>
#include <string.h>
static PFN_vkGetInstanceProcAddr api;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static void open_panvk(void) {
    Dl_info mod;
    if (!dladdr((const void *)open_panvk,&mod) || !mod.dli_fname) return;
    const char *slash=strrchr(mod.dli_fname,'/');
    if (!slash || mod.dli_fname[0]!='/') return;
    char path[4096];
    int len=snprintf(path,sizeof path,"%.*s/libvulkan_panfrost.so",(int)(slash-mod.dli_fname),mod.dli_fname);
    if (len<1 || len>=(int)sizeof path) return;
    void *drv=dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!drv) {fprintf(stderr,"g76-probe: dlopen: %s\n",dlerror());return;}
    VkResult (VKAPI_PTR *neg)(uint32_t *)=dlsym(drv,"vk_icdNegotiateLoaderICDInterfaceVersion");
    uint32_t version=5;
    if (!neg || neg(&version)!=VK_SUCCESS) {fprintf(stderr,"g76-probe: ICD negotiation failed\n");return;}
    api=(PFN_vkGetInstanceProcAddr)dlsym(drv,"vk_icdGetInstanceProcAddr");
    fprintf(stderr,"g76-probe: PanVK ICD interface %u, entry point %s\n",version,api?"available":"missing");
}
__attribute__((visibility("default")))
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance instance, const char *name) {
    pthread_once(&once,open_panvk);
    if(!api) return NULL;
    return api(instance,name);
}

