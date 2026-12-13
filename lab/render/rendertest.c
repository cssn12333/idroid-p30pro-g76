// SPDX-License-Identifier: MIT
// Vulkan 1.0, no WSI, no layers, no extensions. Use in a fresh standalone process.
// Usage: librendertest.so system|/absolute/path/to/libvulkan_panfrost.so [--clear]
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "shaders.h"

enum { W=64, H=64, BYTES=W*H*4 };
#define FORMAT VK_FORMAT_R8G8B8A8_UNORM
#define FAIL(...) do { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); return 1; } while (0)
#define CK(call) do { VkResult x=(call); if(x!=VK_SUCCESS) FAIL("%s error=%d",#call,(int)x); } while (0)
#define G(name) PFN_vk##name name=(PFN_vk##name)gipa(instance,"vk"#name); if(!name) FAIL("Missing vk"#name)
#define D(name) PFN_vk##name name=(PFN_vk##name)GetDeviceProcAddr(device,"vk"#name); if(!name) FAIL("Missing vk"#name)

static uint32_t pick_memory(const VkPhysicalDeviceMemoryProperties *mp,
    uint32_t mask, VkMemoryPropertyFlags need, VkMemoryPropertyFlags prefer) {
    uint32_t fallback=UINT32_MAX;
    for (uint32_t i=0; i<mp->memoryTypeCount; i++) {
        if (!(mask & (1u<<i))) continue;
        VkMemoryPropertyFlags f=mp->memoryTypes[i].propertyFlags;
        if ((f & need)!=need || (f & (VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT|VK_MEMORY_PROPERTY_PROTECTED_BIT))) continue;
        if ((f & prefer)==prefer) return i;
        fallback=i;
    }
    return fallback;
}

static int verify(const uint8_t *data, int clear_only) {
    int red=0,blue=0,wrong=0,expected=0;
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        const uint8_t *p=data+4*(W*y+x);
        // Pixel centres at x+0.5,y+0.5; triangle (8,8), (56,8), (32,56).
        // No sample centre lies exactly on an edge.
        int inside=(!clear_only && 2*y+1>=16 && 2*abs(2*x+1-64)+2*y+1<112);
        int isred=p[0]==255 && p[1]==0 && p[2]==0 && p[3]==255;
        int isblue=p[0]==0 && p[1]==0 && p[2]==255 && p[3]==255;
        red+=isred;
        blue+=isblue;
        expected+=inside;
        if (!(inside ? isred : isblue)) {
            if(wrong==0) printf("First mismatch x=%d y=%d RGBA=%u,%u,%u,%u expected=%s\n",
                x,y,(unsigned)p[0],(unsigned)p[1],(unsigned)p[2],(unsigned)p[3],inside?"red":"blue");
            wrong++;
        }
    }
    printf("Readback %dx%d red=%d blue=%d expected_red=%d mismatches=%d\n",W,H,red,blue,expected,wrong);
    return wrong!=0 || expected!=(clear_only?0:1152);
}

int main(int argc,char **argv) {
    setvbuf(stdout,NULL,_IONBF,0);
    if ((argc!=2 && argc!=3) || (argc==3 && strcmp(argv[2],"--clear")) ||
        (argv[1][0]!='/' && strcmp(argv[1],"system"))) {
        printf("Usage: %s system|/absolute/path/to/icd.so [--clear]\n",argv[0]);
        return 2;
    }
    int clear_only=(argc==3),system_driver=!strcmp(argv[1],"system");
    printf("Mode %s, Vulkan 1.0, path %s\n",clear_only?"clear":"triangle",argv[1]);
    void *lib=dlopen(system_driver?"libvulkan.so":argv[1],RTLD_NOW|RTLD_LOCAL);
    if (!lib) FAIL("dlopen %s",dlerror());
    if (!system_driver) {
        typedef VkResult (VKAPI_PTR *Negotiate)(uint32_t *);
        Negotiate negotiate=(Negotiate)dlsym(lib,"vk_icdNegotiateLoaderICDInterfaceVersion");
        if (negotiate) {
            uint32_t abi=5;
            CK(negotiate(&abi));
            printf("ICD interface %u\n",abi);
        }
    }
    PFN_vkGetInstanceProcAddr gipa=(PFN_vkGetInstanceProcAddr)dlsym(lib,
        system_driver?"vkGetInstanceProcAddr":"vk_icdGetInstanceProcAddr");
    if(!gipa) FAIL("procedure loader unavailable");
    VkInstance instance=VK_NULL_HANDLE;
    G(CreateInstance);
    VkApplicationInfo info={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName="P30Offscreen",.apiVersion=VK_API_VERSION_1_0};
    VkInstanceCreateInfo ici={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&info};
    CK(CreateInstance(&ici,NULL,&instance));
    G(DestroyInstance); G(EnumeratePhysicalDevices); G(GetPhysicalDeviceProperties);
    G(GetPhysicalDeviceQueueFamilyProperties); G(GetPhysicalDeviceMemoryProperties);
    G(GetPhysicalDeviceFormatProperties); G(CreateDevice); G(GetDeviceProcAddr);
    uint32_t count=1;
    VkPhysicalDevice phys=VK_NULL_HANDLE;
    VkResult er=EnumeratePhysicalDevices(instance,&count,&phys);
    if ((er!=VK_SUCCESS && er!=VK_INCOMPLETE) || !count || !phys) FAIL("physical devices result=%d count=%u",er,count);
    VkPhysicalDeviceProperties props;
    GetPhysicalDeviceProperties(phys,&props);
    printf("Physical device %s vendor=0x%x device=0x%x API=%u.%u.%u\n",
        props.deviceName,props.vendorID,props.deviceID,VK_VERSION_MAJOR(props.apiVersion),
        VK_VERSION_MINOR(props.apiVersion),VK_VERSION_PATCH(props.apiVersion));
    if(props.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU) FAIL("software device");
    VkFormatProperties fmt;
    GetPhysicalDeviceFormatProperties(phys,FORMAT,&fmt);
    if(!clear_only && !(fmt.optimalTilingFeatures&VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT)) FAIL("RGBA8 unavailable");
    VkPhysicalDeviceMemoryProperties mp;
    GetPhysicalDeviceMemoryProperties(phys,&mp);
    VkQueueFamilyProperties families[32];
    uint32_t nf=32,fi=0;
    GetPhysicalDeviceQueueFamilyProperties(phys,&nf,families);
    while (fi<nf && (!(families[fi].queueFlags&VK_QUEUE_GRAPHICS_BIT) || !families[fi].queueCount)) fi++;
    if (fi==nf) FAIL("no graphics queue");
    float priority=0.5f;
    VkDeviceQueueCreateInfo qci={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex=fi,.queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo dci={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount=1,.pQueueCreateInfos=&qci};
    VkDevice device;
    CK(CreateDevice(phys,&dci,NULL,&device));
    D(DestroyDevice); D(GetDeviceQueue); D(CreateBuffer); D(GetBufferMemoryRequirements); D(BindBufferMemory);
    D(CreateImage); D(GetImageMemoryRequirements); D(BindImageMemory);
    D(AllocateMemory); D(FreeMemory); D(MapMemory); D(UnmapMemory); D(InvalidateMappedMemoryRanges);
    D(CreateCommandPool); D(AllocateCommandBuffers); D(BeginCommandBuffer); D(EndCommandBuffer);
    D(CmdPipelineBarrier); D(CmdClearColorImage); D(CmdCopyImageToBuffer);
    D(CreateFence); D(QueueSubmit); D(WaitForFences);
    D(DestroyCommandPool); D(DestroyFence); D(DestroyImage); D(DestroyBuffer);
    VkQueue queue;
    GetDeviceQueue(device,fi,0,&queue);
    VkBufferCreateInfo bci={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=BYTES,
        .usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT,.sharingMode=VK_SHARING_MODE_EXCLUSIVE};
    VkBuffer buffer;
    CK(CreateBuffer(device,&bci,NULL,&buffer));
    VkMemoryRequirements br,ir;
    GetBufferMemoryRequirements(device,buffer,&br);
    uint32_t bm=pick_memory(&mp,br.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (bm==UINT32_MAX) FAIL("no readback memory");
    VkMemoryAllocateInfo bmem={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize=br.size,.memoryTypeIndex=bm};
    VkDeviceMemory buffer_mem,image_mem;
    CK(AllocateMemory(device,&bmem,NULL,&buffer_mem));
    CK(BindBufferMemory(device,buffer,buffer_mem,0));
    VkImageCreateInfo imci={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,
        .format=FORMAT,.extent={W,H,1},.mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,
        .tiling=VK_IMAGE_TILING_OPTIMAL,.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            (clear_only?VK_IMAGE_USAGE_TRANSFER_DST_BIT:VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT),
        .sharingMode=VK_SHARING_MODE_EXCLUSIVE,.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED};
    VkImage image;
    CK(CreateImage(device,&imci,NULL,&image));
    GetImageMemoryRequirements(device,image,&ir);
    uint32_t im=pick_memory(&mp,ir.memoryTypeBits,0,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if(im==UINT32_MAX) FAIL("no image memory");
    VkMemoryAllocateInfo imem={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize=ir.size,.memoryTypeIndex=im};
    CK(AllocateMemory(device,&imem,NULL,&image_mem));
    CK(BindImageMemory(device,image,image_mem,0));
    VkCommandPoolCreateInfo pci={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=fi};
    VkCommandPool pool;
    CK(CreateCommandPool(device,&pci,NULL,&pool));
    VkCommandBufferAllocateInfo cai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,
        .level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBuffer command;
    CK(AllocateCommandBuffers(device,&cai,&command));
    VkCommandBufferBeginInfo cbi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    CK(BeginCommandBuffer(command,&cbi));
    const VkImageSubresourceRange range={.aspectMask=VK_IMAGE_ASPECT_COLOR_BIT,.levelCount=1,.layerCount=1};
    const VkClearValue blue={.color={.float32={0.f,0.f,1.f,1.f}}};
    VkPipelineStageFlags write_stage=clear_only?VK_PIPELINE_STAGE_TRANSFER_BIT:VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkAccessFlags write_access=clear_only?VK_ACCESS_TRANSFER_WRITE_BIT:VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkImageLayout draw_layout=clear_only?VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkImageMemoryBarrier bar={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .oldLayout=VK_IMAGE_LAYOUT_UNDEFINED,.newLayout=draw_layout,.dstAccessMask=write_access,
        .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
        .image=image,.subresourceRange=range};
    CmdPipelineBarrier(command,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,write_stage,0,0,NULL,0,NULL,1,&bar);
    VkRenderPass render_pass=VK_NULL_HANDLE;
    VkFramebuffer framebuffer=VK_NULL_HANDLE;
    VkImageView view=VK_NULL_HANDLE;
    VkPipeline pipeline=VK_NULL_HANDLE;
    VkPipelineLayout layout=VK_NULL_HANDLE;
    if (clear_only) {
        CmdClearColorImage(command,image,draw_layout,&blue.color,1,&range);
    } else {
        D(CreateImageView); D(CreateRenderPass); D(CreateFramebuffer);
        D(CreateShaderModule); D(DestroyShaderModule); D(CreatePipelineLayout); D(CreateGraphicsPipelines);
        D(CmdBeginRenderPass); D(CmdBindPipeline); D(CmdDraw); D(CmdEndRenderPass);
        VkImageViewCreateInfo vci={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image=image,.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=FORMAT,.subresourceRange=range};
        CK(CreateImageView(device,&vci,NULL,&view));
        VkAttachmentDescription ad={.format=FORMAT,.samples=VK_SAMPLE_COUNT_1_BIT,
            .loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,
            .stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE,.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE,
            .initialLayout=draw_layout,.finalLayout=draw_layout};
        VkAttachmentReference ref={.attachment=0,.layout=draw_layout};
        VkSubpassDescription sub={.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS,
            .colorAttachmentCount=1,.pColorAttachments=&ref};
        VkRenderPassCreateInfo rpci={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
            .attachmentCount=1,.pAttachments=&ad,.subpassCount=1,.pSubpasses=&sub};
        CK(CreateRenderPass(device,&rpci,NULL,&render_pass));
        VkFramebufferCreateInfo fbci={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
            .renderPass=render_pass,.attachmentCount=1,.pAttachments=&view,.width=W,.height=H,.layers=1};
        CK(CreateFramebuffer(device,&fbci,NULL,&framebuffer));
        VkShaderModuleCreateInfo sm={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
            .codeSize=sizeof vert_spv,.pCode=vert_spv};
        VkShaderModule vs,fs;
        CK(CreateShaderModule(device,&sm,NULL,&vs));
        sm.codeSize=sizeof frag_spv; sm.pCode=frag_spv;
        CK(CreateShaderModule(device,&sm,NULL,&fs));
        VkPipelineShaderStageCreateInfo stages[2]={
            {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,
             .module=vs,.pName="main"},
            {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,
             .module=fs,.pName="main"}};
        VkPipelineLayoutCreateInfo lci={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        CK(CreatePipelineLayout(device,&lci,NULL,&layout));
        VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
        VkViewport vp={0,0,W,H,0,1};
        VkRect2D area={{0,0},{W,H}};
        VkPipelineViewportStateCreateInfo vps={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
            .viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&area};
        VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .polygonMode=VK_POLYGON_MODE_FILL,.cullMode=VK_CULL_MODE_NONE,.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE,.lineWidth=1.f};
        VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
        VkPipelineColorBlendAttachmentState attachment={.colorWriteMask=15};
        VkPipelineColorBlendStateCreateInfo cb={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
            .attachmentCount=1,.pAttachments=&attachment};
        VkGraphicsPipelineCreateInfo gp={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            .stageCount=2,.pStages=stages,.pVertexInputState=&vi,.pInputAssemblyState=&ia,
            .pViewportState=&vps,.pRasterizationState=&rs,.pMultisampleState=&ms,.pColorBlendState=&cb,
            .layout=layout,.renderPass=render_pass,.subpass=0,.basePipelineIndex=-1};
        puts("Compiling flat triangle");
        CK(CreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&gp,NULL,&pipeline));
        DestroyShaderModule(device,vs,NULL);
        DestroyShaderModule(device,fs,NULL);
        VkRenderPassBeginInfo rpbi={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=render_pass,
            .framebuffer=framebuffer,.renderArea=area,.clearValueCount=1,.pClearValues=&blue};
        CmdBeginRenderPass(command,&rpbi,VK_SUBPASS_CONTENTS_INLINE);
        CmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
        CmdDraw(command,3,1,0,0);
        CmdEndRenderPass(command);
    }
    bar.oldLayout=draw_layout;
    bar.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    bar.srcAccessMask=write_access;
    bar.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    CmdPipelineBarrier(command,write_stage,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,0,NULL,1,&bar);
    VkBufferImageCopy copy={.imageSubresource={.aspectMask=VK_IMAGE_ASPECT_COLOR_BIT,.layerCount=1},
        .imageExtent={W,H,1}};
    CmdCopyImageToBuffer(command,image,bar.newLayout,buffer,1,&copy);
    VkBufferMemoryBarrier bbar={.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
        .srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT,
        .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
        .buffer=buffer,.offset=0,.size=VK_WHOLE_SIZE};
    CmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,NULL,1,&bbar,0,NULL);
    CK(EndCommandBuffer(command));
    VkFence fence;
    VkFenceCreateInfo fci={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    CK(CreateFence(device,&fci,NULL,&fence));
    VkSubmitInfo submit={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&command};
    puts("Submitting single batch");
    CK(QueueSubmit(queue,1,&submit,fence));
    VkResult waited=WaitForFences(device,1,&fence,VK_TRUE,UINT64_C(10000000000));
    if (waited==VK_TIMEOUT) { puts("FAIL fence timeout 10s"); _Exit(3); }
    if (waited!=VK_SUCCESS) FAIL("fence error=%d",waited);
    void *ptr=NULL;
    CK(MapMemory(device,buffer_mem,0,VK_WHOLE_SIZE,0,&ptr));
    if(!(mp.memoryTypes[bm].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)){
        VkMappedMemoryRange m={.sType=VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,.memory=buffer_mem,.size=VK_WHOLE_SIZE};
        CK(InvalidateMappedMemoryRanges(device,1,&m));
    }
    int failed=verify(ptr,clear_only);
    UnmapMemory(device,buffer_mem);
    DestroyFence(device,fence,NULL);
    DestroyCommandPool(device,pool,NULL);
    if (!clear_only) {
        D(DestroyPipeline); D(DestroyPipelineLayout); D(DestroyFramebuffer); D(DestroyRenderPass); D(DestroyImageView);
        DestroyPipeline(device,pipeline,NULL);
        DestroyPipelineLayout(device,layout,NULL);
        DestroyFramebuffer(device,framebuffer,NULL);
        DestroyRenderPass(device,render_pass,NULL);
        DestroyImageView(device,view,NULL);
    }
    DestroyImage(device,image,NULL);
    FreeMemory(device,image_mem,NULL);
    DestroyBuffer(device,buffer,NULL);
    FreeMemory(device,buffer_mem,NULL);
    DestroyDevice(device,NULL);
    DestroyInstance(instance,NULL);
    printf("RESULT %s (%s)\n",failed?"FAIL":"PASS",clear_only?"clear":"triangle");
    return failed;
}

