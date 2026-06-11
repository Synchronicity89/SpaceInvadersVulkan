#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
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

#define WINDOW_WIDTH 1600
#define WINDOW_HEIGHT 900
#define WORLD_WIDTH 1.8f
#define WORLD_HEIGHT 1.35f
#define PLAYER_HIT_POINTS 5u
#define PLAYER_START_Y 0.14f
#define PLAYER_DAMAGE_FLASH_SECONDS 1.0f
#define DAMAGE_TITLE_FLASH_SECONDS 0.65f
#define INITIAL_ENEMY_SHOT_COOLDOWN 0.95f
#define INVADER_START_X 0.24f
#define INVADER_START_Y 1.12f
#define INVADER_COLUMN_SPACING 0.11f
#define INVADER_ROW_SPACING 0.11f
#define INVADER_DROP_DISTANCE_FACTOR 0.90f
#define INVADER_ROWS 5u
#define INVADER_COLUMNS 12u
#define INVADER_COUNT (INVADER_ROWS * INVADER_COLUMNS)
#define BULLET_COUNT 64u
#define WORKGROUP_SIZE 64u
#define MAX_SWAPCHAIN_IMAGES 8u
#define MAX_FRAMES_IN_FLIGHT 2u
#define SPRITE_WIDTH 16u
#define SPRITE_HEIGHT 16u
#define SPRITE_COUNT 3u
#define SPRITE_ATLAS_WIDTH (SPRITE_WIDTH * SPRITE_COUNT)
#define SPRITE_ATLAS_HEIGHT SPRITE_HEIGHT

enum EntityKind {
    ENTITY_INVADER = 0u,
    ENTITY_BULLET = 1u,
    ENTITY_PLAYER = 2u,
    ENTITY_OVERLAY = 3u
};

enum ComputePhase {
    PHASE_PLAYER = 0u,
    PHASE_BULLETS = 1u,
    PHASE_COLLISIONS = 2u,
    PHASE_INVADERS = 3u
};

enum AppScreenMode {
    APP_SCREEN_TITLE = 0u,
    APP_SCREEN_PLAYING = 1u,
    APP_SCREEN_GAME_OVER = 2u
};

enum OverlayMode {
    OVERLAY_NONE = 0u,
    OVERLAY_TITLE = 1u,
    OVERLAY_GAME_OVER = 2u
};

/* Shared with std430 shader storage buffers; keep member offsets in sync with GLSL. */
typedef struct Entity {
    float position[2];
    float velocity[2];
    float size[2];
    float aux[2];
    uint32_t active;
    uint32_t spriteIndex;
    uint32_t padding[2];
} Entity;

typedef struct PlayerState {
    Entity entity;
    float cooldown;
    float hitTimer;
    float padding[2];
} PlayerState;

typedef struct GameState {
    uint32_t score;
    uint32_t lives;
    uint32_t maxLives;
    uint32_t gameOver;
    uint32_t frameCounter;
    float enemyShotCooldown;
    float gameOverTimer;
    float damageFlashTimer;
} GameState;

/* Push constants are padded to 16-byte multiples to keep the host/shader layout explicit. */
typedef struct ComputePushConstants {
    float deltaTime;
    float inputAxis;
    float screenWidth;
    float screenHeight;
    float playerSpeed;
    float bulletSpeed;
    uint32_t invaderCount;
    uint32_t bulletCount;
    uint32_t firePressed;
    uint32_t phase;
    uint32_t padding[2];
} ComputePushConstants;

typedef struct RenderPushConstants {
    float screenWidth;
    float screenHeight;
    uint32_t entityKind;
    uint32_t entityCount;
    uint32_t overlayMode;
    uint32_t reserved[3];
} RenderPushConstants;

_Static_assert(sizeof(Entity) == 48u, "Entity layout must remain 48 bytes.");
_Static_assert(sizeof(PlayerState) == 64u, "PlayerState layout must remain 64 bytes.");
_Static_assert(sizeof(GameState) == 32u, "GameState layout must remain 32 bytes.");
_Static_assert(sizeof(ComputePushConstants) == 48u, "ComputePushConstants must be 16-byte aligned in size.");
_Static_assert(sizeof(RenderPushConstants) == 32u, "RenderPushConstants must be 16-byte aligned in size.");
_Static_assert(offsetof(Entity, active) == 32u, "Entity.active offset must match shader layout.");
_Static_assert(offsetof(PlayerState, cooldown) == 48u, "PlayerState.cooldown offset must match shader layout.");
_Static_assert(offsetof(GameState, enemyShotCooldown) == 20u, "GameState.enemyShotCooldown offset must match shader layout.");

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

    VkCommandPool commandPool;
    VkCommandBuffer commandBuffers[MAX_SWAPCHAIN_IMAGES];

    VkBuffer invaderBuffer;
    VkDeviceMemory invaderMemory;
    VkBuffer bulletBuffer;
    VkDeviceMemory bulletMemory;
    VkBuffer playerBuffer;
    VkDeviceMemory playerMemory;
    VkBuffer gameStateBuffer;
    VkDeviceMemory gameStateMemory;
    GameState *mappedGameState;

    VkImage spriteAtlasImage;
    VkDeviceMemory spriteAtlasMemory;
    VkImageView spriteAtlasImageView;
    VkSampler spriteAtlasSampler;

    VkDescriptorSetLayout descriptorSetLayout;
    VkDescriptorPool descriptorPool;
    VkDescriptorSet descriptorSet;

    VkPipelineLayout computePipelineLayout;
    VkPipeline computePipeline;
    VkRenderPass renderPass;
    VkPipelineLayout graphicsPipelineLayout;
    VkPipeline graphicsPipeline;

    VkSemaphore imageAvailableSemaphores[MAX_FRAMES_IN_FLIGHT];
    VkSemaphore renderFinishedSemaphores[MAX_FRAMES_IN_FLIGHT];
    VkFence inFlightFences[MAX_FRAMES_IN_FLIGHT];
    VkFence imagesInFlight[MAX_SWAPCHAIN_IMAGES];
    uint32_t currentFrame;
    uint32_t screenMode;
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
    if (app->maxFrames > 0u) {
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    }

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
    appInfo.applicationVersion = VK_MAKE_API_VERSION(0, 0, 3, 0);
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

static void create_command_pool(AppState *app) {
    VkCommandPoolCreateInfo poolCreateInfo;

    memset(&poolCreateInfo, 0, sizeof(poolCreateInfo));
    poolCreateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolCreateInfo.queueFamilyIndex = app->queueFamilyIndex;
    poolCreateInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    check_vk(vkCreateCommandPool(app->device, &poolCreateInfo, NULL, &app->commandPool), "Failed to create command pool");
}

static VkCommandBuffer begin_single_time_commands(AppState *app) {
    VkCommandBufferAllocateInfo allocateInfo;
    VkCommandBufferBeginInfo beginInfo;
    VkCommandBuffer commandBuffer;

    memset(&allocateInfo, 0, sizeof(allocateInfo));
    allocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocateInfo.commandPool = app->commandPool;
    allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocateInfo.commandBufferCount = 1;
    check_vk(vkAllocateCommandBuffers(app->device, &allocateInfo, &commandBuffer), "Failed to allocate transient command buffer");

    memset(&beginInfo, 0, sizeof(beginInfo));
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check_vk(vkBeginCommandBuffer(commandBuffer, &beginInfo), "Failed to begin transient command buffer");

    return commandBuffer;
}

static void end_single_time_commands(AppState *app, VkCommandBuffer commandBuffer) {
    VkSubmitInfo submitInfo;

    check_vk(vkEndCommandBuffer(commandBuffer), "Failed to end transient command buffer");

    memset(&submitInfo, 0, sizeof(submitInfo));
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    check_vk(vkQueueSubmit(app->queue, 1, &submitInfo, VK_NULL_HANDLE), "Failed to submit transient command buffer");
    check_vk(vkQueueWaitIdle(app->queue), "Failed waiting for transient command buffer");
    vkFreeCommandBuffers(app->device, app->commandPool, 1, &commandBuffer);
}

static void create_buffer(AppState *app, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer *bufferOut, VkDeviceMemory *memoryOut) {
    VkBufferCreateInfo bufferCreateInfo;
    VkMemoryRequirements memoryRequirements;
    VkMemoryAllocateInfo allocateInfo;
    VkPhysicalDeviceMemoryProperties memoryProperties;

    memset(&bufferCreateInfo, 0, sizeof(bufferCreateInfo));
    bufferCreateInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferCreateInfo.size = size;
    bufferCreateInfo.usage = usage;
    bufferCreateInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    check_vk(vkCreateBuffer(app->device, &bufferCreateInfo, NULL, bufferOut), "Failed to create buffer");

    vkGetBufferMemoryRequirements(app->device, *bufferOut, &memoryRequirements);
    vkGetPhysicalDeviceMemoryProperties(app->physicalDevice, &memoryProperties);

    memset(&allocateInfo, 0, sizeof(allocateInfo));
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = memoryRequirements.size;
    allocateInfo.memoryTypeIndex = find_memory_type(&memoryProperties, memoryRequirements.memoryTypeBits, properties);
    check_vk(vkAllocateMemory(app->device, &allocateInfo, NULL, memoryOut), "Failed to allocate buffer memory");
    check_vk(vkBindBufferMemory(app->device, *bufferOut, *memoryOut, 0), "Failed to bind buffer memory");
}

static void copy_buffer(AppState *app, VkBuffer sourceBuffer, VkBuffer destinationBuffer, VkDeviceSize size) {
    VkCommandBuffer commandBuffer = begin_single_time_commands(app);
    VkBufferCopy copyRegion;

    memset(&copyRegion, 0, sizeof(copyRegion));
    copyRegion.size = size;
    vkCmdCopyBuffer(commandBuffer, sourceBuffer, destinationBuffer, 1, &copyRegion);
    end_single_time_commands(app, commandBuffer);
}

static void create_device_local_buffer_from_data(AppState *app, const void *data, VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer *bufferOut, VkDeviceMemory *memoryOut) {
    VkBuffer stagingBuffer;
    VkDeviceMemory stagingMemory;
    void *mappedData = NULL;

    create_buffer(
        app,
        size,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &stagingBuffer,
        &stagingMemory
    );

    check_vk(vkMapMemory(app->device, stagingMemory, 0, size, 0, &mappedData), "Failed to map staging buffer");
    memcpy(mappedData, data, (size_t)size);
    vkUnmapMemory(app->device, stagingMemory);

    create_buffer(
        app,
        size,
        usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        bufferOut,
        memoryOut
    );

    copy_buffer(app, stagingBuffer, *bufferOut, size);

    vkDestroyBuffer(app->device, stagingBuffer, NULL);
    vkFreeMemory(app->device, stagingMemory, NULL);
}

static void upload_device_local_buffer_data(AppState *app, VkBuffer destinationBuffer, const void *data, VkDeviceSize size) {
    VkBuffer stagingBuffer;
    VkDeviceMemory stagingMemory;
    void *mappedData = NULL;

    create_buffer(
        app,
        size,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &stagingBuffer,
        &stagingMemory
    );

    check_vk(vkMapMemory(app->device, stagingMemory, 0, size, 0, &mappedData), "Failed to map staging buffer");
    memcpy(mappedData, data, (size_t)size);
    vkUnmapMemory(app->device, stagingMemory);

    copy_buffer(app, stagingBuffer, destinationBuffer, size);

    vkDestroyBuffer(app->device, stagingBuffer, NULL);
    vkFreeMemory(app->device, stagingMemory, NULL);
}

static void create_host_visible_buffer_from_data(AppState *app, const void *data, VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer *bufferOut, VkDeviceMemory *memoryOut, void **mappedDataOut) {
    create_buffer(
        app,
        size,
        usage,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        bufferOut,
        memoryOut
    );

    check_vk(vkMapMemory(app->device, *memoryOut, 0, size, 0, mappedDataOut), "Failed to map host-visible buffer");
    memcpy(*mappedDataOut, data, (size_t)size);
}

static void create_image(AppState *app, uint32_t width, uint32_t height, VkFormat format, VkImageUsageFlags usage, VkImage *imageOut, VkDeviceMemory *memoryOut) {
    VkImageCreateInfo imageCreateInfo;
    VkMemoryRequirements memoryRequirements;
    VkMemoryAllocateInfo allocateInfo;
    VkPhysicalDeviceMemoryProperties memoryProperties;

    memset(&imageCreateInfo, 0, sizeof(imageCreateInfo));
    imageCreateInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageCreateInfo.imageType = VK_IMAGE_TYPE_2D;
    imageCreateInfo.extent.width = width;
    imageCreateInfo.extent.height = height;
    imageCreateInfo.extent.depth = 1;
    imageCreateInfo.mipLevels = 1;
    imageCreateInfo.arrayLayers = 1;
    imageCreateInfo.format = format;
    imageCreateInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageCreateInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageCreateInfo.usage = usage;
    imageCreateInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageCreateInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    check_vk(vkCreateImage(app->device, &imageCreateInfo, NULL, imageOut), "Failed to create image");

    vkGetImageMemoryRequirements(app->device, *imageOut, &memoryRequirements);
    vkGetPhysicalDeviceMemoryProperties(app->physicalDevice, &memoryProperties);

    memset(&allocateInfo, 0, sizeof(allocateInfo));
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = memoryRequirements.size;
    allocateInfo.memoryTypeIndex = find_memory_type(&memoryProperties, memoryRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    check_vk(vkAllocateMemory(app->device, &allocateInfo, NULL, memoryOut), "Failed to allocate image memory");
    check_vk(vkBindImageMemory(app->device, *imageOut, *memoryOut, 0), "Failed to bind image memory");
}

static void transition_image_layout(AppState *app, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout) {
    VkCommandBuffer commandBuffer = begin_single_time_commands(app);
    VkImageMemoryBarrier barrier;
    VkPipelineStageFlags sourceStage;
    VkPipelineStageFlags destinationStage;

    memset(&barrier, 0, sizeof(barrier));
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else {
        fail_message("Unsupported image layout transition.");
        return;
    }

    vkCmdPipelineBarrier(
        commandBuffer,
        sourceStage,
        destinationStage,
        0,
        0,
        NULL,
        0,
        NULL,
        1,
        &barrier
    );
    end_single_time_commands(app, commandBuffer);
}

static void copy_buffer_to_image(AppState *app, VkBuffer buffer, VkImage image, uint32_t width, uint32_t height) {
    VkCommandBuffer commandBuffer = begin_single_time_commands(app);
    VkBufferImageCopy copyRegion;

    memset(&copyRegion, 0, sizeof(copyRegion));
    copyRegion.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copyRegion.imageSubresource.layerCount = 1;
    copyRegion.imageExtent.width = width;
    copyRegion.imageExtent.height = height;
    copyRegion.imageExtent.depth = 1;

    vkCmdCopyBufferToImage(commandBuffer, buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copyRegion);
    end_single_time_commands(app, commandBuffer);
}

static void paint_sprite(uint8_t *atlasPixels, uint32_t originX, const char *const rows[SPRITE_HEIGHT], const uint8_t color[4]) {
    uint32_t y;

    for (y = 0; y < SPRITE_HEIGHT; ++y) {
        uint32_t x;
        for (x = 0; x < SPRITE_WIDTH; ++x) {
            uint32_t atlasIndex;
            if (rows[y][x] == '.') {
                continue;
            }

            atlasIndex = ((y * SPRITE_ATLAS_WIDTH) + originX + x) * 4u;
            atlasPixels[atlasIndex + 0u] = color[0];
            atlasPixels[atlasIndex + 1u] = color[1];
            atlasPixels[atlasIndex + 2u] = color[2];
            atlasPixels[atlasIndex + 3u] = color[3];
        }
    }
}

static void create_sprite_atlas(AppState *app) {
    static const char *const invaderRows[SPRITE_HEIGHT] = {
        "................",
        "....##....##....",
        ".....######.....",
        "...##########...",
        "..############..",
        "..##.######.##..",
        "..############..",
        "....##.##.##....",
        "...##..##..##...",
        "..##........##..",
        "..##........##..",
        "................",
        "................",
        "................",
        "................",
        "................"
    };
    static const char *const bulletRows[SPRITE_HEIGHT] = {
        "................",
        ".......##.......",
        "......####......",
        "......####......",
        "......####......",
        "......####......",
        "......####......",
        "......####......",
        "......####......",
        "......####......",
        "......####......",
        ".......##.......",
        "................",
        "................",
        "................",
        "................"
    };
    static const char *const playerRows[SPRITE_HEIGHT] = {
        "................",
        "................",
        ".......##.......",
        "......####......",
        "......####......",
        ".....######.....",
        "....########....",
        "...##########...",
        "..############..",
        "################",
        "################",
        "..###......###..",
        "..##........##..",
        "................",
        "................",
        "................"
    };
    static const uint8_t invaderColor[4] = { 120u, 255u, 120u, 255u };
    static const uint8_t bulletColor[4] = { 255u, 232u, 96u, 255u };
    static const uint8_t playerColor[4] = { 96u, 208u, 255u, 255u };
    uint8_t *atlasPixels;
    VkDeviceSize atlasSize = (VkDeviceSize)(SPRITE_ATLAS_WIDTH * SPRITE_ATLAS_HEIGHT * 4u);
    VkBuffer stagingBuffer;
    VkDeviceMemory stagingMemory;
    void *mappedData = NULL;
    VkImageViewCreateInfo imageViewCreateInfo;
    VkSamplerCreateInfo samplerCreateInfo;

    atlasPixels = (uint8_t *)calloc((size_t)atlasSize, 1u);
    if (atlasPixels == NULL) {
        fail_message("Failed to allocate sprite atlas pixels.");
    }

    paint_sprite(atlasPixels, 0u, invaderRows, invaderColor);
    paint_sprite(atlasPixels, SPRITE_WIDTH, bulletRows, bulletColor);
    paint_sprite(atlasPixels, SPRITE_WIDTH * 2u, playerRows, playerColor);

    create_buffer(
        app,
        atlasSize,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &stagingBuffer,
        &stagingMemory
    );

    check_vk(vkMapMemory(app->device, stagingMemory, 0, atlasSize, 0, &mappedData), "Failed to map sprite atlas staging buffer");
    memcpy(mappedData, atlasPixels, (size_t)atlasSize);
    vkUnmapMemory(app->device, stagingMemory);
    free(atlasPixels);

    create_image(
        app,
        SPRITE_ATLAS_WIDTH,
        SPRITE_ATLAS_HEIGHT,
        VK_FORMAT_R8G8B8A8_UNORM,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        &app->spriteAtlasImage,
        &app->spriteAtlasMemory
    );
    transition_image_layout(app, app->spriteAtlasImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    copy_buffer_to_image(app, stagingBuffer, app->spriteAtlasImage, SPRITE_ATLAS_WIDTH, SPRITE_ATLAS_HEIGHT);
    transition_image_layout(app, app->spriteAtlasImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vkDestroyBuffer(app->device, stagingBuffer, NULL);
    vkFreeMemory(app->device, stagingMemory, NULL);

    memset(&imageViewCreateInfo, 0, sizeof(imageViewCreateInfo));
    imageViewCreateInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    imageViewCreateInfo.image = app->spriteAtlasImage;
    imageViewCreateInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    imageViewCreateInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    imageViewCreateInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    imageViewCreateInfo.subresourceRange.levelCount = 1;
    imageViewCreateInfo.subresourceRange.layerCount = 1;
    check_vk(vkCreateImageView(app->device, &imageViewCreateInfo, NULL, &app->spriteAtlasImageView), "Failed to create sprite atlas image view");

    memset(&samplerCreateInfo, 0, sizeof(samplerCreateInfo));
    samplerCreateInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerCreateInfo.magFilter = VK_FILTER_NEAREST;
    samplerCreateInfo.minFilter = VK_FILTER_NEAREST;
    samplerCreateInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerCreateInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerCreateInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerCreateInfo.maxAnisotropy = 1.0f;
    samplerCreateInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerCreateInfo.unnormalizedCoordinates = VK_FALSE;
    samplerCreateInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    check_vk(vkCreateSampler(app->device, &samplerCreateInfo, NULL, &app->spriteAtlasSampler), "Failed to create sprite atlas sampler");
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
        free(formats);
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
        free(presentModes);
        free(formats);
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
        imageViewCreateInfo.subresourceRange.levelCount = 1;
        imageViewCreateInfo.subresourceRange.layerCount = 1;
        check_vk(vkCreateImageView(app->device, &imageViewCreateInfo, NULL, &app->swapchainImageViews[index]), "Failed to create image view");
    }
}

static void initialize_game_state(Entity *invaders, Entity *bullets, PlayerState *playerState, GameState *gameState) {
    uint32_t row;
    uint32_t column;

    memset(invaders, 0, sizeof(Entity) * INVADER_COUNT);
    memset(bullets, 0, sizeof(Entity) * BULLET_COUNT);
    memset(playerState, 0, sizeof(PlayerState));
    memset(gameState, 0, sizeof(GameState));

    for (row = 0; row < INVADER_ROWS; ++row) {
        for (column = 0; column < INVADER_COLUMNS; ++column) {
            uint32_t index = row * INVADER_COLUMNS + column;
            invaders[index].position[0] = INVADER_START_X + INVADER_COLUMN_SPACING * (float)column;
            invaders[index].position[1] = INVADER_START_Y - INVADER_ROW_SPACING * (float)row;
            invaders[index].velocity[0] = 0.18f + 0.01f * (float)row;
            invaders[index].velocity[1] = 0.0f;
            invaders[index].size[0] = 0.085f;
            invaders[index].size[1] = 0.060f;
            invaders[index].active = 1u;
            invaders[index].spriteIndex = ENTITY_INVADER;
        }
    }

    for (column = 0; column < BULLET_COUNT; ++column) {
        bullets[column].size[0] = 0.020f;
        bullets[column].size[1] = 0.055f;
        bullets[column].spriteIndex = ENTITY_BULLET;
        bullets[column].active = 0u;
        bullets[column].aux[0] = 0.0f;
    }

    playerState->entity.position[0] = WORLD_WIDTH * 0.5f;
    playerState->entity.position[1] = PLAYER_START_Y;
    playerState->entity.size[0] = 0.12f;
    playerState->entity.size[1] = 0.075f;
    playerState->entity.active = 1u;
    playerState->entity.spriteIndex = ENTITY_PLAYER;
    playerState->cooldown = 0.0f;
    playerState->hitTimer = 0.0f;

    gameState->score = 0u;
    gameState->lives = PLAYER_HIT_POINTS;
    gameState->maxLives = PLAYER_HIT_POINTS;
    gameState->gameOver = 0u;
    gameState->frameCounter = 0u;
    gameState->enemyShotCooldown = INITIAL_ENEMY_SHOT_COOLDOWN;
    gameState->gameOverTimer = 0.0f;
    gameState->damageFlashTimer = 0.0f;
}

static void create_game_buffers(AppState *app) {
    Entity invaders[INVADER_COUNT];
    Entity bullets[BULLET_COUNT];
    PlayerState playerState;
    GameState gameState;

    initialize_game_state(invaders, bullets, &playerState, &gameState);

    create_device_local_buffer_from_data(app, invaders, sizeof(invaders), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &app->invaderBuffer, &app->invaderMemory);
    create_device_local_buffer_from_data(app, bullets, sizeof(bullets), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &app->bulletBuffer, &app->bulletMemory);
    create_device_local_buffer_from_data(app, &playerState, sizeof(playerState), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &app->playerBuffer, &app->playerMemory);
    create_host_visible_buffer_from_data(app, &gameState, sizeof(gameState), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &app->gameStateBuffer, &app->gameStateMemory, (void **)&app->mappedGameState);
}

static void reset_gameplay(AppState *app) {
    Entity invaders[INVADER_COUNT];
    Entity bullets[BULLET_COUNT];
    PlayerState playerState;
    GameState gameState;

    initialize_game_state(invaders, bullets, &playerState, &gameState);

    check_vk(vkDeviceWaitIdle(app->device), "Failed to idle device before resetting gameplay");
    upload_device_local_buffer_data(app, app->invaderBuffer, invaders, sizeof(invaders));
    upload_device_local_buffer_data(app, app->bulletBuffer, bullets, sizeof(bullets));
    upload_device_local_buffer_data(app, app->playerBuffer, &playerState, sizeof(playerState));
    memcpy(app->mappedGameState, &gameState, sizeof(gameState));
}

static uint32_t current_overlay_mode(const AppState *app) {
    if (app->screenMode == APP_SCREEN_TITLE) {
        return OVERLAY_TITLE;
    }

    if (app->screenMode == APP_SCREEN_GAME_OVER) {
        return OVERLAY_GAME_OVER;
    }

    return OVERLAY_NONE;
}

static void create_descriptor_resources(AppState *app) {
    VkDescriptorSetLayoutBinding bindings[5];
    VkDescriptorSetLayoutCreateInfo layoutCreateInfo;
    VkDescriptorPoolSize poolSizes[2];
    VkDescriptorPoolCreateInfo poolCreateInfo;
    VkDescriptorSetAllocateInfo allocateInfo;
    VkDescriptorBufferInfo bufferInfos[4];
    VkDescriptorImageInfo imageInfo;
    VkWriteDescriptorSet writeDescriptorSets[5];

    memset(bindings, 0, sizeof(bindings));
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT;
    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT;
    bindings[3].binding = 3;
    bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[3].descriptorCount = 1;
    bindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[4].binding = 4;
    bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[4].descriptorCount = 1;
    bindings[4].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    memset(&layoutCreateInfo, 0, sizeof(layoutCreateInfo));
    layoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutCreateInfo.bindingCount = 5;
    layoutCreateInfo.pBindings = bindings;
    check_vk(vkCreateDescriptorSetLayout(app->device, &layoutCreateInfo, NULL, &app->descriptorSetLayout), "Failed to create descriptor set layout");

    memset(poolSizes, 0, sizeof(poolSizes));
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSizes[0].descriptorCount = 4;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[1].descriptorCount = 1;

    memset(&poolCreateInfo, 0, sizeof(poolCreateInfo));
    poolCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolCreateInfo.poolSizeCount = 2;
    poolCreateInfo.pPoolSizes = poolSizes;
    poolCreateInfo.maxSets = 1;
    check_vk(vkCreateDescriptorPool(app->device, &poolCreateInfo, NULL, &app->descriptorPool), "Failed to create descriptor pool");

    memset(&allocateInfo, 0, sizeof(allocateInfo));
    allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocateInfo.descriptorPool = app->descriptorPool;
    allocateInfo.descriptorSetCount = 1;
    allocateInfo.pSetLayouts = &app->descriptorSetLayout;
    check_vk(vkAllocateDescriptorSets(app->device, &allocateInfo, &app->descriptorSet), "Failed to allocate descriptor set");

    memset(bufferInfos, 0, sizeof(bufferInfos));
    bufferInfos[0].buffer = app->invaderBuffer;
    bufferInfos[0].range = VK_WHOLE_SIZE;
    bufferInfos[1].buffer = app->bulletBuffer;
    bufferInfos[1].range = VK_WHOLE_SIZE;
    bufferInfos[2].buffer = app->playerBuffer;
    bufferInfos[2].range = VK_WHOLE_SIZE;
    bufferInfos[3].buffer = app->gameStateBuffer;
    bufferInfos[3].range = VK_WHOLE_SIZE;

    memset(&imageInfo, 0, sizeof(imageInfo));
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imageInfo.imageView = app->spriteAtlasImageView;
    imageInfo.sampler = app->spriteAtlasSampler;

    memset(writeDescriptorSets, 0, sizeof(writeDescriptorSets));
    writeDescriptorSets[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writeDescriptorSets[0].dstSet = app->descriptorSet;
    writeDescriptorSets[0].dstBinding = 0;
    writeDescriptorSets[0].descriptorCount = 1;
    writeDescriptorSets[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writeDescriptorSets[0].pBufferInfo = &bufferInfos[0];
    writeDescriptorSets[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writeDescriptorSets[1].dstSet = app->descriptorSet;
    writeDescriptorSets[1].dstBinding = 1;
    writeDescriptorSets[1].descriptorCount = 1;
    writeDescriptorSets[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writeDescriptorSets[1].pBufferInfo = &bufferInfos[1];
    writeDescriptorSets[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writeDescriptorSets[2].dstSet = app->descriptorSet;
    writeDescriptorSets[2].dstBinding = 2;
    writeDescriptorSets[2].descriptorCount = 1;
    writeDescriptorSets[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writeDescriptorSets[2].pBufferInfo = &bufferInfos[2];
    writeDescriptorSets[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writeDescriptorSets[3].dstSet = app->descriptorSet;
    writeDescriptorSets[3].dstBinding = 3;
    writeDescriptorSets[3].descriptorCount = 1;
    writeDescriptorSets[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writeDescriptorSets[3].pBufferInfo = &bufferInfos[3];
    writeDescriptorSets[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writeDescriptorSets[4].dstSet = app->descriptorSet;
    writeDescriptorSets[4].dstBinding = 4;
    writeDescriptorSets[4].descriptorCount = 1;
    writeDescriptorSets[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writeDescriptorSets[4].pImageInfo = &imageInfo;
    vkUpdateDescriptorSets(app->device, 5, writeDescriptorSets, 0, NULL);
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
    computePushConstantRange.size = sizeof(ComputePushConstants);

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
    renderPushConstantRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    renderPushConstantRange.size = sizeof(RenderPushConstants);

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
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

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
    colorBlendAttachment.blendEnable = VK_TRUE;
    colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;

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

static void allocate_command_buffers(AppState *app) {
    VkCommandBufferAllocateInfo allocateInfo;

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

static void record_command_buffer(AppState *app, uint32_t imageIndex, float deltaTime, float inputAxis, uint32_t firePressed) {
    VkCommandBuffer commandBuffer = app->commandBuffers[imageIndex];
    VkCommandBufferBeginInfo beginInfo;
    VkMemoryBarrier memoryBarrier;
    VkMemoryBarrier hostReadBarrier;
    VkClearValue clearValue;
    VkRenderPassBeginInfo renderPassInfo;
    ComputePushConstants computePushConstants;
    RenderPushConstants renderPushConstants;
    uint32_t overlayMode = current_overlay_mode(app);
    bool simulateGameplay = app->screenMode == APP_SCREEN_PLAYING;

    memset(&beginInfo, 0, sizeof(beginInfo));
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    check_vk(vkBeginCommandBuffer(commandBuffer, &beginInfo), "Failed to begin command buffer");

    memset(&computePushConstants, 0, sizeof(computePushConstants));
    computePushConstants.deltaTime = deltaTime;
    computePushConstants.inputAxis = inputAxis;
    computePushConstants.screenWidth = WORLD_WIDTH;
    computePushConstants.screenHeight = WORLD_HEIGHT;
    computePushConstants.playerSpeed = 0.85f;
    computePushConstants.bulletSpeed = 1.35f;
    computePushConstants.invaderCount = INVADER_COUNT;
    computePushConstants.bulletCount = BULLET_COUNT;
    computePushConstants.firePressed = firePressed;

    memset(&memoryBarrier, 0, sizeof(memoryBarrier));
    memoryBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    memoryBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    memoryBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;

    if (simulateGameplay) {
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, app->computePipeline);
        vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, app->computePipelineLayout, 0, 1, &app->descriptorSet, 0, NULL);

        computePushConstants.phase = PHASE_PLAYER;
        vkCmdPushConstants(commandBuffer, app->computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(computePushConstants), &computePushConstants);
        vkCmdDispatch(commandBuffer, 1, 1, 1);
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &memoryBarrier, 0, NULL, 0, NULL);

        computePushConstants.phase = PHASE_BULLETS;
        vkCmdPushConstants(commandBuffer, app->computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(computePushConstants), &computePushConstants);
        vkCmdDispatch(commandBuffer, (BULLET_COUNT + WORKGROUP_SIZE - 1u) / WORKGROUP_SIZE, 1, 1);
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &memoryBarrier, 0, NULL, 0, NULL);

        computePushConstants.phase = PHASE_COLLISIONS;
        vkCmdPushConstants(commandBuffer, app->computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(computePushConstants), &computePushConstants);
        vkCmdDispatch(commandBuffer, 1, 1, 1);
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &memoryBarrier, 0, NULL, 0, NULL);

        computePushConstants.phase = PHASE_INVADERS;
        vkCmdPushConstants(commandBuffer, app->computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(computePushConstants), &computePushConstants);
        vkCmdDispatch(commandBuffer, (INVADER_COUNT + WORKGROUP_SIZE - 1u) / WORKGROUP_SIZE, 1, 1);

        memset(&hostReadBarrier, 0, sizeof(hostReadBarrier));
        hostReadBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        hostReadBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        hostReadBarrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hostReadBarrier, 0, NULL, 0, NULL);

        memoryBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &memoryBarrier, 0, NULL, 0, NULL);
    }

    memset(&clearValue, 0, sizeof(clearValue));
    clearValue.color.float32[0] = 0.02f;
    clearValue.color.float32[1] = 0.03f;
    clearValue.color.float32[2] = 0.08f;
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

    memset(&renderPushConstants, 0, sizeof(renderPushConstants));
    renderPushConstants.screenWidth = WORLD_WIDTH;
    renderPushConstants.screenHeight = WORLD_HEIGHT;
    renderPushConstants.overlayMode = OVERLAY_NONE;

    renderPushConstants.entityKind = ENTITY_INVADER;
    renderPushConstants.entityCount = INVADER_COUNT;
    vkCmdPushConstants(commandBuffer, app->graphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(renderPushConstants), &renderPushConstants);
    vkCmdDraw(commandBuffer, 6, INVADER_COUNT, 0, 0);

    renderPushConstants.entityKind = ENTITY_BULLET;
    renderPushConstants.entityCount = BULLET_COUNT;
    vkCmdPushConstants(commandBuffer, app->graphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(renderPushConstants), &renderPushConstants);
    vkCmdDraw(commandBuffer, 6, BULLET_COUNT, 0, 0);

    renderPushConstants.entityKind = ENTITY_PLAYER;
    renderPushConstants.entityCount = 1u;
    vkCmdPushConstants(commandBuffer, app->graphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(renderPushConstants), &renderPushConstants);
    vkCmdDraw(commandBuffer, 6, 1, 0, 0);

    if (overlayMode != OVERLAY_NONE) {
        renderPushConstants.entityKind = ENTITY_OVERLAY;
        renderPushConstants.entityCount = 1u;
        renderPushConstants.overlayMode = overlayMode;
        vkCmdPushConstants(commandBuffer, app->graphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(renderPushConstants), &renderPushConstants);
        vkCmdDraw(commandBuffer, 6, 1, 0, 0);
    }

    vkCmdEndRenderPass(commandBuffer);
    check_vk(vkEndCommandBuffer(commandBuffer), "Failed to end command buffer");
}

static void draw_frame(AppState *app, float deltaTime, float inputAxis, uint32_t firePressed) {
    VkResult result;
    uint32_t imageIndex = 0;
    VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
    VkSubmitInfo submitInfo;
    VkPresentInfoKHR presentInfo;

    check_vk(vkWaitForFences(app->device, 1, &app->inFlightFences[app->currentFrame], VK_TRUE, UINT64_MAX), "Failed to wait for frame fence");

    result = vkAcquireNextImageKHR(app->device, app->swapchain, UINT64_MAX, app->imageAvailableSemaphores[app->currentFrame], VK_NULL_HANDLE, &imageIndex);
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        fail("Failed to acquire swapchain image", result);
    }

    if (app->imagesInFlight[imageIndex] != VK_NULL_HANDLE) {
        check_vk(vkWaitForFences(app->device, 1, &app->imagesInFlight[imageIndex], VK_TRUE, UINT64_MAX), "Failed waiting for image fence");
    }
    app->imagesInFlight[imageIndex] = app->inFlightFences[app->currentFrame];

    check_vk(vkResetFences(app->device, 1, &app->inFlightFences[app->currentFrame]), "Failed to reset frame fence");
    check_vk(vkResetCommandBuffer(app->commandBuffers[imageIndex], 0), "Failed to reset command buffer");
    record_command_buffer(app, imageIndex, deltaTime, inputAxis, firePressed);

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

static void update_window_title(AppState *app) {
    char title[192];

    if (app->mappedGameState == NULL) {
        return;
    }

    if (app->screenMode == APP_SCREEN_TITLE) {
        snprintf(title, sizeof(title), "Space Invaders Vulkan - Title Screen - Press Space or Enter to Start");
    } else if (app->screenMode == APP_SCREEN_GAME_OVER) {
        snprintf(title, sizeof(title), "Space Invaders Vulkan - GAME OVER - Score %u - Press R to Restart", app->mappedGameState->score);
    } else {
        snprintf(
            title,
            sizeof(title),
            "Space Invaders Vulkan - Score %u - Hull %u/%u%s",
            app->mappedGameState->score,
            app->mappedGameState->lives,
            app->mappedGameState->maxLives,
            app->mappedGameState->damageFlashTimer > 0.0f ? " - HIT" : ""
        );
    }

    glfwSetWindowTitle(app->window, title);
}

static void run_main_loop(AppState *app) {
    double previousTime = glfwGetTime();
    uint32_t renderedFrames = 0;
    bool announcedGameOver = false;
    bool startPressedLastFrame = false;
    bool restartPressedLastFrame = false;

    while (glfwWindowShouldClose(app->window) == GLFW_FALSE) {
        double currentTime;
        float deltaTime;
        float inputAxis = 0.0f;
        uint32_t firePressed = 0u;
        bool startPressed;
        bool restartPressed;

        update_window_title(app);

        if (app->maxFrames > 0u && renderedFrames >= app->maxFrames) {
            break;
        }

        glfwPollEvents();
        if (glfwGetKey(app->window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            glfwSetWindowShouldClose(app->window, GLFW_TRUE);
        }

        startPressed =
            glfwGetKey(app->window, GLFW_KEY_SPACE) == GLFW_PRESS ||
            glfwGetKey(app->window, GLFW_KEY_ENTER) == GLFW_PRESS;
        restartPressed = startPressed || glfwGetKey(app->window, GLFW_KEY_R) == GLFW_PRESS;

        if (app->screenMode == APP_SCREEN_TITLE) {
            if (startPressed && !startPressedLastFrame) {
                app->screenMode = APP_SCREEN_PLAYING;
                announcedGameOver = false;
                previousTime = glfwGetTime();
            }
        } else if (app->screenMode == APP_SCREEN_GAME_OVER) {
            if (restartPressed && !restartPressedLastFrame) {
                reset_gameplay(app);
                app->screenMode = APP_SCREEN_PLAYING;
                announcedGameOver = false;
                previousTime = glfwGetTime();
            }
        }

        if (app->screenMode == APP_SCREEN_PLAYING && (glfwGetKey(app->window, GLFW_KEY_A) == GLFW_PRESS || glfwGetKey(app->window, GLFW_KEY_LEFT) == GLFW_PRESS)) {
            inputAxis -= 1.0f;
        }
        if (app->screenMode == APP_SCREEN_PLAYING && (glfwGetKey(app->window, GLFW_KEY_D) == GLFW_PRESS || glfwGetKey(app->window, GLFW_KEY_RIGHT) == GLFW_PRESS)) {
            inputAxis += 1.0f;
        }
        if (app->screenMode == APP_SCREEN_PLAYING && glfwGetKey(app->window, GLFW_KEY_SPACE) == GLFW_PRESS) {
            firePressed = 1u;
        }

        if (app->screenMode == APP_SCREEN_PLAYING && app->mappedGameState != NULL && app->mappedGameState->gameOver != 0u) {
            app->screenMode = APP_SCREEN_GAME_OVER;
            inputAxis = 0.0f;
            firePressed = 0u;
            if (!announcedGameOver) {
                printf("Game over. Final score: %u\n", app->mappedGameState->score);
                announcedGameOver = true;
            }
        }

        currentTime = glfwGetTime();
        deltaTime = (float)(currentTime - previousTime);
        previousTime = currentTime;
        if (deltaTime <= 0.0f) {
            deltaTime = 0.016f;
        }

        draw_frame(app, deltaTime, inputAxis, firePressed);
        renderedFrames += 1u;
        startPressedLastFrame = startPressed;
        restartPressedLastFrame = restartPressed;
    }

    check_vk(vkDeviceWaitIdle(app->device), "Failed to wait for device idle at shutdown");
    if (app->maxFrames > 0u && app->mappedGameState != NULL) {
        printf("Rendered %u frames. Score: %u. Lives: %u.\n", renderedFrames, app->mappedGameState->score, app->mappedGameState->lives);
    } else if (app->maxFrames > 0u) {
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

    if (app->spriteAtlasSampler != VK_NULL_HANDLE) {
        vkDestroySampler(app->device, app->spriteAtlasSampler, NULL);
    }
    if (app->spriteAtlasImageView != VK_NULL_HANDLE) {
        vkDestroyImageView(app->device, app->spriteAtlasImageView, NULL);
    }
    if (app->spriteAtlasImage != VK_NULL_HANDLE) {
        vkDestroyImage(app->device, app->spriteAtlasImage, NULL);
    }
    if (app->spriteAtlasMemory != VK_NULL_HANDLE) {
        vkFreeMemory(app->device, app->spriteAtlasMemory, NULL);
    }

    if (app->playerBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(app->device, app->playerBuffer, NULL);
    }
    if (app->playerMemory != VK_NULL_HANDLE) {
        vkFreeMemory(app->device, app->playerMemory, NULL);
    }
    if (app->mappedGameState != NULL) {
        vkUnmapMemory(app->device, app->gameStateMemory);
        app->mappedGameState = NULL;
    }
    if (app->gameStateBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(app->device, app->gameStateBuffer, NULL);
    }
    if (app->gameStateMemory != VK_NULL_HANDLE) {
        vkFreeMemory(app->device, app->gameStateMemory, NULL);
    }
    if (app->bulletBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(app->device, app->bulletBuffer, NULL);
    }
    if (app->bulletMemory != VK_NULL_HANDLE) {
        vkFreeMemory(app->device, app->bulletMemory, NULL);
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

    if (app->commandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(app->device, app->commandPool, NULL);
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
    app.screenMode = app.maxFrames > 0u ? APP_SCREEN_PLAYING : APP_SCREEN_TITLE;

    init_window(&app);
    create_instance(&app);
    create_surface(&app);
    pick_physical_device(&app);
    create_device(&app);
    create_command_pool(&app);
    create_swapchain(&app);
    create_game_buffers(&app);
    create_sprite_atlas(&app);
    create_descriptor_resources(&app);
    create_render_pass(&app);
    create_pipelines(&app);
    create_framebuffers(&app);
    allocate_command_buffers(&app);
    create_sync_objects(&app);
    run_main_loop(&app);
    cleanup(&app);

    return EXIT_SUCCESS;
}
