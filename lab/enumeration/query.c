#define VK_NO_PROTOTYPES
#include <jni.h>
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// No logical device, command queues, rendering, or network calls.
#define OUT(...) do { fprintf(logfile,__VA_ARGS__); fputc('\n',logfile); fflush(logfile); } while (0)
#define FAIL(code,...) do { OUT(__VA_ARGS__); return code; } while (0)
#define GET(inst,n) PFN_##n n=(PFN_##n)get(inst,#n); if (!n) FAIL(8,"missing " #n)
#define F(s,field) OUT("%s=%u",#field,(unsigned)(s).field)
static int inspect(const char *path,FILE *logfile) {
    int stock=!strcmp(path,"libvulkan.so");
    OUT("backend=%s",stock?"system":"panvk");
    void *so=dlopen(path,RTLD_NOW|RTLD_LOCAL);
    if (!so) FAIL(1,"dlopen error %s",dlerror());
    OUT("loaded=1");
    PFN_vkGetInstanceProcAddr get=(PFN_vkGetInstanceProcAddr)dlsym(so,stock?"vkGetInstanceProcAddr":"vk_icdGetInstanceProcAddr");
    if (!get) FAIL(2,"missing entry %s",dlerror());
    if (!stock) {
        VkResult (*neg)(uint32_t*)=dlsym(so,"vk_icdNegotiateLoaderICDInterfaceVersion");
        if(neg) {uint32_t ver=5; VkResult r=neg(&ver); OUT("interface=%u negotiated=%d",ver,r); if(r) return 3;}
    }
    GET(NULL,vkCreateInstance);
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.pApplicationName="P30 capability query",.apiVersion=stock?VK_API_VERSION_1_1:VK_API_VERSION_1_3};
    VkInstanceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance inst=VK_NULL_HANDLE;
    VkResult rc=vkCreateInstance(&ci,NULL,&inst);
    OUT("vkCreateInstance=%d",rc);
    if(rc) return 4;
    GET(inst,vkDestroyInstance);
    GET(inst,vkEnumeratePhysicalDevices);
    GET(inst,vkGetPhysicalDeviceProperties2);
    GET(inst,vkGetPhysicalDeviceFeatures2);
    GET(inst,vkGetPhysicalDeviceFormatProperties);
    GET(inst,vkEnumerateDeviceExtensionProperties);
    VkPhysicalDevice pd=VK_NULL_HANDLE;
    uint32_t count=1;
    rc=vkEnumeratePhysicalDevices(inst,&count,&pd);
    OUT("enum=%d devices=%u",rc,count);
    if(rc<0 || !count || !pd) {vkDestroyInstance(inst,NULL);return 5;}
    VkPhysicalDeviceVulkan13Properties p13={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_PROPERTIES};
    VkPhysicalDeviceVulkan12Properties p12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES,.pNext=&p13};
    VkPhysicalDeviceSubgroupProperties subgroup={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES,.pNext=stock?NULL:&p12};
    VkPhysicalDeviceProperties2 pp={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&subgroup};
    vkGetPhysicalDeviceProperties2(pd,&pp);
    VkPhysicalDeviceProperties p=pp.properties;
    OUT("name=%s",p.deviceName);
    OUT("api=%u.%u.%u",VK_API_VERSION_MAJOR(p.apiVersion),VK_API_VERSION_MINOR(p.apiVersion),VK_API_VERSION_PATCH(p.apiVersion));
    if(!stock) OUT("driver=%s / %s id=%d",p12.driverName,p12.driverInfo,p12.driverID);
    F(p.limits,maxComputeWorkGroupInvocations);
    OUT("maxComputeWorkGroupSize=%u,%u,%u",p.limits.maxComputeWorkGroupSize[0],p.limits.maxComputeWorkGroupSize[1],p.limits.maxComputeWorkGroupSize[2]);
    OUT("subgroupSize=%u stages=0x%x ops=0x%x",subgroup.subgroupSize,subgroup.supportedStages,subgroup.supportedOperations);
    F(p.limits,maxColorAttachments); F(p.limits,maxFragmentOutputAttachments); F(p.limits,timestampComputeAndGraphics);
    if(!stock) {F(p12,maxPerStageDescriptorUpdateAfterBindSampledImages); F(p12,maxPerStageDescriptorUpdateAfterBindStorageImages); F(p12,maxPerStageDescriptorUpdateAfterBindSamplers); F(p12,maxPerStageUpdateAfterBindResources); F(p12,maxUpdateAfterBindDescriptorsInAllPools); F(p13,requiredSubgroupSizeStages);F(p13,minSubgroupSize);F(p13,maxSubgroupSize);}
    VkPhysicalDeviceLineRasterizationFeaturesEXT lines={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES_EXT};
    VkPhysicalDeviceRobustness2FeaturesEXT robust={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT,.pNext=&lines};
    VkPhysicalDeviceVulkan13Features f13={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,.pNext=&robust};
    VkPhysicalDeviceVulkan12Features f12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,.pNext=&f13};
    VkPhysicalDeviceVulkan11Features f11={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,.pNext=&f12};
    VkPhysicalDeviceFeatures2 f2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,.pNext=stock?NULL:&f11};
    vkGetPhysicalDeviceFeatures2(pd,&f2);
    VkPhysicalDeviceFeatures core=f2.features;
    F(core,shaderInt64); F(core,shaderSampledImageArrayDynamicIndexing); F(core,shaderStorageImageArrayDynamicIndexing); F(core,shaderStorageImageWriteWithoutFormat); F(core,shaderStorageImageExtendedFormats); F(core,samplerAnisotropy); F(core,shaderImageGatherExtended); F(core,shaderInt16); F(core,independentBlend); F(core,fragmentStoresAndAtomics); F(core,logicOp); F(core,fullDrawIndexUint32); F(core,imageCubeArray); F(core,depthBiasClamp); F(core,drawIndirectFirstInstance); F(core,depthClamp); F(core,shaderClipDistance); F(core,tessellationShader); F(core,shaderTessellationAndGeometryPointSize); F(core,multiViewport); F(core,dualSrcBlend); F(core,sampleRateShading); F(core,vertexPipelineStoresAndAtomics); F(core,occlusionQueryPrecise);
    if(!stock) {
        F(f11,storageBuffer16BitAccess); F(f11,multiview); F(f11,shaderDrawParameters);
        F(f12,shaderFloat16); F(f12,timelineSemaphore); F(f12,descriptorIndexing); F(f12,bufferDeviceAddress); F(f12,runtimeDescriptorArray); F(f12,descriptorBindingPartiallyBound); F(f12,descriptorBindingUpdateUnusedWhilePending); F(f12,descriptorBindingSampledImageUpdateAfterBind); F(f12,descriptorBindingStorageImageUpdateAfterBind); F(f12,shaderSampledImageArrayNonUniformIndexing); F(f12,shaderStorageImageArrayNonUniformIndexing); F(f12,descriptorBindingUniformTexelBufferUpdateAfterBind); F(f12,descriptorBindingStorageTexelBufferUpdateAfterBind); F(f12,shaderUniformTexelBufferArrayDynamicIndexing); F(f12,shaderStorageTexelBufferArrayDynamicIndexing); F(f12,shaderUniformTexelBufferArrayNonUniformIndexing); F(f12,shaderStorageTexelBufferArrayNonUniformIndexing); F(f12,samplerMirrorClampToEdge); F(f12,shaderInt8); F(f12,storageBuffer8BitAccess); F(f12,scalarBlockLayout); F(f12,uniformBufferStandardLayout); F(f12,vulkanMemoryModel); F(f12,vulkanMemoryModelDeviceScope); F(f12,shaderOutputLayer); F(f12,shaderOutputViewportIndex); F(f12,shaderSubgroupExtendedTypes);
        F(f13,dynamicRendering); F(f13,subgroupSizeControl); F(f13,computeFullSubgroups); F(f13,robustImageAccess); F(f13,shaderDemoteToHelperInvocation); F(f13,shaderTerminateInvocation); F(f13,shaderZeroInitializeWorkgroupMemory); F(f13,synchronization2); F(f13,maintenance4);
        F(robust,nullDescriptor); F(robust,robustImageAccess2);
        F(lines,bresenhamLines);
    }
    VkFormat fs[]={VK_FORMAT_R32_SFLOAT,VK_FORMAT_R16G16B16A16_SFLOAT,VK_FORMAT_B8G8R8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM};
    const char* names[]={"R32_SFLOAT","RGBA16F","BGRA8","RGBA8"};
    for(int i=0;i<4;i++) {
        VkFormatProperties fp={0}; vkGetPhysicalDeviceFormatProperties(pd,fs[i],&fp);
        OUT("blend.%s=%d optimal=0x%x",names[i],!!(fp.optimalTilingFeatures&VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT),fp.optimalTilingFeatures);
    }
    uint32_t n=0; vkEnumerateDeviceExtensionProperties(pd,NULL,&n,NULL);
    if(n>0 && n<2048) {
        VkExtensionProperties *ext=calloc(n,sizeof(*ext));
        if(ext && vkEnumerateDeviceExtensionProperties(pd,NULL,&n,ext)==VK_SUCCESS) {
            OUT("extensionCount=%u",n);
            for(uint32_t i=0;i<n;i++) fprintf(logfile,"extension=%s\n",ext[i].extensionName);
        }
        free(ext);
    }
    vkDestroyInstance(inst,NULL);
    OUT("completed=1");
    return 0;
}
JNIEXPORT jint JNICALL Java_dev_local_p30vkcheck_Probe_query(JNIEnv *env,jclass cls,jstring path,jstring output) {
    const char *filename=(*env)->GetStringUTFChars(env,output,NULL);
    const char *lib=(*env)->GetStringUTFChars(env,path,NULL);
    FILE *logfile=fopen(filename,"w");
    int result=logfile?inspect(lib,logfile):9;
    if (logfile) fclose(logfile);
    (*env)->ReleaseStringUTFChars(env,output,filename);
    (*env)->ReleaseStringUTFChars(env,path,lib);
    return result;
}
