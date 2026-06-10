#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#ifndef PROJECT_COMPUTE_SHADER_PATH
#define PROJECT_COMPUTE_SHADER_PATH "shaders/invaders.comp.spv"
#endif

#ifndef PROJECT_VERTEX_SHADER_PATH
#define PROJECT_VERTEX_SHADER_PATH "shaders/invaders.vert.spv"
#endif

#ifndef PROJECT_FRAGMENT_SHADER_PATH
#define PROJECT_FRAGMENT_SHADER_PATH "shaders/invaders.frag.spv"
#endif

#define WINDOW_WIDTH 1280
#define WINDOW_HEIGHT 720
#define INVADER_COUNT 256u
#define WORKGROUP_SIZE 64u
#define MAX_SWAPCHAIN_IMAGES 8u
#define MAX_FRAMES_IN_FLIGHT 2u

typedef struct Invader {
    float position[2];
    float velocity[2];
    uint32_t alive;
    uint32_t padding;
} Invader;

typedef struct SceneData {
    float deltaTime;
    float screenWidth;
    uint32_t invaderCount;
} SceneData;

typedef struct RenderData {
    float screenWidth;
    float screenHeight;
    float pointSize;
    uint32_t invaderCount;
} RenderData;

typedef struct AppState {
    GLFWwindow *window;
    uint32_t maxFrames;

    VkInstance instance;
    VkSurfaceKHR surface;
    VkPhysicalDevice physicalDevice;
    VkDevice device;
    uint32_t queueFamilyIndex;
    VkQueue queue;

    VkSwapchainKHR swapchain;
    VkFormat swapchainFormat;
    VkExtent2D swapchainExtent;
    uint32_t swapchainImageCount;
    VkImage swapchainImages[MAX_SWAPCHAIN_IMAGES];
    VkImageView swapchainImageViews[MAX_SWAPCHAIN_IMAGES];
    VkFramebuffer swapchainFramebuffers[MAX_SWAPCHAIN_IMAGES];

    VkBuffer invaderBuffer;
    VkDeviceMemory invaderMemory;

    VkDescriptorSetLayout descriptorSetLayout;
    VkDescriptorPool descriptorPool;
    VkDescriptorSet descriptorSet;

    VkPipelineLayout computePipelineLayout;
    VkPipeline computePipeline;
    VkRenderPass renderPass;
    VkPipelineLayout graphicsPipelineLayout;
    VkPipeline graphicsPipeline;

    VkCommandPool commandPool;
    VkCommandBuffer commandBuffers[MAX_SWAPCHAIN_IMAGES];

    VkSemaphore imageAvailableSemaphores[MAX_FRAMES_IN_FLIGHT];
    VkSemaphore renderFinishedSemaphores[MAX_FRAMES_IN_FLIGHT];
    VkFence inFlightFences[MAX_FRAMES_IN_FLIGHT];
    VkFence imagesInFlight[MAX_SWAPCHAIN_IMAGES];
    uint32_t currentFrame;
} AppState;

static void fail(const char *message, VkResult result) {
    fprintf(stderr, "%s (VkResult=%d)\n", message, result);
    exit(EXIT_FAILURE);
}

static void fail_message(const char *message) {
    fprintf(stderr, "%s\n", message);
    exit(EXIT_FAILURE);
}

static void check_vk(VkResult result, const char *message) {
    if (result != VK_SUCCESS) {
        fail(message, result);
    }
}

static uint8_t *read_binary_file(const char *path, size_t *sizeOut) {
    FILE *file = fopen(path, "rb");
    uint8_t *bytes;
    long fileSize;
    size_t bytesRead;

    if (file == NULL) {
        fprintf(stderr, "Could not open shader binary: %s\n", path);
        return NULL;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }

    fileSize = ftell(file);
    if (fileSize <= 0) {
        fclose(file);
        return NULL;
    }

    if (fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }

    bytes = (uint8_t *)malloc((size_t)fileSize);
    if (bytes == NULL) {
        fclose(file);
        return NULL;
    }

    bytesRead = fread(bytes, 1, (size_t)fileSize, file);
    fclose(file);
    if (bytesRead != (size_t)fileSize) {
        free(bytes);
        return NULL;
    }

    *sizeOut = (size_t)fileSize;
    return bytes;
}

static uint32_t find_memory_type(const VkPhysicalDeviceMemoryProperties *memoryProperties, uint32_t typeBits, VkMemoryPropertyFlags requiredFlags) {
    uint32_t index;

    for (index = 0; index < memoryProperties->memoryTypeCount; ++index) {
        bool typeMatches = (typeBits & (1u << index)) != 0u;
        bool flagsMatch = (memoryProperties->memoryTypes[index].propertyFlags & requiredFlags) == requiredFlags;
        if (typeMatches && flagsMatch) {
            return index;
        }
    }

    fail_message("No suitable Vulkan memory type was found.");
    return 0;
}

static VkShaderModule create_shader_module(VkDevice device, const char *path) {
    size_t shaderSize = 0;
    uint8_t *shaderBytes = read_binary_file(path, &shaderSize);
    VkShaderModuleCreateInfo createInfo;
    VkShaderModule shaderModule;

    if (shaderBytes == NULL) {
        fprintf(stderr, "Build the project first so the compiled shader exists at %s\n", path);
        exit(EXIT_FAILURE);
    }

    memset(&createInfo, 0, sizeof(createInfo));
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = shaderSize;
    createInfo.pCode = (const uint32_t *)shaderBytes;
    check_vk(vkCreateShaderModule(device, &createInfo, NULL, &shaderModule), "Failed to create shader module");
    free(shaderBytes);

    return shaderModule;
}

static void init_window(AppState *app) {
    if (glfwInit() == GLFW_FALSE) {
        fail_message("Failed to initialize GLFW.");
    }

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    app->window = glfwCreateWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Space Invaders Vulkan", NULL, NULL);
    if (app->window == NULL) {
        fail_message("Failed to create GLFW window.");
    }
}

static void create_instance(AppState *app) {
    VkApplicationInfo appInfo;
    VkInstanceCreateInfo createInfo;
    uint32_t extensionCount = 0;
    const char **extensions = glfwGetRequiredInstanceExtensions(&extensionCount);

    if (extensions == NULL || extensionCount == 0u) {
        fail_message("GLFW did not report required Vulkan instance extensions.");
    }

    memset(&appInfo, 0, sizeof(appInfo));
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "SpaceInvadersVulkan";
    appInfo.applicationVersion = VK_MAKE_API_VERSION(0, 0, 2, 0);
    appInfo.pEngineName = "none";
    appInfo.engineVersion = VK_MAKE_API_VERSION(0, 0, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    memset(&createInfo, 0, sizeof(createInfo));
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = extensionCount;
    createInfo.ppEnabledExtensionNames = extensions;

    check_vk(vkCreateInstance(&createInfo, NULL, &app->instance), "Failed to create Vulkan instance");
}

static void create_surface(AppState *app) {
    VkResult result = glfwCreateWindowSurface(app->instance, app->window, NULL, &app->surface);
    check_vk(result, "Failed to create window surface");
}

static bool device_supports_swapchain(VkPhysicalDevice physicalDevice) {
    uint32_t extensionCount = 0;
    VkExtensionProperties *extensions = NULL;
    uint32_t index;
    bool foundSwapchain = false;

    check_vk(vkEnumerateDeviceExtensionProperties(physicalDevice, NULL, &extensionCount, NULL), "Failed to enumerate device extensions");
    if (extensionCount == 0u) {
        return false;
    }

    extensions = (VkExtensionProperties *)malloc(sizeof(VkExtensionProperties) * extensionCount);
    if (extensions == NULL) {
        fail_message("Failed to allocate device extension list.");
    }

    check_vk(vkEnumerateDeviceExtensionProperties(physicalDevice, NULL, &extensionCount, extensions), "Failed to enumerate device extensions");

    for (index = 0; index < extensionCount; ++index) {
        if (strcmp(extensions[index].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
            foundSwapchain = true;
            break;
        }
    }

    free(extensions);
    return foundSwapchain;
}

static void pick_physical_device(AppState *app) {
    uint32_t deviceCount = 0;
    VkPhysicalDevice devices[16];
    VkResult result;
    uint32_t deviceIndex;

    result = vkEnumeratePhysicalDevices(app->instance, &deviceCount, NULL);
    check_vk(result, "Failed to enumerate physical devices");
    if (deviceCount == 0u) {
        fail_message("No Vulkan-capable GPUs were found.");
    }

    if (deviceCount > 16u) {
        deviceCount = 16u;
    }

    result = vkEnumeratePhysicalDevices(app->instance, &deviceCount, devices);
    check_vk(result, "Failed to enumerate physical devices");

    for (deviceIndex = 0; deviceIndex < deviceCount; ++deviceIndex) {
        uint32_t queueFamilyCount = 0;
        VkQueueFamilyProperties queueFamilies[32];
        uint32_t queueIndex;

        if (!device_supports_swapchain(devices[deviceIndex])) {
            continue;
        }

        vkGetPhysicalDeviceQueueFamilyProperties(devices[deviceIndex], &queueFamilyCount, NULL);
        if (queueFamilyCount > 32u) {
            queueFamilyCount = 32u;
        }
        vkGetPhysicalDeviceQueueFamilyProperties(devices[deviceIndex], &queueFamilyCount, queueFamilies);

        for (queueIndex = 0; queueIndex < queueFamilyCount; ++queueIndex) {
            VkBool32 presentSupport = VK_FALSE;

            if ((queueFamilies[queueIndex].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0u) {
                continue;
            }
            if ((queueFamilies[queueIndex].queueFlags & VK_QUEUE_COMPUTE_BIT) == 0u) {
                continue;
            }

            check_vk(vkGetPhysicalDeviceSurfaceSupportKHR(devices[deviceIndex], queueIndex, app->surface, &presentSupport), "Failed to query surface support");
            if (presentSupport == VK_FALSE) {
                continue;
            }

            {
                VkPhysicalDeviceProperties properties;
                app->physicalDevice = devices[deviceIndex];
                app->queueFamilyIndex = queueIndex;
                vkGetPhysicalDeviceProperties(app->physicalDevice, &properties);
                printf("Using GPU: %s\n", properties.deviceName);
                printf("Vulkan API: %u.%u.%u\n",
                    VK_API_VERSION_MAJOR(properties.apiVersion),
                    VK_API_VERSION_MINOR(properties.apiVersion),
                    VK_API_VERSION_PATCH(properties.apiVersion));
                return;
            }
        }
    }

    fail_message("No Vulkan device with graphics, compute, and present support was found.");
}

static void create_device(AppState *app) {
    float queuePriority = 1.0f;
    const char *deviceExtensions[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    VkDeviceQueueCreateInfo queueCreateInfo;
    VkDeviceCreateInfo createInfo;

    memset(&queueCreateInfo, 0, sizeof(queueCreateInfo));
    queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueCreateInfo.queueFamilyIndex = app->queueFamilyIndex;
    queueCreateInfo.queueCount = 1;
    queueCreateInfo.pQueuePriorities = &queuePriority;

    memset(&createInfo, 0, sizeof(createInfo));
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount = 1;
    createInfo.pQueueCreateInfos = &queueCreateInfo;
    createInfo.enabledExtensionCount = 1;
    createInfo.ppEnabledExtensionNames = deviceExtensions;

    check_vk(vkCreateDevice(app->physicalDevice, &createInfo, NULL, &app->device), "Failed to create logical device");
    vkGetDeviceQueue(app->device, app->queueFamilyIndex, 0, &app->queue);
}

static VkSurfaceFormatKHR choose_surface_format(const VkSurfaceFormatKHR *formats, uint32_t formatCount) {
    uint32_t index;

    for (index = 0; index < formatCount; ++index) {
        if (formats[index].format == VK_FORMAT_B8G8R8A8_UNORM && formats[index].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            return formats[index];
        }
    }

    return formats[0];
}

static VkPresentModeKHR choose_present_mode(const VkPresentModeKHR *presentModes, uint32_t presentModeCount) {
    uint32_t index;

    for (index = 0; index < presentModeCount; ++index) {
        if (presentModes[index] == VK_PRESENT_MODE_MAILBOX_KHR) {
            return presentModes[index];
        }
    }

    return VK_PRESENT_MODE_FIFO_KHR;
}

static VkExtent2D choose_swapchain_extent(AppState *app, const VkSurfaceCapabilitiesKHR *capabilities) {
    VkExtent2D extent;
    int width = 0;
    int height = 0;

    if (capabilities->currentExtent.width != UINT32_MAX) {
        return capabilities->currentExtent;
    }

    glfwGetFramebufferSize(app->window, &width, &height);
    extent.width = (uint32_t)width;
    extent.height = (uint32_t)height;

    if (extent.width < capabilities->minImageExtent.width) {
        extent.width = capabilities->minImageExtent.width;
    }
    if (extent.width > capabilities->maxImageExtent.width) {
        extent.width = capabilities->maxImageExtent.width;
    }
    if (extent.height < capabilities->minImageExtent.height) {
        extent.height = capabilities->minImageExtent.height;
    }
    if (extent.height > capabilities->maxImageExtent.height) {
        extent.height = capabilities->maxImageExtent.height;
    }

    return extent;
}

static void create_swapchain(AppState *app) {
    VkSurfaceCapabilitiesKHR capabilities;
    VkSurfaceFormatKHR *formats = NULL;
    VkPresentModeKHR *presentModes = NULL;
    uint32_t formatCount = 0;
    uint32_t presentModeCount = 0;
    VkSurfaceFormatKHR surfaceFormat;
    VkPresentModeKHR presentMode;
    VkSwapchainCreateInfoKHR createInfo;
    uint32_t imageCount;
    uint32_t index;

    check_vk(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(app->physicalDevice, app->surface, &capabilities), "Failed to get surface capabilities");

    check_vk(vkGetPhysicalDeviceSurfaceFormatsKHR(app->physicalDevice, app->surface, &formatCount, NULL), "Failed to get surface formats");
    if (formatCount == 0u) {
        fail_message("No Vulkan surface formats are available.");
    }

    formats = (VkSurfaceFormatKHR *)malloc(sizeof(VkSurfaceFormatKHR) * formatCount);
    if (formats == NULL) {
        fail_message("Failed to allocate surface format list.");
    }
    check_vk(vkGetPhysicalDeviceSurfaceFormatsKHR(app->physicalDevice, app->surface, &formatCount, formats), "Failed to get surface formats");

    check_vk(vkGetPhysicalDeviceSurfacePresentModesKHR(app->physicalDevice, app->surface, &presentModeCount, NULL), "Failed to get present modes");
    if (presentModeCount == 0u) {
        fail_message("No Vulkan present modes are available.");
    }

    presentModes = (VkPresentModeKHR *)malloc(sizeof(VkPresentModeKHR) * presentModeCount);
    if (presentModes == NULL) {
        free(formats);
        fail_message("Failed to allocate present mode list.");
    }
    check_vk(vkGetPhysicalDeviceSurfacePresentModesKHR(app->physicalDevice, app->surface, &presentModeCount, presentModes), "Failed to get present modes");

    surfaceFormat = choose_surface_format(formats, formatCount);
    presentMode = choose_present_mode(presentModes, presentModeCount);
    app->swapchainExtent = choose_swapchain_extent(app, &capabilities);

    imageCount = capabilities.minImageCount + 1u;
    if (capabilities.maxImageCount > 0u && imageCount > capabilities.maxImageCount) {
        imageCount = capabilities.maxImageCount;
    }
    if (imageCount > MAX_SWAPCHAIN_IMAGES) {
        fail_message("Swapchain requires more images than this demo allocates.");
    }

    memset(&createInfo, 0, sizeof(createInfo));
    createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface = app->surface;
    createInfo.minImageCount = imageCount;
    createInfo.imageFormat = surfaceFormat.format;
    createInfo.imageColorSpace = surfaceFormat.colorSpace;
    createInfo.imageExtent = app->swapchainExtent;
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    createInfo.preTransform = capabilities.currentTransform;
    createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    createInfo.presentMode = presentMode;
    createInfo.clipped = VK_TRUE;

    check_vk(vkCreateSwapchainKHR(app->device, &createInfo, NULL, &app->swapchain), "Failed to create swapchain");

    check_vk(vkGetSwapchainImagesKHR(app->device, app->swapchain, &imageCount, NULL), "Failed to get swapchain images");
    app->swapchainImageCount = imageCount;
    check_vk(vkGetSwapchainImagesKHR(app->device, app->swapchain, &imageCount, app->swapchainImages), "Failed to get swapchain images");

    app->swapchainFormat = surfaceFormat.format;

    free(presentModes);
    free(formats);

    for (index = 0; index < app->swapchainImageCount; ++index) {
        VkImageViewCreateInfo imageViewCreateInfo;

        memset(&imageViewCreateInfo, 0, sizeof(imageViewCreateInfo));
        imageViewCreateInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        imageViewCreateInfo.image = app->swapchainImages[index];
        imageViewCreateInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        imageViewCreateInfo.format = app->swapchainFormat;
        imageViewCreateInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        imageViewCreateInfo.subresourceRange.baseMipLevel = 0;
        imageViewCreateInfo.subresourceRange.levelCount = 1;
        imageViewCreateInfo.subresourceRange.baseArrayLayer = 0;
        imageViewCreateInfo.subresourceRange.layerCount = 1;

        check_vk(vkCreateImageView(app->device, &imageViewCreateInfo, NULL, &app->swapchainImageViews[index]), "Failed to create image view");
    }
}

static void create_invader_buffer(AppState *app) {
    VkBufferCreateInfo bufferCreateInfo;
    VkMemoryRequirements memoryRequirements;
    VkMemoryAllocateInfo allocateInfo;
    VkPhysicalDeviceMemoryProperties memoryProperties;
    Invader *mappedInvaders;
    VkResult result;
    uint32_t index;

    memset(&bufferCreateInfo, 0, sizeof(bufferCreateInfo));
    bufferCreateInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferCreateInfo.size = sizeof(Invader) * INVADER_COUNT;
    bufferCreateInfo.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    bufferCreateInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    check_vk(vkCreateBuffer(app->device, &bufferCreateInfo, NULL, &app->invaderBuffer), "Failed to create invader buffer");

    vkGetBufferMemoryRequirements(app->device, app->invaderBuffer, &memoryRequirements);
    vkGetPhysicalDeviceMemoryProperties(app->physicalDevice, &memoryProperties);

    memset(&allocateInfo, 0, sizeof(allocateInfo));
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = memoryRequirements.size;
    allocateInfo.memoryTypeIndex = find_memory_type(
        &memoryProperties,
        memoryRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    check_vk(vkAllocateMemory(app->device, &allocateInfo, NULL, &app->invaderMemory), "Failed to allocate invader memory");
    check_vk(vkBindBufferMemory(app->device, app->invaderBuffer, app->invaderMemory, 0), "Failed to bind invader memory");

    result = vkMapMemory(app->device, app->invaderMemory, 0, bufferCreateInfo.size, 0, (void **)&mappedInvaders);
    check_vk(result, "Failed to map invader buffer memory");

    for (index = 0; index < INVADER_COUNT; ++index) {
        uint32_t row = index / 32u;
        uint32_t column = index % 32u;
        mappedInvaders[index].position[0] = 0.1f + 0.05f * (float)column;
        mappedInvaders[index].position[1] = 0.9f - 0.08f * (float)row;
        mappedInvaders[index].velocity[0] = 0.25f;
        mappedInvaders[index].velocity[1] = 0.0f;
        mappedInvaders[index].alive = 1u;
        mappedInvaders[index].padding = 0u;
    }

    vkUnmapMemory(app->device, app->invaderMemory);
}

static void create_descriptor_resources(AppState *app) {
    VkDescriptorSetLayoutBinding layoutBinding;
    VkDescriptorSetLayoutCreateInfo layoutCreateInfo;
    VkDescriptorPoolSize poolSize;
    VkDescriptorPoolCreateInfo poolCreateInfo;
    VkDescriptorSetAllocateInfo allocateInfo;
    VkDescriptorBufferInfo bufferInfo;
    VkWriteDescriptorSet writeDescriptorSet;

    memset(&layoutBinding, 0, sizeof(layoutBinding));
    layoutBinding.binding = 0;
    layoutBinding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    layoutBinding.descriptorCount = 1;
    layoutBinding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT;

    memset(&layoutCreateInfo, 0, sizeof(layoutCreateInfo));
    layoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutCreateInfo.bindingCount = 1;
    layoutCreateInfo.pBindings = &layoutBinding;
    check_vk(vkCreateDescriptorSetLayout(app->device, &layoutCreateInfo, NULL, &app->descriptorSetLayout), "Failed to create descriptor set layout");

    memset(&poolSize, 0, sizeof(poolSize));
    poolSize.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSize.descriptorCount = 1;

    memset(&poolCreateInfo, 0, sizeof(poolCreateInfo));
    poolCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolCreateInfo.maxSets = 1;
    poolCreateInfo.poolSizeCount = 1;
    poolCreateInfo.pPoolSizes = &poolSize;
    check_vk(vkCreateDescriptorPool(app->device, &poolCreateInfo, NULL, &app->descriptorPool), "Failed to create descriptor pool");

    memset(&allocateInfo, 0, sizeof(allocateInfo));
    allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocateInfo.descriptorPool = app->descriptorPool;
    allocateInfo.descriptorSetCount = 1;
    allocateInfo.pSetLayouts = &app->descriptorSetLayout;
    check_vk(vkAllocateDescriptorSets(app->device, &allocateInfo, &app->descriptorSet), "Failed to allocate descriptor set");

    memset(&bufferInfo, 0, sizeof(bufferInfo));
    bufferInfo.buffer = app->invaderBuffer;
    bufferInfo.offset = 0;
    bufferInfo.range = VK_WHOLE_SIZE;

    memset(&writeDescriptorSet, 0, sizeof(writeDescriptorSet));
    writeDescriptorSet.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writeDescriptorSet.dstSet = app->descriptorSet;
    writeDescriptorSet.dstBinding = 0;
    writeDescriptorSet.descriptorCount = 1;
    writeDescriptorSet.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writeDescriptorSet.pBufferInfo = &bufferInfo;
    vkUpdateDescriptorSets(app->device, 1, &writeDescriptorSet, 0, NULL);
}

static void create_render_pass(AppState *app) {
    VkAttachmentDescription colorAttachment;
    VkAttachmentReference colorAttachmentRef;
    VkSubpassDescription subpass;
    VkSubpassDependency dependency;
    VkRenderPassCreateInfo createInfo;

    memset(&colorAttachment, 0, sizeof(colorAttachment));
    colorAttachment.format = app->swapchainFormat;
    colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    memset(&colorAttachmentRef, 0, sizeof(colorAttachmentRef));
    colorAttachmentRef.attachment = 0;
    colorAttachmentRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    memset(&subpass, 0, sizeof(subpass));
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorAttachmentRef;

    memset(&dependency, 0, sizeof(dependency));
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    memset(&createInfo, 0, sizeof(createInfo));
    createInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    createInfo.attachmentCount = 1;
    createInfo.pAttachments = &colorAttachment;
    createInfo.subpassCount = 1;
    createInfo.pSubpasses = &subpass;
    createInfo.dependencyCount = 1;
    createInfo.pDependencies = &dependency;

    check_vk(vkCreateRenderPass(app->device, &createInfo, NULL, &app->renderPass), "Failed to create render pass");
}

static void create_pipelines(AppState *app) {
    VkShaderModule computeShaderModule = create_shader_module(app->device, PROJECT_COMPUTE_SHADER_PATH);
    VkShaderModule vertexShaderModule = create_shader_module(app->device, PROJECT_VERTEX_SHADER_PATH);
    VkShaderModule fragmentShaderModule = create_shader_module(app->device, PROJECT_FRAGMENT_SHADER_PATH);
    VkPushConstantRange computePushConstantRange;
    VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo;
    VkPipelineShaderStageCreateInfo computeShaderStageCreateInfo;
    VkComputePipelineCreateInfo computePipelineCreateInfo;
    VkPushConstantRange renderPushConstantRange;
    VkPipelineShaderStageCreateInfo shaderStages[2];
    VkPipelineVertexInputStateCreateInfo vertexInputInfo;
    VkPipelineInputAssemblyStateCreateInfo inputAssembly;
    VkViewport viewport;
    VkRect2D scissor;
    VkPipelineViewportStateCreateInfo viewportState;
    VkPipelineRasterizationStateCreateInfo rasterizer;
    VkPipelineMultisampleStateCreateInfo multisampling;
    VkPipelineColorBlendAttachmentState colorBlendAttachment;
    VkPipelineColorBlendStateCreateInfo colorBlending;
    VkGraphicsPipelineCreateInfo graphicsPipelineCreateInfo;

    memset(&computePushConstantRange, 0, sizeof(computePushConstantRange));
    computePushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    computePushConstantRange.offset = 0;
    computePushConstantRange.size = sizeof(SceneData);

    memset(&pipelineLayoutCreateInfo, 0, sizeof(pipelineLayoutCreateInfo));
    pipelineLayoutCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutCreateInfo.setLayoutCount = 1;
    pipelineLayoutCreateInfo.pSetLayouts = &app->descriptorSetLayout;
    pipelineLayoutCreateInfo.pushConstantRangeCount = 1;
    pipelineLayoutCreateInfo.pPushConstantRanges = &computePushConstantRange;
    check_vk(vkCreatePipelineLayout(app->device, &pipelineLayoutCreateInfo, NULL, &app->computePipelineLayout), "Failed to create compute pipeline layout");

    memset(&computeShaderStageCreateInfo, 0, sizeof(computeShaderStageCreateInfo));
    computeShaderStageCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    computeShaderStageCreateInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    computeShaderStageCreateInfo.module = computeShaderModule;
    computeShaderStageCreateInfo.pName = "main";

    memset(&computePipelineCreateInfo, 0, sizeof(computePipelineCreateInfo));
    computePipelineCreateInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    computePipelineCreateInfo.stage = computeShaderStageCreateInfo;
    computePipelineCreateInfo.layout = app->computePipelineLayout;
    check_vk(vkCreateComputePipelines(app->device, VK_NULL_HANDLE, 1, &computePipelineCreateInfo, NULL, &app->computePipeline), "Failed to create compute pipeline");

    memset(&renderPushConstantRange, 0, sizeof(renderPushConstantRange));
    renderPushConstantRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    renderPushConstantRange.offset = 0;
    renderPushConstantRange.size = sizeof(RenderData);

    memset(&pipelineLayoutCreateInfo, 0, sizeof(pipelineLayoutCreateInfo));
    pipelineLayoutCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutCreateInfo.setLayoutCount = 1;
    pipelineLayoutCreateInfo.pSetLayouts = &app->descriptorSetLayout;
    pipelineLayoutCreateInfo.pushConstantRangeCount = 1;
    pipelineLayoutCreateInfo.pPushConstantRanges = &renderPushConstantRange;
    check_vk(vkCreatePipelineLayout(app->device, &pipelineLayoutCreateInfo, NULL, &app->graphicsPipelineLayout), "Failed to create graphics pipeline layout");

    memset(shaderStages, 0, sizeof(shaderStages));
    shaderStages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shaderStages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    shaderStages[0].module = vertexShaderModule;
    shaderStages[0].pName = "main";
    shaderStages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shaderStages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    shaderStages[1].module = fragmentShaderModule;
    shaderStages[1].pName = "main";

    memset(&vertexInputInfo, 0, sizeof(vertexInputInfo));
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    memset(&inputAssembly, 0, sizeof(inputAssembly));
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;

    memset(&viewport, 0, sizeof(viewport));
    viewport.width = (float)app->swapchainExtent.width;
    viewport.height = (float)app->swapchainExtent.height;
    viewport.maxDepth = 1.0f;

    memset(&scissor, 0, sizeof(scissor));
    scissor.extent = app->swapchainExtent;

    memset(&viewportState, 0, sizeof(viewportState));
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.pViewports = &viewport;
    viewportState.scissorCount = 1;
    viewportState.pScissors = &scissor;

    memset(&rasterizer, 0, sizeof(rasterizer));
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;

    memset(&multisampling, 0, sizeof(multisampling));
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    memset(&colorBlendAttachment, 0, sizeof(colorBlendAttachment));
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    memset(&colorBlending, 0, sizeof(colorBlending));
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;

    memset(&graphicsPipelineCreateInfo, 0, sizeof(graphicsPipelineCreateInfo));
    graphicsPipelineCreateInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    graphicsPipelineCreateInfo.stageCount = 2;
    graphicsPipelineCreateInfo.pStages = shaderStages;
    graphicsPipelineCreateInfo.pVertexInputState = &vertexInputInfo;
    graphicsPipelineCreateInfo.pInputAssemblyState = &inputAssembly;
    graphicsPipelineCreateInfo.pViewportState = &viewportState;
    graphicsPipelineCreateInfo.pRasterizationState = &rasterizer;
    graphicsPipelineCreateInfo.pMultisampleState = &multisampling;
    graphicsPipelineCreateInfo.pColorBlendState = &colorBlending;
    graphicsPipelineCreateInfo.layout = app->graphicsPipelineLayout;
    graphicsPipelineCreateInfo.renderPass = app->renderPass;
    graphicsPipelineCreateInfo.subpass = 0;
    check_vk(vkCreateGraphicsPipelines(app->device, VK_NULL_HANDLE, 1, &graphicsPipelineCreateInfo, NULL, &app->graphicsPipeline), "Failed to create graphics pipeline");

    vkDestroyShaderModule(app->device, fragmentShaderModule, NULL);
    vkDestroyShaderModule(app->device, vertexShaderModule, NULL);
    vkDestroyShaderModule(app->device, computeShaderModule, NULL);
}

static void create_framebuffers(AppState *app) {
    uint32_t index;

    for (index = 0; index < app->swapchainImageCount; ++index) {
        VkImageView attachments[] = { app->swapchainImageViews[index] };
        VkFramebufferCreateInfo createInfo;

        memset(&createInfo, 0, sizeof(createInfo));
        createInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        createInfo.renderPass = app->renderPass;
        createInfo.attachmentCount = 1;
        createInfo.pAttachments = attachments;
        createInfo.width = app->swapchainExtent.width;
        createInfo.height = app->swapchainExtent.height;
        createInfo.layers = 1;

        check_vk(vkCreateFramebuffer(app->device, &createInfo, NULL, &app->swapchainFramebuffers[index]), "Failed to create framebuffer");
    }
}

static void create_command_resources(AppState *app) {
    VkCommandPoolCreateInfo poolCreateInfo;
    VkCommandBufferAllocateInfo allocateInfo;

    memset(&poolCreateInfo, 0, sizeof(poolCreateInfo));
    poolCreateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolCreateInfo.queueFamilyIndex = app->queueFamilyIndex;
    poolCreateInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    check_vk(vkCreateCommandPool(app->device, &poolCreateInfo, NULL, &app->commandPool), "Failed to create command pool");

    memset(&allocateInfo, 0, sizeof(allocateInfo));
    allocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocateInfo.commandPool = app->commandPool;
    allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocateInfo.commandBufferCount = app->swapchainImageCount;
    check_vk(vkAllocateCommandBuffers(app->device, &allocateInfo, app->commandBuffers), "Failed to allocate command buffers");
}

static void create_sync_objects(AppState *app) {
    VkSemaphoreCreateInfo semaphoreCreateInfo;
    VkFenceCreateInfo fenceCreateInfo;
    uint32_t index;

    memset(&semaphoreCreateInfo, 0, sizeof(semaphoreCreateInfo));
    semaphoreCreateInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    memset(&fenceCreateInfo, 0, sizeof(fenceCreateInfo));
    fenceCreateInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceCreateInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (index = 0; index < MAX_FRAMES_IN_FLIGHT; ++index) {
        check_vk(vkCreateSemaphore(app->device, &semaphoreCreateInfo, NULL, &app->imageAvailableSemaphores[index]), "Failed to create image-available semaphore");
        check_vk(vkCreateSemaphore(app->device, &semaphoreCreateInfo, NULL, &app->renderFinishedSemaphores[index]), "Failed to create render-finished semaphore");
        check_vk(vkCreateFence(app->device, &fenceCreateInfo, NULL, &app->inFlightFences[index]), "Failed to create in-flight fence");
    }

    for (index = 0; index < app->swapchainImageCount; ++index) {
        app->imagesInFlight[index] = VK_NULL_HANDLE;
    }
}

static void record_command_buffer(AppState *app, uint32_t imageIndex, float deltaTime) {
    VkCommandBuffer commandBuffer = app->commandBuffers[imageIndex];
    VkCommandBufferBeginInfo beginInfo;
    SceneData sceneData;
    VkBufferMemoryBarrier bufferBarrier;
    VkClearValue clearValue;
    VkRenderPassBeginInfo renderPassInfo;
    RenderData renderData;

    memset(&beginInfo, 0, sizeof(beginInfo));
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    check_vk(vkBeginCommandBuffer(commandBuffer, &beginInfo), "Failed to begin command buffer");

    sceneData.deltaTime = deltaTime;
    sceneData.screenWidth = 1.8f;
    sceneData.invaderCount = INVADER_COUNT;

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, app->computePipeline);
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, app->computePipelineLayout, 0, 1, &app->descriptorSet, 0, NULL);
    vkCmdPushConstants(commandBuffer, app->computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(sceneData), &sceneData);
    vkCmdDispatch(commandBuffer, (INVADER_COUNT + WORKGROUP_SIZE - 1u) / WORKGROUP_SIZE, 1, 1);

    memset(&bufferBarrier, 0, sizeof(bufferBarrier));
    bufferBarrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    bufferBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    bufferBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    bufferBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bufferBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bufferBarrier.buffer = app->invaderBuffer;
    bufferBarrier.offset = 0;
    bufferBarrier.size = VK_WHOLE_SIZE;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
        0,
        0,
        NULL,
        1,
        &bufferBarrier,
        0,
        NULL
    );

    memset(&clearValue, 0, sizeof(clearValue));
    clearValue.color.float32[0] = 0.04f;
    clearValue.color.float32[1] = 0.05f;
    clearValue.color.float32[2] = 0.09f;
    clearValue.color.float32[3] = 1.0f;

    memset(&renderPassInfo, 0, sizeof(renderPassInfo));
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = app->renderPass;
    renderPassInfo.framebuffer = app->swapchainFramebuffers[imageIndex];
    renderPassInfo.renderArea.extent = app->swapchainExtent;
    renderPassInfo.clearValueCount = 1;
    renderPassInfo.pClearValues = &clearValue;

    vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, app->graphicsPipeline);
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, app->graphicsPipelineLayout, 0, 1, &app->descriptorSet, 0, NULL);

    renderData.screenWidth = 1.8f;
    renderData.screenHeight = 1.0f;
    renderData.pointSize = 12.0f;
    renderData.invaderCount = INVADER_COUNT;

    vkCmdPushConstants(commandBuffer, app->graphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(renderData), &renderData);
    vkCmdDraw(commandBuffer, INVADER_COUNT, 1, 0, 0);
    vkCmdEndRenderPass(commandBuffer);

    check_vk(vkEndCommandBuffer(commandBuffer), "Failed to end command buffer");
}

static void draw_frame(AppState *app, float deltaTime) {
    VkResult result;
    uint32_t imageIndex = 0;
    VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
    VkSubmitInfo submitInfo;
    VkPresentInfoKHR presentInfo;

    check_vk(vkWaitForFences(app->device, 1, &app->inFlightFences[app->currentFrame], VK_TRUE, UINT64_MAX), "Failed to wait for frame fence");

    result = vkAcquireNextImageKHR(
        app->device,
        app->swapchain,
        UINT64_MAX,
        app->imageAvailableSemaphores[app->currentFrame],
        VK_NULL_HANDLE,
        &imageIndex
    );
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        fail("Failed to acquire swapchain image", result);
    }

    if (app->imagesInFlight[imageIndex] != VK_NULL_HANDLE) {
        check_vk(vkWaitForFences(app->device, 1, &app->imagesInFlight[imageIndex], VK_TRUE, UINT64_MAX), "Failed waiting for image fence");
    }
    app->imagesInFlight[imageIndex] = app->inFlightFences[app->currentFrame];

    check_vk(vkResetFences(app->device, 1, &app->inFlightFences[app->currentFrame]), "Failed to reset frame fence");
    check_vk(vkResetCommandBuffer(app->commandBuffers[imageIndex], 0), "Failed to reset command buffer");
    record_command_buffer(app, imageIndex, deltaTime);

    memset(&submitInfo, 0, sizeof(submitInfo));
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &app->imageAvailableSemaphores[app->currentFrame];
    submitInfo.pWaitDstStageMask = waitStages;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &app->commandBuffers[imageIndex];
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &app->renderFinishedSemaphores[app->currentFrame];

    check_vk(vkQueueSubmit(app->queue, 1, &submitInfo, app->inFlightFences[app->currentFrame]), "Failed to submit frame");

    memset(&presentInfo, 0, sizeof(presentInfo));
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &app->renderFinishedSemaphores[app->currentFrame];
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &app->swapchain;
    presentInfo.pImageIndices = &imageIndex;

    result = vkQueuePresentKHR(app->queue, &presentInfo);
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        fail("Failed to present frame", result);
    }

    app->currentFrame = (app->currentFrame + 1u) % MAX_FRAMES_IN_FLIGHT;
}

static void run_main_loop(AppState *app) {
    double previousTime = glfwGetTime();
    uint32_t renderedFrames = 0;

    while (glfwWindowShouldClose(app->window) == GLFW_FALSE) {
        double currentTime;
        float deltaTime;

        if (app->maxFrames > 0u && renderedFrames >= app->maxFrames) {
            break;
        }

        glfwPollEvents();
        currentTime = glfwGetTime();
        deltaTime = (float)(currentTime - previousTime);
        previousTime = currentTime;
        if (deltaTime <= 0.0f) {
            deltaTime = 0.016f;
        }

        draw_frame(app, deltaTime);
        renderedFrames += 1u;
    }

    check_vk(vkDeviceWaitIdle(app->device), "Failed to wait for device idle at shutdown");
    if (app->maxFrames > 0u) {
        printf("Rendered %u frames.\n", renderedFrames);
    }
}

static void cleanup(AppState *app) {
    uint32_t index;

    if (app->device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(app->device);
    }

    for (index = 0; index < MAX_FRAMES_IN_FLIGHT; ++index) {
        if (app->inFlightFences[index] != VK_NULL_HANDLE) {
            vkDestroyFence(app->device, app->inFlightFences[index], NULL);
        }
        if (app->renderFinishedSemaphores[index] != VK_NULL_HANDLE) {
            vkDestroySemaphore(app->device, app->renderFinishedSemaphores[index], NULL);
        }
        if (app->imageAvailableSemaphores[index] != VK_NULL_HANDLE) {
            vkDestroySemaphore(app->device, app->imageAvailableSemaphores[index], NULL);
        }
    }

    if (app->commandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(app->device, app->commandPool, NULL);
    }
    if (app->graphicsPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(app->device, app->graphicsPipeline, NULL);
    }
    if (app->graphicsPipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(app->device, app->graphicsPipelineLayout, NULL);
    }
    if (app->renderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(app->device, app->renderPass, NULL);
    }
    if (app->computePipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(app->device, app->computePipeline, NULL);
    }
    if (app->computePipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(app->device, app->computePipelineLayout, NULL);
    }
    if (app->descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(app->device, app->descriptorPool, NULL);
    }
    if (app->descriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(app->device, app->descriptorSetLayout, NULL);
    }
    if (app->invaderBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(app->device, app->invaderBuffer, NULL);
    }
    if (app->invaderMemory != VK_NULL_HANDLE) {
        vkFreeMemory(app->device, app->invaderMemory, NULL);
    }

    for (index = 0; index < app->swapchainImageCount; ++index) {
        if (app->swapchainFramebuffers[index] != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(app->device, app->swapchainFramebuffers[index], NULL);
        }
        if (app->swapchainImageViews[index] != VK_NULL_HANDLE) {
            vkDestroyImageView(app->device, app->swapchainImageViews[index], NULL);
        }
    }

    if (app->swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(app->device, app->swapchain, NULL);
    }
    if (app->device != VK_NULL_HANDLE) {
        vkDestroyDevice(app->device, NULL);
    }
    if (app->surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(app->instance, app->surface, NULL);
    }
    if (app->instance != VK_NULL_HANDLE) {
        vkDestroyInstance(app->instance, NULL);
    }
    if (app->window != NULL) {
        glfwDestroyWindow(app->window);
    }
    glfwTerminate();
}

static void parse_args(AppState *app, int argc, char **argv) {
    int index;

    for (index = 1; index < argc; ++index) {
        if (strcmp(argv[index], "--frames") == 0) {
            if (index + 1 >= argc) {
                fail_message("Expected a number after --frames.");
            }
            app->maxFrames = (uint32_t)strtoul(argv[index + 1], NULL, 10);
            index += 1;
            continue;
        }

        fprintf(stderr, "Unknown argument: %s\n", argv[index]);
        exit(EXIT_FAILURE);
    }
}

int main(int argc, char **argv) {
    AppState app;

    memset(&app, 0, sizeof(app));
    parse_args(&app, argc, argv);

    init_window(&app);
    create_instance(&app);
    create_surface(&app);
    pick_physical_device(&app);
    create_device(&app);
    create_swapchain(&app);
    create_invader_buffer(&app);
    create_descriptor_resources(&app);
    create_render_pass(&app);
    create_pipelines(&app);
    create_framebuffers(&app);
    create_command_resources(&app);
    create_sync_objects(&app);
    run_main_loop(&app);
    cleanup(&app);

    return EXIT_SUCCESS;
}
