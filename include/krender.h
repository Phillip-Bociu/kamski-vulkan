#pragma once
#include "glm/fwd.hpp"
#include "vulkan/vulkan_core.h"
#include <mutex>

#if !defined(KVK_GLFW)
#if defined(_WIN32)

#define VK_USE_PLATFORM_WIN32_KHR

#endif  // _WIN32
#endif  // KVK_GLFW

#include <cstdint>
#include <vector>
#include <span>
#include <deque>
#include <functional>
#include <array>
#include <unordered_map>

#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>
#include <glm/glm.hpp>
#include "common.h"

#include <spirv_reflect.h>

#if !defined(KVK_GLFW)

#if defined(_WIN32)
#include <Windows.h>
#endif

#else

#include <GLFW/glfw3.h>

#endif

#define VK_CHECK(call)                                     \
    do {                                                   \
        VkResult result = call;                            \
        if(result != VK_SUCCESS) {                         \
            logError("{} failed: {}", #call, int(result)); \
            return ReturnCode::UNKNOWN;                    \
        }                                                  \
    } while(0)

namespace kvk {
    static constexpr std::uint32_t MAX_IN_FLIGHT_FRAMES = 2;

    struct InitSettings {
        const char*   appName;
        std::uint32_t width;
        std::uint32_t height;

#if !defined(KVK_GLFW)
#if defined(_WIN32)
        HWND window;
#endif
#else
        GLFWwindow* window;
#endif

        bool headless = false;
    };

    struct Pipeline {
        VkPipelineLayout    layout;
        VkPipeline          handle;
        VkPipelineBindPoint bindPoint;

        void                bind(VkCommandBuffer cmd);
        template <typename T>
        void pushConstants(VkCommandBuffer cmd, const T& constants, VkShaderStageFlags shaderStage = 0, u32 offset = 0) {
            if(shaderStage == 0) {
                if(bindPoint == VK_PIPELINE_BIND_POINT_COMPUTE)
                    shaderStage = VK_SHADER_STAGE_COMPUTE_BIT;
                else if(bindPoint == VK_PIPELINE_BIND_POINT_GRAPHICS)
                    shaderStage = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            vkCmdPushConstants(cmd,
                               layout,
                               shaderStage,
                               offset,
                               sizeof(T),
                               &constants);
        }
    };

    struct AllocatedImage {
        VkImage           image = VK_NULL_HANDLE;
        VkImageView       view;
        VmaAllocation     allocation;
        VkExtent3D        extent;
        VkFormat          format;
        VkImageUsageFlags usage;
        u8                mipCount;
        u8                layerCount;
    };

    struct AllocatedBuffer {
        VkBuffer           buffer = VK_NULL_HANDLE;
        VmaAllocation      allocation;
        VkDeviceAddress    address;
        VkBufferUsageFlags usage;
        VkDeviceSize       size;
    };

    struct DescriptorAllocator {
        struct PoolSizeRatio {
            VkDescriptorType type;
            float            ratio;
        };

        void                           init(VkDevice                 device,
                                            std::uint32_t            initialSets,
                                            std::span<PoolSizeRatio> poolRatios);

        void                           clearPools(VkDevice device);
        void                           destroyPools(VkDevice device);

        ReturnCode                     alloc(VkDescriptorSet&      set,
                                             VkDevice              device,
                                             VkDescriptorSetLayout layout,
                                             void*                 pNext = nullptr);

        VkDescriptorPool               getPool(VkDevice device);
        VkDescriptorPool               createPool(VkDevice                 device,
                                                  std::uint32_t            setCount,
                                                  std::span<PoolSizeRatio> poolRatios);

        std::vector<PoolSizeRatio>     ratios;
        std::vector<VkDescriptorPool>  fullPools;
        std::vector<VkDescriptorPool>  readyPools;

        static constexpr std::uint32_t MAX_SETS_PER_POOL = 4096;

        std::uint32_t                  setsPerPool;
    };

    struct DescriptorWriter {
        std::deque<VkDescriptorImageInfo>  imageInfos;
        std::deque<VkDescriptorBufferInfo> bufferInfos;

        std::vector<VkWriteDescriptorSet>  writes;
        int                                bindingCount;

        DescriptorWriter();

        void writeImage(int              binding,
                        VkImageView      view,
                        VkSampler        sampler,
                        VkImageLayout    layout,
                        VkDescriptorType type,
                        std::uint32_t    arrayOffset = 0);
        void writeImage(VkImageView      view,
                        VkSampler        sampler,
                        VkImageLayout    layout,
                        VkDescriptorType type,
                        std::uint32_t    arrayOffset = 0);
        void writeImages(std::span<VkDescriptorImageInfo> imageInfos,
                         VkDescriptorType                 type,
                         std::uint32_t                    arrayOffset = 0);
        void writeImages(int                              binding,
                         std::span<VkDescriptorImageInfo> imageInfos,
                         VkDescriptorType                 type,
                         std::uint32_t                    arrayOffset = 0);

        void writeBuffer(int                 binding,
                         VkBuffer            buffer,
                         const std::uint64_t size,
                         const std::uint64_t offset,
                         VkDescriptorType    type,
                         std::uint32_t       arrayOffset = 0);
        void writeBuffer(VkBuffer            buffer,
                         const std::uint64_t size,
                         const std::uint64_t offset,
                         VkDescriptorType    type,
                         std::uint32_t       arrayOffset = 0);
        void writeBuffers(std::span<VkDescriptorBufferInfo> bufferInfos,
                          VkDescriptorType                  type,
                          std::uint32_t                     arrayOffset = 0);
        void writeBuffers(int                               binding,
                          std::span<VkDescriptorBufferInfo> bufferInfos,
                          VkDescriptorType                  type,
                          std::uint32_t                     arrayOffset = 0);

        void clear();
        void updateSet(VkDevice device, VkDescriptorSet set);
        void push(VkCommandBuffer cmd, u32 setIndex, const kvk::Pipeline& pipeline);
    };

    struct DescriptorSetLayoutBuilder {
        DescriptorSetLayoutBuilder();
        VkDescriptorBindingFlags     flagArray[64];
        VkDescriptorSetLayoutBinding bindings[64];
        std::uint32_t                bindingCount;

        DescriptorSetLayoutBuilder&  addBinding(VkDescriptorType type, std::uint32_t descriptorCount = 1, VkDescriptorBindingFlags flags = 0);
        DescriptorSetLayoutBuilder&  addBinding(u32 binding, VkDescriptorType type, std::uint32_t descriptorCount = 1, VkDescriptorBindingFlags flags = 0);

        bool                         build(VkDescriptorSetLayout& layout,
                                           VkDevice               device,
                                           VkShaderStageFlags     stage);

        bool                         buildPush(VkDescriptorSetLayout& layout,
                                               VkDevice               device,
                                               VkShaderStageFlags     stage);
    };


    struct Descriptor {
        union {
            struct {
                VkImageView image;
                VkSampler   sampler;
            } imageSampler;
            struct {
                VkImageView      image;
                VkDescriptorType imageType;
                std::uint32_t    imageCount;
            };
            struct {
                VkBuffer         buffer;
                VkDescriptorType bufferType;
            };
            VkSampler sampler;
            u32       lastUploadedImageIndex;
        };

        enum {
            NONE,

            IMAGE_SAMPLER,
            IMAGE,
            BUFFER,
            SAMPLER,
        } type = NONE;
    };

    struct DescriptorSet {
        VkDescriptorSet            handle = VK_NULL_HANDLE;
        std::array<Descriptor, 64> descriptors;
        VkShaderStageFlags         shaderStage = 0;
        std::uint32_t              count       = 0;

        bool                       operator==(const kvk::DescriptorSet& other) const noexcept {
            if(this->shaderStage != other.shaderStage)
                return false;
            if(this->count != other.count)
                return false;
            for(int i = 0; i != this->count; i++) {
                if(this->descriptors[i].type != other.descriptors[i].type)
                    return false;
                switch(this->descriptors[i].type) {
                case kvk::Descriptor::IMAGE: {
                    if(this->descriptors[i].imageType != other.descriptors[i].imageType)
                        return false;
                } break;

                case kvk::Descriptor::BUFFER: {
                    if(this->descriptors[i].bufferType != other.descriptors[i].bufferType)
                        return false;
                } break;

                default: {
                } break;
                }
            }
            return true;
        }
    };


    struct PipelineLayoutInfo {
        std::vector<VkPushConstantRange>   pushConstantRanges;
        std::vector<VkDescriptorSetLayout> layouts;

        bool                               operator==(const PipelineLayoutInfo& other) const noexcept {
            if(this->pushConstantRanges.size() != other.pushConstantRanges.size())
                return false;
            if(this->layouts.size() != other.layouts.size())
                return false;

            for(int i = 0; i != this->pushConstantRanges.size(); i++) {
                if(memcmp(&this->pushConstantRanges[i], &other.pushConstantRanges[i], sizeof(VkPushConstantRange)) != 0)
                    return false;
            }

            for(int i = 0; i != this->layouts.size(); i++) {
                if(this->layouts[i] != other.layouts[i])
                    return false;
            }

            return true;
        }
    };

    inline bool operator==(const VkPipelineLayoutCreateInfo& a, const VkPipelineLayoutCreateInfo& b) {
        if(a.setLayoutCount != b.setLayoutCount)
            return false;
        if(a.pushConstantRangeCount != b.pushConstantRangeCount)
            return false;

        for(int i = 0; i != a.setLayoutCount; i++) {
            if(a.pSetLayouts[i] != b.pSetLayouts[i])
                return false;
        }

        for(int i = 0; i != a.pushConstantRangeCount; i++) {
            if(memcmp(&a.pPushConstantRanges[i], &b.pPushConstantRanges[i], sizeof(VkPushConstantRange)) != 0)
                return false;
        }

        return true;
    }

    struct DescriptorSetLayoutHash {
        size_t operator()(const kvk::DescriptorSet& s) const noexcept {
            size_t retval = std::hash<std::uint32_t>()(s.shaderStage);
            for(std::uint32_t i = 0; i != s.count; i++) {
                switch(s.descriptors[i].type) {
                case kvk::Descriptor::IMAGE_SAMPLER: {
                    retval = (retval << 1) ^ std::hash<std::uint32_t>()(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
                } break;

                case kvk::Descriptor::IMAGE: {
                    retval = (retval << 1) ^ std::hash<std::uint32_t>()(s.descriptors[i].imageType);
                    retval = (retval << 1) ^ std::hash<std::uint32_t>()(s.descriptors[i].imageCount);
                } break;

                case kvk::Descriptor::SAMPLER: {
                    retval = (retval << 1) ^ std::hash<std::uint32_t>()(VK_DESCRIPTOR_TYPE_SAMPLER);
                } break;

                case kvk::Descriptor::BUFFER: {
                    retval = (retval << 1) ^ std::hash<std::uint32_t>()(s.descriptors[i].bufferType);
                } break;

                case kvk::Descriptor::NONE: {
                } break;
                }
            }
            return retval;
        }
    };

    struct PipelineLayoutHash {
        size_t operator()(const kvk::PipelineLayoutInfo& s) const noexcept {
            size_t retval = 0;
            for(int i = 0; i != s.layouts.size(); i++) {
                retval = (retval << 1) ^ std::hash<void*>()(s.layouts[i]);
            }

            for(int i = 0; i != s.pushConstantRanges.size(); i++) {
                retval = (retval << 1) ^ std::hash<std::uint32_t>()(s.pushConstantRanges[i].size);
                retval = (retval << 1) ^ std::hash<std::uint32_t>()(s.pushConstantRanges[i].offset);
                retval = (retval << 1) ^ std::hash<std::uint32_t>()(s.pushConstantRanges[i].stageFlags);
            }
            return retval;
        }
    };

    struct Cache {
        struct RendererState*                                                             state;

        std::mutex                                                                        pipelineMutex;
        std::unordered_map<std::string, Pipeline>                                         pipelines;

        std::mutex                                                                        descriptorMutex;
        std::unordered_map<std::string, DescriptorSet>                                    descriptors;

        std::mutex                                                                        perFrameDescriptorMutex;
        std::unordered_map<std::string, std::array<DescriptorSet, MAX_IN_FLIGHT_FRAMES>>  perFrameDescriptors;

        std::mutex                                                                        descriptorLayoutMutex;
        std::unordered_map<DescriptorSet, VkDescriptorSetLayout, DescriptorSetLayoutHash> descriptorLayouts;

        std::mutex                                                                        pipelineLayoutMutex;
        std::unordered_map<kvk::PipelineLayoutInfo, VkPipelineLayout, PipelineLayoutHash> pipelineLayouts;
    };

    struct DescriptorSetBuilder {
        Cache&                             cache;
        Descriptor                         descriptors[64];
        DescriptorWriter                   writer;
        std::uint32_t                      count = 0;
        // used for image descriptor indexing
        std::vector<VkDescriptorImageInfo> imageInfoVector;

        DescriptorSetBuilder(Cache& cache);

        DescriptorSetBuilder& image(VkImageView imageView, VkSampler sampler, VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);  // assumed, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
        DescriptorSetBuilder& image(VkImageView imageView, VkDescriptorType type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        DescriptorSetBuilder& images(std::span<AllocatedImage> imagesToUpload, u32 offset, VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);  // assumed, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE

        DescriptorSetBuilder& buffer(VkBuffer buffer, VkDescriptorType type, u64 size = VK_WHOLE_SIZE, u64 offset = 0);
        DescriptorSetBuilder& sampler(VkSampler sampler);

        DescriptorSet         build(const std::string& name, VkShaderStageFlags shaderStage);
        DescriptorSet         buildPerFrame(const std::string& name, VkShaderStageFlags shaderStage);

        void                  push(VkCommandBuffer commandBuffer, u32 setIndex, const kvk::Pipeline& pipeline);

        void                  buildInternal(std::string_view name, DescriptorSet& set);
    };


    struct RenderPassBuilder {
    private:
        std::vector<VkRenderingAttachmentInfo> colorAttachments;
        VkRenderingAttachmentInfo              depthAttachment;
        VkRenderingAttachmentInfo              stencilAttachment;
        bool                                   combinedDepthStencil : 1;
        bool                                   hasDepth : 1;
        bool                                   hasStencil : 1;

    public:
        RenderPassBuilder();
        RenderPassBuilder& addColorAttachment(VkImageView         view,
                                              VkAttachmentLoadOp  loadOp      = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                              glm::vec4           clearColor  = { 0.0f, 0.0f, 0.0f, 1.0f },
                                              VkAttachmentStoreOp storeOp     = VK_ATTACHMENT_STORE_OP_STORE,
                                              VkImageLayout       imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        RenderPassBuilder& addColorAttachment(VkImageView         view,
                                              VkAttachmentLoadOp  loadOp,
                                              glm::uvec4          clearValues,
                                              VkAttachmentStoreOp storeOp     = VK_ATTACHMENT_STORE_OP_STORE,
                                              VkImageLayout       imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

        RenderPassBuilder& setDepthAttachment(VkImageView         view,
                                              bool                combinedDepthStencil = false,
                                              VkAttachmentLoadOp  loadOp               = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                              float               depthClear           = 1.0f,
                                              std::uint32_t       stencil              = 0,
                                              VkAttachmentStoreOp storeOp              = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                                              VkImageLayout       imageLayout          = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);

        RenderPassBuilder& setStencilAttachment(VkImageView         view,
                                                VkAttachmentLoadOp  loadOp      = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                                std::uint32_t       stencil     = 0,
                                                VkAttachmentStoreOp storeOp     = VK_ATTACHMENT_STORE_OP_STORE,
                                                VkImageLayout       imageLayout = VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL);

        void               cmdBeginRendering(VkCommandBuffer cmd,
                                             VkExtent2D      extent,
                                             VkOffset2D      offset     = { 0, 0 },
                                             std::uint32_t   layerCount = 1);
    };

    struct PipelineBuilder {
        PipelineBuilder();

        std::vector<VkDynamicState>                    dynamicState;
        std::vector<VkVertexInputAttributeDescription> vertexInputAttributes;
        std::uint32_t                                  vertexInputAttributesSize;

        enum ShaderStage {
            SHADER_STAGE_VERTEX,
            SHADER_STAGE_FRAGMENT,
            SHADER_STAGE_COMPUTE,

            SHADER_STAGE_COUNT
        };

        std::string_view                                             shaderNames[SHADER_STAGE_COUNT];
        std::vector<VkSpecializationMapEntry>                        specializationConstants[SHADER_STAGE_COUNT];
        std::vector<std::uint8_t>                                    specializationConstantData[SHADER_STAGE_COUNT];

        std::vector<VkFormat>                                        colorAttachmentFormats;
        VkPipeline                                                   basePipeline;
        bool                                                         allowDerivatives;
        u32                                                          pushDescriptorIndex = INVALID_ID;

        VkPipelineLayout                                             pipelineLayout;
        VkPipelineViewportStateCreateInfo                            viewportState;
        VkPipelineColorBlendAttachmentState                          colorBlendAttachment;
        // -1 supplies the default for all targets; nonnegative keys override individual targets.
        std::unordered_map<int, VkPipelineColorBlendAttachmentState> colorBlendAttachments;
        VkPipelineColorBlendStateCreateInfo                          blendState;
        VkPipelineVertexInputStateCreateInfo                         inputState;
        VkPipelineDynamicStateCreateInfo                             dynamicStateInfo;
        VkPipelineInputAssemblyStateCreateInfo                       inputAssembly;
        VkPipelineMultisampleStateCreateInfo                         multisample;
        VkPipelineDepthStencilStateCreateInfo                        depthStencil;
        VkPipelineRenderingCreateInfo                                renderInfo;
        VkPipelineRasterizationStateCreateInfo                       rasterizer;

        PipelineBuilder&                                             setPushDescriptor(u32 setIndex);
        PipelineBuilder&                                             addShaders(std::string_view name, VkShaderStageFlags stageFlags);
        PipelineBuilder&                                             clearShaders(VkShaderStageFlags stageFlags = VK_SHADER_STAGE_ALL);
        PipelineBuilder&                                             setInputTopology(VkPrimitiveTopology topology);
        PipelineBuilder&                                             setPrimitiveRestart(bool enable);
        PipelineBuilder&                                             setPolygonMode(VkPolygonMode poly);
        PipelineBuilder&                                             addDynamicState(VkDynamicState state);
        PipelineBuilder&                                             setLineWidth(float width);
        PipelineBuilder&                                             setCullMode(VkCullModeFlags cullMode, VkFrontFace face);
        PipelineBuilder&                                             setDepthClamp(bool enable);
        PipelineBuilder&                                             setDepthBias(float constantFactor, float slopeFactor, float clamp);
        PipelineBuilder&                                             setSampleCount(VkSampleCountFlagBits samples);
        PipelineBuilder&                                             addColorAttachmentFormat(VkFormat format, std::uint32_t count = 1);
        PipelineBuilder&                                             setDepthAttachmentFormat(VkFormat format);
        PipelineBuilder&                                             setStencilAttachmentFormat(VkFormat format);
        PipelineBuilder&                                             setBasePipeline(VkPipeline pipeline);
        PipelineBuilder&                                             setAllowDerivatives(bool allow);
        PipelineBuilder&                                             setPipelineLayout(VkPipelineLayout layout);

        PipelineBuilder&                                             enableDepthTest(bool depthWriteEnable, VkCompareOp op);
        PipelineBuilder&                                             enableDepthBounds(float minBounds, float maxBounds);
        PipelineBuilder&                                             enableStencilTest(VkCompareOp compareOp, bool enableWriting);
        PipelineBuilder&                                             enableStencilTest(const VkStencilOpState& front, const VkStencilOpState& back);
        PipelineBuilder&                                             enableBlendingAdditive();
        PipelineBuilder&                                             enableBlendingAlpha();
        PipelineBuilder&                                             setColorBlendAttachment(int target, const VkPipelineColorBlendAttachmentState& attachment);

        PipelineBuilder&                                             disableBlending();

        PipelineBuilder&                                             addVertexInputAttribute(VkFormat      format,
                                                                                             std::uint32_t offset,
                                                                                             std::uint32_t size);

        PipelineBuilder&                                             clearSpecializationConstants(const ShaderStage shaderStage = SHADER_STAGE_COUNT);
        PipelineBuilder&                                             addSpecializationConstantData(const void* data, const std::uint64_t size, std::uint32_t constantId, const ShaderStage shaderStage);
        template <typename T>
        PipelineBuilder& addSpecializationConstant(const T& constant, const std::uint32_t constantId, const ShaderStage shaderStage) {
            addSpecializationConstantData(&constant, sizeof(T), constantId, shaderStage);
            return *this;
        }

        PipelineBuilder& addSpecializationConstantData(const void* data, const std::uint64_t size, const ShaderStage shaderStage);
        template <typename T>
        PipelineBuilder& addSpecializationConstant(const T& constant, const ShaderStage shaderStage) {
            addSpecializationConstantData(&constant, sizeof(T), shaderStage);
            return *this;
        }

        ReturnCode build(Pipeline&        pipeline,
                         Cache&           cache,
                         VkDevice         device,
                         std::string_view name);
        ReturnCode buildCompute(Pipeline&        pipeline,
                                Cache&           cache,
                                VkDevice         device,
                                std::string_view name);
    };

    struct Mesh {
        AllocatedBuffer indices;
        AllocatedBuffer vertices;
        VkDeviceAddress vertexBufferAddress;
        std::uint32_t   indexCount;
    };

    union CubemapContents {
        struct {
            const void* left;
            const void* right;
            const void* top;
            const void* bottom;
            const void* back;
            const void* front;
        };
        const char* imageContents[6];
    };

    struct Queue {
        VkQueue                      handle;
        VkQueue                      secondaryHandle;
        std::mutex                   submitMutex;
        std::mutex                   poolMutex;
        std::condition_variable      poolCvar;
        std::vector<bool>            isSlotOccupied;
        std::vector<VkCommandPool>   pools;
        std::vector<VkCommandBuffer> commandBuffers;
        std::vector<VkFence>         fences;

        std::uint32_t                familyIndex;
        std::uint32_t                freePoolCount;
        VkQueueFlags                 flags;
    };

    struct PoolInfo {
        Queue*        queue;
        std::uint32_t poolIndex;
    };

    struct FrameData {
        std::uint32_t                      swapchainImageIndex;

        Queue*                             queue;
        VkFence                            inFlightFence;
        VkCommandBuffer                    commandBuffer;

        VkSemaphore                        imageAvailableSemaphore;

        std::vector<std::function<void()>> deletionQueue;
    };


    struct ExtensionSupport {
        bool rayTracing : 1;
    };

    struct RendererState {
        std::uint32_t                                 currentFrame;

        VmaAllocator                                  allocator;

        VkInstance                                    instance;
        VkDevice                                      device;
        VkPhysicalDevice                              physicalDevice;
        std::uint32_t                                 transferFamilyIndex;
        std::uint32_t                                 graphicsFamilyIndex;
        std::uint32_t                                 presentFamilyIndex;
        std::uint32_t                                 computeFamilyIndex;

        Queue*                                        queues;
        std::uint32_t                                 queueCount;

        VkSurfaceKHR                                  surface;

        DescriptorAllocator                           descriptors;
        FrameData                                     frames[MAX_IN_FLIGHT_FRAMES];

        // Extension support

        ExtensionSupport                              supportedExtensions;

        //
        // Swapchain stuff

        // no surface, swapchain or present: see InitSettings::headless
        bool                                          headless;
        VkSwapchainKHR                                swapchain;
        std::uint32_t                                 swapchainImageCount;
        std::vector<VkImage>                          swapchainImages;
        std::vector<VkImageView>                      swapchainImageViews;
        std::vector<VkSemaphore>                      renderFinishedSemaphores;
        VkExtent2D                                    swapchainExtent;
        VkSurfaceFormatKHR                            swapchainImageFormat;
        VkPresentModeKHR                              swapchainPresentMode;
        VkImageUsageFlags                             swapchainImageUsage;

        //
        // Limits
        //
        VkPhysicalDeviceLimits                        limits;
        VkPhysicalDeviceSubgroupSizeControlProperties subgroupProps;
    };


    ReturnCode init(RendererState& state, const InitSettings* settings);

    FrameData* startFrame(RendererState& state, std::uint32_t& frameIndex);

    ReturnCode endFrame(RendererState& state, FrameData& frame);


    ReturnCode createSwapchain(RendererState&     state,
                               VkExtent2D         extent,
                               VkSurfaceFormatKHR format,
                               VkPresentModeKHR   presentMode,
                               std::uint32_t      imageCount,
                               VkSwapchainKHR     oldSwapchain = VK_NULL_HANDLE);

    ReturnCode recreateSwapchain(RendererState&      state,
                                 const std::uint32_t x,
                                 const std::uint32_t y);

    ReturnCode createBuffer(AllocatedBuffer&   buffer,
                            VkDevice           device,
                            VmaAllocator       allocator,
                            std::uint64_t      size,
                            VkBufferUsageFlags bufferUsage,
                            VmaMemoryUsage     memoryUsage);

    void       destroyBuffer(AllocatedBuffer& buffer,
                             VmaAllocator     allocator);

    ReturnCode createImage(AllocatedImage&         image,
                           RendererState&          state,
                           const VkFormat          format,
                           const VkExtent3D        extent,
                           const VkImageUsageFlags usageFlags,
                           bool                    isCubemap = false,
                           std::uint32_t           mipLevels = 1);

    ReturnCode createImage(AllocatedImage&         image,
                           RendererState&          state,
                           const void*             data,
                           const VkFormat          format,
                           const VkExtent3D        extent,
                           const VkImageUsageFlags usageFlags,
                           std::uint32_t           mipLevels = 1);

    ReturnCode createCubemap(AllocatedImage&         image,
                             RendererState&          state,
                             const CubemapContents&  data,
                             const VkFormat          format,
                             const VkExtent2D        extent,
                             const VkImageUsageFlags usageFlags);

    void       destroyImage(AllocatedImage& image,
                            VkDevice        device,
                            VmaAllocator    allocator);

    ReturnCode createMesh(kvk::Mesh&               mesh,
                          RendererState&           state,
                          std::span<std::uint32_t> indices,
                          std::span<std::uint8_t>  vertices);

    ReturnCode createQueue(Queue&         queue,
                           RendererState& state,
                           VkQueueFlags   flags,
                           std::uint32_t  queueFamilyIndex,
                           bool           hasSecondaryQueue = false);

    PoolInfo   lockCommandPool(RendererState& state, VkQueueFlags desiredQueueFlags = VK_QUEUE_GRAPHICS_BIT);
    void       unlockCommandPool(RendererState& state, PoolInfo& poolInfo);

    template <typename... Sets>
    void bindDescriptorSetsInternal(VkCommandBuffer      commandBuffer,
                                    kvk::Pipeline&       pipeline,
                                    VkDescriptorSet*     setArray,
                                    const u32            setCount,
                                    const DescriptorSet& set,
                                    Sets&&... sets) {
        if constexpr(sizeof...(sets) == 0) {
            setArray[setCount] = set.handle;
            vkCmdBindDescriptorSets(commandBuffer,
                                    pipeline.bindPoint,
                                    pipeline.layout,
                                    0,
                                    setCount + 1,
                                    setArray,
                                    0,
                                    nullptr);
        } else {
            setArray[setCount] = set.handle;
            bindDescriptorSetsInternal(commandBuffer, pipeline, setArray, setCount + 1, std::forward<Sets>(sets)...);
        }
    }

    template <typename... Sets>
    void bindDescriptorSets(VkCommandBuffer commandBuffer, kvk::Pipeline& pipeline, Sets&&... sets) {
        VkDescriptorSet setArray[sizeof...(sets)];
        bindDescriptorSetsInternal(commandBuffer,
                                   pipeline,
                                   setArray,
                                   0,
                                   std::forward<Sets>(sets)...);
    }

    VkResult              vkSetDebugUtilsObjectName(VkDevice device, const VkDebugUtilsObjectNameInfoEXT* nameInfo);
    void                  vkCmdSetPolygonMode(VkCommandBuffer commandBuffer, VkPolygonMode polygonMode);

    VkDescriptorSetLayout descriptorSetLayoutFromCache(Cache&               cache,
                                                       const DescriptorSet& set,
                                                       const VkDevice       device,
                                                       bool                 isPushDescriptor,
                                                       std::string_view     name);

}
