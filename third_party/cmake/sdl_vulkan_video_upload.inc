// Included by the patched SDL Vulkan renderer.
static VULKAN_VideoUploadSlot *VULKAN_FindVideoUpload(VULKAN_RenderData *data, Uint64 token)
{
    for (int i = 0; i < SDL_arraysize(data->videoUploads); ++i) {
        if (data->videoUploads[i].token == token) {
            return &data->videoUploads[i];
        }
    }
    return NULL;
}

static Uint8 *SDLCALL VULKAN_AcquireVideoUpload(SDL_Renderer *renderer, Uint32 size, Uint64 *token)
{
    VULKAN_RenderData *data = (VULKAN_RenderData *)renderer->internal;
    VULKAN_VideoUploadSlot *best = NULL, *grow = NULL;
    Uint8 *pixels = NULL;

    SDL_LockMutex(data->videoUploadMutex);
    if (data->acceptVideoUploads && size > 0) {
        for (int i = 0; i < SDL_arraysize(data->videoUploads); ++i) {
            VULKAN_VideoUploadSlot *slot = &data->videoUploads[i];
            if (slot->state != VULKAN_VIDEO_UPLOAD_IDLE) {
                continue;
            }
            if (slot->buffer.size >= size) {
                if (!best || slot->buffer.size < best->buffer.size) {
                    best = slot;
                }
            } else if (!grow || slot->buffer.size < grow->buffer.size) {
                grow = slot;
            }
        }

        if (!best && grow) {
            VULKAN_DestroyBuffer(data, &grow->buffer);
            if (VULKAN_AllocateBuffer(data, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &grow->buffer) == VK_SUCCESS) {
                best = grow;
            }
        }
        if (best) {
            best->token = ++data->nextVideoUploadToken;
            best->state = VULKAN_VIDEO_UPLOAD_WRITING;
            *token = best->token;
            pixels = (Uint8 *)best->buffer.mappedBufferPtr;
        }
    }
    SDL_UnlockMutex(data->videoUploadMutex);
    return pixels;
}

static void SDLCALL VULKAN_FinishVideoUpload(SDL_Renderer *renderer, Uint64 token)
{
    VULKAN_RenderData *data = (VULKAN_RenderData *)renderer->internal;
    SDL_LockMutex(data->videoUploadMutex);
    VULKAN_VideoUploadSlot *slot = VULKAN_FindVideoUpload(data, token);
    if (slot && slot->state == VULKAN_VIDEO_UPLOAD_WRITING) {
        slot->state = VULKAN_VIDEO_UPLOAD_READY;
        if (!data->acceptVideoUploads) {
            SDL_SignalCondition(data->videoUploadFinished);
        }
    }
    SDL_UnlockMutex(data->videoUploadMutex);
}

static void SDLCALL VULKAN_ReleaseVideoUpload(SDL_Renderer *renderer, Uint64 token)
{
    VULKAN_RenderData *data = (VULKAN_RenderData *)renderer->internal;
    SDL_LockMutex(data->videoUploadMutex);
    VULKAN_VideoUploadSlot *slot = VULKAN_FindVideoUpload(data, token);
    if (slot && slot->state != VULKAN_VIDEO_UPLOAD_IN_FLIGHT) {
        if (slot->state == VULKAN_VIDEO_UPLOAD_WRITING && !data->acceptVideoUploads) {
            SDL_SignalCondition(data->videoUploadFinished);
        }
        slot->state = VULKAN_VIDEO_UPLOAD_IDLE;
        slot->token = 0;
    }
    SDL_UnlockMutex(data->videoUploadMutex);
}

static void VULKAN_ReclaimVideoUploads(VULKAN_RenderData *data, bool allCommands)
{
    if (!data->videoUploadMutex) {
        return;
    }
    SDL_LockMutex(data->videoUploadMutex);
    for (int i = 0; i < SDL_arraysize(data->videoUploads); ++i) {
        VULKAN_VideoUploadSlot *slot = &data->videoUploads[i];
        if (slot->state == VULKAN_VIDEO_UPLOAD_IN_FLIGHT &&
            (allCommands || slot->commandIndex == data->currentCommandBufferIndex)) {
            slot->state = VULKAN_VIDEO_UPLOAD_IDLE;
            slot->token = 0;
        }
    }
    SDL_UnlockMutex(data->videoUploadMutex);
}

static void VULKAN_DestroyVideoUploads(VULKAN_RenderData *data)
{
    if (!data->videoUploadMutex) {
        return;
    }
    SDL_LockMutex(data->videoUploadMutex);
    if (data->acceptVideoUploads) {
        data->acceptVideoUploads = false;
        for (int i = 0; i < SDL_arraysize(data->videoUploads); ++i) {
            while (data->videoUploads[i].state == VULKAN_VIDEO_UPLOAD_WRITING) {
                SDL_WaitCondition(data->videoUploadFinished, data->videoUploadMutex);
            }
        }
        // Ready leases are invalidated, and recorded uploads can be freed
        // once no GPU work can still reference the old device's buffers.
        vkDeviceWaitIdle(data->device);
        for (int i = 0; i < SDL_arraysize(data->videoUploads); ++i) {
            VULKAN_DestroyBuffer(data, &data->videoUploads[i].buffer);
            SDL_zerop(&data->videoUploads[i]);
        }
    }
    SDL_UnlockMutex(data->videoUploadMutex);
}

static RdnxVulkanUploadResult SDLCALL VULKAN_SubmitVideoUpload(SDL_Renderer *renderer, SDL_Texture *texture, Uint64 token, Uint32 pitch, Uint32 uvOffset)
{
    VULKAN_RenderData *data = (VULKAN_RenderData *)renderer->internal;
    if (texture->renderer != renderer ||
        (texture->format != SDL_PIXELFORMAT_NV12 && texture->format != SDL_PIXELFORMAT_P010)) {
        SDL_SetError("Unsupported Vulkan video upload texture");
        return RDNX_VULKAN_UPLOAD_ERROR;
    }

    VULKAN_TextureData *textureData = (VULKAN_TextureData *)texture->internal;
    if (!textureData || !VULKAN_EnsureCommandBuffer(data)) {
        return RDNX_VULKAN_UPLOAD_DISCARDED;
    }

    // Preserve the texture update ordering used by SDL_UpdateNVTexture.
    if (texture->last_command_generation == renderer->render_command_generation &&
        !SDL_FlushRenderer(renderer)) {
        return RDNX_VULKAN_UPLOAD_ERROR;
    }

    SDL_LockMutex(data->videoUploadMutex);
    VULKAN_VideoUploadSlot *slot = VULKAN_FindVideoUpload(data, token);
    if (!slot || slot->state != VULKAN_VIDEO_UPLOAD_READY) {
        SDL_UnlockMutex(data->videoUploadMutex);
        return RDNX_VULKAN_UPLOAD_DISCARDED;
    }

    const Uint32 bytes = texture->format == SDL_PIXELFORMAT_P010 ? 2 : 1;
    const Uint32 width = (Uint32)texture->w, height = (Uint32)texture->h;
    const Uint32 uvWidth = (width + 1) / 2, uvHeight = (height + 1) / 2;
    if (pitch % (2 * bytes) || pitch / (2 * bytes) < uvWidth ||
        uvOffset % (2 * bytes) || uvOffset < (Uint64)pitch * height ||
        (Uint64)uvOffset + (Uint64)pitch * uvHeight > slot->buffer.size) {
        SDL_UnlockMutex(data->videoUploadMutex);
        SDL_SetError("Invalid Vulkan video upload layout");
        return RDNX_VULKAN_UPLOAD_ERROR;
    }

    VkBufferImageCopy planes[2] = { { 0 }, { 0 } };
    planes[0].bufferRowLength = pitch / bytes;
    planes[0].imageSubresource.layerCount = 1;
    planes[0].imageExtent = (VkExtent3D){ width, height, 1 };
    planes[1].bufferOffset = uvOffset;
    planes[1].bufferRowLength = pitch / (2 * bytes);
    planes[1].imageSubresource.layerCount = 1;
    planes[1].imageExtent = (VkExtent3D){ uvWidth, uvHeight, 1 };

    VULKAN_Image *images = textureData->images;
    if (textureData->numImages == 2) {
        planes[0].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        planes[1].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        VULKAN_CopyUploadToImage(data, slot->buffer.buffer, images[0].image, &images[0].imageLayout, &planes[0], 1);
        VULKAN_CopyUploadToImage(data, slot->buffer.buffer, images[1].image, &images[1].imageLayout, &planes[1], 1);
    } else {
        planes[0].imageSubresource.aspectMask = VK_IMAGE_ASPECT_PLANE_0_BIT;
        planes[1].imageSubresource.aspectMask = VK_IMAGE_ASPECT_PLANE_1_BIT;
        VULKAN_CopyUploadToImage(data, slot->buffer.buffer, images[0].image, &images[0].imageLayout, planes, 2);
    }

    slot->state = VULKAN_VIDEO_UPLOAD_IN_FLIGHT;
    slot->commandIndex = data->currentCommandBufferIndex;
    SDL_UnlockMutex(data->videoUploadMutex);
    return RDNX_VULKAN_UPLOAD_OK;
}

#ifdef SDL_PLATFORM_OPENHARMONY
#define RDNX_OHOS_EXTERNAL_CACHE_MAX 16
#define RDNX_OHOS_LEGACY_HANDLE_TYPE_BIT ((VkExternalMemoryHandleTypeFlagBits)0x00002000)

typedef struct {
    int32_t width;
    int32_t height;
    int32_t format;
    int32_t usage;
    int32_t stride;
} RDNX_OH_NativeBuffer_Config;

typedef void (*PFN_OH_NativeBuffer_GetConfig)(struct OH_NativeBuffer *, RDNX_OH_NativeBuffer_Config *);
typedef uint32_t (*PFN_OH_NativeBuffer_GetSeqNum)(struct OH_NativeBuffer *);

static void OHOS_QueryNativeBuffer(struct OH_NativeBuffer *buffer, uint32_t *width, uint32_t *height, uint32_t *seqNum)
{
    static bool loaded = false;
    static PFN_OH_NativeBuffer_GetConfig getConfig = NULL;
    static PFN_OH_NativeBuffer_GetSeqNum getSeqNum = NULL;
    if (!loaded) {
        loaded = true;
        void *lib = dlopen("libnative_buffer.so", RTLD_NOW | RTLD_LOCAL);
        if (lib) {
            getConfig = (PFN_OH_NativeBuffer_GetConfig)dlsym(lib, "OH_NativeBuffer_GetConfig");
            getSeqNum = (PFN_OH_NativeBuffer_GetSeqNum)dlsym(lib, "OH_NativeBuffer_GetSeqNum");
        }
    }
    if (getConfig) {
        RDNX_OH_NativeBuffer_Config cfg;
        SDL_zero(cfg);
        getConfig(buffer, &cfg);
        if (cfg.width > 0 && cfg.height > 0) {
            *width = (uint32_t)cfg.width;
            *height = (uint32_t)cfg.height;
        }
    }
    *seqNum = getSeqNum ? getSeqNum(buffer) : 0;
}

static void VULKAN_DestroyRetiredExternal(VULKAN_RenderData *data, VULKAN_RetiredExternalFrame *entry)
{
    if (entry->imageView != VK_NULL_HANDLE) {
        vkDestroyImageView(data->device, entry->imageView, NULL);
        entry->imageView = VK_NULL_HANDLE;
    }
    if (entry->image.image != VK_NULL_HANDLE || entry->image.deviceMemory != VK_NULL_HANDLE) {
        VULKAN_DestroyImage(data, &entry->image);
    }
    if (entry->releaseFn) {
        RdnxVulkanExternalReleaseFn fn = entry->releaseFn;
        void *userdata = entry->releaseUserdata;
        entry->releaseFn = NULL;
        entry->releaseUserdata = NULL;
        fn(userdata);
    }
}

static void VULKAN_ReclaimExternalFrames(VULKAN_RenderData *data, bool allCommands)
{
    int writeIndex = 0;
    for (int i = 0; i < data->retiredExternalFrameCount; ++i) {
        VULKAN_RetiredExternalFrame *entry = &data->retiredExternalFrames[i];
        if (allCommands || entry->waitSeq <= data->videoCompletedSeq) {
            VULKAN_DestroyRetiredExternal(data, entry);
        } else {
            if (writeIndex != i) {
                data->retiredExternalFrames[writeIndex] = *entry;
            }
            ++writeIndex;
        }
    }
    data->retiredExternalFrameCount = writeIndex;
}

static void VULKAN_RetireExternalFrame(VULKAN_RenderData *data, Uint64 waitSeq, VkImageView imageView,
                                       VULKAN_Image image, RdnxVulkanExternalReleaseFn releaseFn, void *releaseUserdata)
{
    if (!releaseFn && imageView == VK_NULL_HANDLE && image.image == VK_NULL_HANDLE && image.deviceMemory == VK_NULL_HANDLE) {
        return;
    }
    VULKAN_RetiredExternalFrame retired;
    SDL_zero(retired);
    retired.waitSeq = waitSeq;
    retired.imageView = imageView;
    retired.image = image;
    retired.releaseFn = releaseFn;
    retired.releaseUserdata = releaseUserdata;

    if (waitSeq <= data->videoCompletedSeq || data->device == VK_NULL_HANDLE) {
        VULKAN_DestroyRetiredExternal(data, &retired);
        return;
    }

    if (data->retiredExternalFrameCount >= data->retiredExternalFrameCapacity) {
        int newCapacity = data->retiredExternalFrameCapacity ? data->retiredExternalFrameCapacity * 2 : 8;
        VULKAN_RetiredExternalFrame *grown = (VULKAN_RetiredExternalFrame *)SDL_realloc(
            data->retiredExternalFrames, (size_t)newCapacity * sizeof(*grown));
        if (!grown) {
            VULKAN_WaitForGPU(data);
            data->videoCompletedSeq = data->videoSubmitSeq;
            VULKAN_ReclaimExternalFrames(data, true);
            VULKAN_DestroyRetiredExternal(data, &retired);
            return;
        }
        data->retiredExternalFrames = grown;
        data->retiredExternalFrameCapacity = newCapacity;
    }
    data->retiredExternalFrames[data->retiredExternalFrameCount++] = retired;
}

static void VULKAN_DestroyOhosExternalTexture(VULKAN_RenderData *data, VULKAN_TextureData *textureData)
{
    if (textureData->ohosActiveReleaseFn) {
        RdnxVulkanExternalReleaseFn fn = textureData->ohosActiveReleaseFn;
        void *userdata = textureData->ohosActiveReleaseUserdata;
        textureData->ohosActiveReleaseFn = NULL;
        textureData->ohosActiveReleaseUserdata = NULL;
        fn(userdata);
    }
    for (int i = 0; i < textureData->ohosExternalCacheCount; ++i) {
        VULKAN_OhosExternalEntry *entry = &textureData->ohosExternalCache[i];
        if (entry->imageView != VK_NULL_HANDLE) {
            vkDestroyImageView(data->device, entry->imageView, NULL);
            entry->imageView = VK_NULL_HANDLE;
        }
        VULKAN_DestroyImage(data, &entry->image);
    }
    SDL_free(textureData->ohosExternalCache);
    textureData->ohosExternalCache = NULL;
    textureData->ohosExternalCacheCount = 0;
    textureData->ohosExternalCacheCapacity = 0;
    textureData->ohosActiveEntry = -1;
    textureData->numImages = 0;
    textureData->numImageViews = 0;
}

static bool VULKAN_ImportOhosNativeBuffer(VULKAN_RenderData *data, SDL_Texture *texture,
                                          struct OH_NativeBuffer *ohBuffer, uint32_t bufWidth, uint32_t bufHeight,
                                          uint32_t seqNum, VULKAN_OhosExternalEntry *outEntry)
{
    SDL_zerop(outEntry);

    VkNativeBufferFormatPropertiesOHOS formatProps;
    SDL_zero(formatProps);
    formatProps.sType = VK_STRUCTURE_TYPE_NATIVE_BUFFER_FORMAT_PROPERTIES_OHOS;

    VkNativeBufferPropertiesOHOS props;
    SDL_zero(props);
    props.sType = VK_STRUCTURE_TYPE_NATIVE_BUFFER_PROPERTIES_OHOS;
    props.pNext = &formatProps;

    VkResult result = vkGetNativeBufferPropertiesOHOS(data->device, ohBuffer, &props);
    if (result != VK_SUCCESS) {
        SET_ERROR_CODE("vkGetNativeBufferPropertiesOHOS()", result);
        return false;
    }

    const bool useExternalFormat = (formatProps.format == VK_FORMAT_UNDEFINED);
    VkExternalFormatOHOS externalFormat;
    SDL_zero(externalFormat);
    externalFormat.sType = VK_STRUCTURE_TYPE_EXTERNAL_FORMAT_OHOS;
    externalFormat.externalFormat = useExternalFormat ? formatProps.externalFormat : 0;

    VULKAN_YUVPipeline *yuvPipeline = NULL;
    if (useExternalFormat || formatProps.suggestedYcbcrModel != VK_SAMPLER_YCBCR_MODEL_CONVERSION_RGB_IDENTITY_KHR) {
        VkFilter chromaFilter = VK_FILTER_LINEAR;
        VkFilter lumaFilter = VK_FILTER_LINEAR;
        if (!(formatProps.formatFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_YCBCR_CONVERSION_LINEAR_FILTER_BIT)) {
            chromaFilter = VK_FILTER_NEAREST;
        }
        if (!(formatProps.formatFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) {
            lumaFilter = VK_FILTER_NEAREST;
        }
        if (!(formatProps.formatFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_YCBCR_CONVERSION_SEPARATE_RECONSTRUCTION_FILTER_BIT)) {
            lumaFilter = chromaFilter;
        }

        VULKAN_YUVPipelineCreateInfo createInfo;
        SDL_zero(createInfo);
        createInfo.externalFormat = externalFormat.externalFormat;
        createInfo.filter = lumaFilter;

        VkSamplerYcbcrConversionCreateInfoKHR *ycbcr = &createInfo.samplerYcbcrConversionCreateInfo;
        ycbcr->sType = VK_STRUCTURE_TYPE_SAMPLER_YCBCR_CONVERSION_CREATE_INFO_KHR;
        ycbcr->pNext = useExternalFormat ? &externalFormat : NULL;
        ycbcr->format = formatProps.format;
        ycbcr->ycbcrModel = formatProps.suggestedYcbcrModel;
        ycbcr->ycbcrRange = formatProps.suggestedYcbcrRange;
        ycbcr->components = formatProps.samplerYcbcrConversionComponents;
        ycbcr->xChromaOffset = formatProps.suggestedXChromaOffset;
        ycbcr->yChromaOffset = formatProps.suggestedYChromaOffset;
        ycbcr->chromaFilter = chromaFilter;

        if (texture->colorspace != SDL_COLORSPACE_UNKNOWN) {
            switch (SDL_COLORSPACEMATRIX(texture->colorspace)) {
            case SDL_MATRIX_COEFFICIENTS_BT470BG:
            case SDL_MATRIX_COEFFICIENTS_BT601:
                ycbcr->ycbcrModel = VK_SAMPLER_YCBCR_MODEL_CONVERSION_YCBCR_601_KHR;
                break;
            case SDL_MATRIX_COEFFICIENTS_BT709:
                ycbcr->ycbcrModel = VK_SAMPLER_YCBCR_MODEL_CONVERSION_YCBCR_709_KHR;
                break;
            case SDL_MATRIX_COEFFICIENTS_BT2020_NCL:
                ycbcr->ycbcrModel = VK_SAMPLER_YCBCR_MODEL_CONVERSION_YCBCR_2020_KHR;
                break;
            default:
                break;
            }
            switch (SDL_COLORSPACERANGE(texture->colorspace)) {
            case SDL_COLOR_RANGE_LIMITED:
                ycbcr->ycbcrRange = VK_SAMPLER_YCBCR_RANGE_ITU_NARROW_KHR;
                break;
            case SDL_COLOR_RANGE_FULL:
                ycbcr->ycbcrRange = VK_SAMPLER_YCBCR_RANGE_ITU_FULL_KHR;
                break;
            default:
                break;
            }
            switch (SDL_COLORSPACECHROMA(texture->colorspace)) {
            case SDL_CHROMA_LOCATION_LEFT:
                ycbcr->xChromaOffset = VK_CHROMA_LOCATION_COSITED_EVEN_KHR;
                ycbcr->yChromaOffset = VK_CHROMA_LOCATION_MIDPOINT_KHR;
                break;
            case SDL_CHROMA_LOCATION_TOPLEFT:
                ycbcr->xChromaOffset = VK_CHROMA_LOCATION_COSITED_EVEN_KHR;
                ycbcr->yChromaOffset = VK_CHROMA_LOCATION_COSITED_EVEN_KHR;
                break;
            case SDL_CHROMA_LOCATION_CENTER:
                ycbcr->xChromaOffset = VK_CHROMA_LOCATION_MIDPOINT_KHR;
                ycbcr->yChromaOffset = VK_CHROMA_LOCATION_MIDPOINT_KHR;
                break;
            default:
                break;
            }
        }

        yuvPipeline = VULKAN_GetYUVPipeline(data, &createInfo);
        if (!yuvPipeline) {
            return false;
        }
    }

    VkExternalMemoryImageCreateInfoKHR externalMemoryInfo;
    SDL_zero(externalMemoryInfo);
    externalMemoryInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO_KHR;
    externalMemoryInfo.pNext = useExternalFormat ? &externalFormat : NULL;
    externalMemoryInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OH_NATIVE_BUFFER_BIT_OHOS;

    VkImageCreateInfo imageCreateInfo;
    SDL_zero(imageCreateInfo);
    imageCreateInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageCreateInfo.pNext = &externalMemoryInfo;
    imageCreateInfo.imageType = VK_IMAGE_TYPE_2D;
    imageCreateInfo.format = formatProps.format;
    imageCreateInfo.extent.width = bufWidth;
    imageCreateInfo.extent.height = bufHeight;
    imageCreateInfo.extent.depth = 1;
    imageCreateInfo.mipLevels = 1;
    imageCreateInfo.arrayLayers = 1;
    imageCreateInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageCreateInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageCreateInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
    imageCreateInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageCreateInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VULKAN_Image image;
    SDL_zero(image);
    image.allocatedImage = VK_TRUE;
    image.format = formatProps.format;

    result = vkCreateImage(data->device, &imageCreateInfo, NULL, &image.image);
    if (result != VK_SUCCESS) {
        externalMemoryInfo.handleTypes = RDNX_OHOS_LEGACY_HANDLE_TYPE_BIT;
        result = vkCreateImage(data->device, &imageCreateInfo, NULL, &image.image);
        if (result != VK_SUCCESS) {
            SET_ERROR_CODE("vkCreateImage(OHOS external)", result);
            return false;
        }
    }

    uint32_t memoryTypeIndex = 0;
    if (!VULKAN_FindMemoryTypeIndex(data, props.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &memoryTypeIndex)) {
        VULKAN_DestroyImage(data, &image);
        return false;
    }

    VkImportNativeBufferInfoOHOS importInfo;
    SDL_zero(importInfo);
    importInfo.sType = VK_STRUCTURE_TYPE_IMPORT_NATIVE_BUFFER_INFO_OHOS;
    importInfo.buffer = ohBuffer;

    VkMemoryDedicatedAllocateInfoKHR dedicatedInfo;
    SDL_zero(dedicatedInfo);
    dedicatedInfo.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO_KHR;
    dedicatedInfo.pNext = &importInfo;
    dedicatedInfo.image = image.image;

    VkMemoryAllocateInfo allocInfo;
    SDL_zero(allocInfo);
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.pNext = &dedicatedInfo;
    allocInfo.allocationSize = props.allocationSize;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(data->device, &allocInfo, NULL, &image.deviceMemory);
    if (result != VK_SUCCESS) {
        VULKAN_DestroyImage(data, &image);
        SET_ERROR_CODE("vkAllocateMemory(OHOS external)", result);
        return false;
    }

    result = vkBindImageMemory(data->device, image.image, image.deviceMemory, 0);
    if (result != VK_SUCCESS) {
        VULKAN_DestroyImage(data, &image);
        SET_ERROR_CODE("vkBindImageMemory(OHOS external)", result);
        return false;
    }

    VkImageView imageView = VK_NULL_HANDLE;
    VkSamplerYcbcrConversionKHR conversion = yuvPipeline ? yuvPipeline->samplerYcbcrConversion : VK_NULL_HANDLE;
    result = VULKAN_AllocateImageView(data, image.image, -1, formatProps.format, VK_IMAGE_USAGE_SAMPLED_BIT,
                                      data->identitySwizzle, conversion, &imageView);
    if (result != VK_SUCCESS) {
        VULKAN_DestroyImage(data, &image);
        return false;
    }

    outEntry->seqNum = seqNum;
    outEntry->image = image;
    outEntry->imageView = imageView;
    outEntry->yuvPipeline = yuvPipeline;
    outEntry->width = (int)bufWidth;
    outEntry->height = (int)bufHeight;
    return true;
}
#endif // SDL_PLATFORM_OPENHARMONY

static bool SDLCALL VULKAN_SupportsExternalVideo(SDL_Renderer *renderer)
{
#ifdef SDL_PLATFORM_OPENHARMONY
    VULKAN_RenderData *data = (VULKAN_RenderData *)renderer->internal;
    return data && data->supportsOHOSExternalMemory;
#else
    (void)renderer;
    return false;
#endif
}

static RdnxVulkanUploadResult SDLCALL VULKAN_PresentExternalVideo(
    SDL_Renderer *renderer, SDL_Texture *texture, void *nativeBuffer,
    Uint32 logicalWidth, Uint32 logicalHeight,
    RdnxVulkanExternalReleaseFn releaseFn, void *releaseUserdata)
{
#ifdef SDL_PLATFORM_OPENHARMONY
    VULKAN_RenderData *data = (VULKAN_RenderData *)renderer->internal;
    if (!data || !data->supportsOHOSExternalMemory || !nativeBuffer ||
        texture->renderer != renderer || texture->format != SDL_PIXELFORMAT_EXTERNAL_OES) {
        SDL_SetError("Unsupported Vulkan external video presentation");
        return RDNX_VULKAN_UPLOAD_ERROR;
    }

    VULKAN_TextureData *textureData = (VULKAN_TextureData *)texture->internal;
    if (!textureData || !textureData->ohosExternal || !VULKAN_EnsureCommandBuffer(data)) {
        return RDNX_VULKAN_UPLOAD_DISCARDED;
    }

    if (texture->last_command_generation == renderer->render_command_generation &&
        !SDL_FlushRenderer(renderer)) {
        return RDNX_VULKAN_UPLOAD_ERROR;
    }

    struct OH_NativeBuffer *ohBuffer = (struct OH_NativeBuffer *)nativeBuffer;
    uint32_t bufWidth = logicalWidth;
    uint32_t bufHeight = logicalHeight;
    uint32_t seqNum = 0;
    OHOS_QueryNativeBuffer(ohBuffer, &bufWidth, &bufHeight, &seqNum);

    int entryIndex = -1;
    if (seqNum != 0) {
        for (int i = 0; i < textureData->ohosExternalCacheCount; ++i) {
            VULKAN_OhosExternalEntry *candidate = &textureData->ohosExternalCache[i];
            if (candidate->seqNum == seqNum && candidate->width == (int)bufWidth && candidate->height == (int)bufHeight) {
                entryIndex = i;
                break;
            }
        }
    }

    if (entryIndex < 0) {
        VULKAN_OhosExternalEntry imported;
        if (!VULKAN_ImportOhosNativeBuffer(data, texture, ohBuffer, bufWidth, bufHeight, seqNum, &imported)) {
            return RDNX_VULKAN_UPLOAD_ERROR;
        }

        if (textureData->ohosExternalCacheCount < RDNX_OHOS_EXTERNAL_CACHE_MAX) {
            if (textureData->ohosExternalCacheCount >= textureData->ohosExternalCacheCapacity) {
                int newCap = textureData->ohosExternalCacheCapacity ? textureData->ohosExternalCacheCapacity * 2 : 8;
                if (newCap > RDNX_OHOS_EXTERNAL_CACHE_MAX) {
                    newCap = RDNX_OHOS_EXTERNAL_CACHE_MAX;
                }
                VULKAN_OhosExternalEntry *grown = (VULKAN_OhosExternalEntry *)SDL_realloc(
                    textureData->ohosExternalCache, (size_t)newCap * sizeof(*grown));
                if (!grown) {
                    vkDestroyImageView(data->device, imported.imageView, NULL);
                    VULKAN_DestroyImage(data, &imported.image);
                    return RDNX_VULKAN_UPLOAD_ERROR;
                }
                textureData->ohosExternalCache = grown;
                textureData->ohosExternalCacheCapacity = newCap;
            }
            entryIndex = textureData->ohosExternalCacheCount++;
            textureData->ohosExternalCache[entryIndex] = imported;
        } else {
            int evictIndex = -1;
            for (int i = 0; i < textureData->ohosExternalCacheCount; ++i) {
                if (i == textureData->ohosActiveEntry) {
                    continue;
                }
                if (evictIndex < 0 ||
                    textureData->ohosExternalCache[i].lastUsedSeq < textureData->ohosExternalCache[evictIndex].lastUsedSeq) {
                    evictIndex = i;
                }
            }
            if (evictIndex < 0) {
                evictIndex = 0;
            }
            VULKAN_OhosExternalEntry oldEntry = textureData->ohosExternalCache[evictIndex];
            VULKAN_RetireExternalFrame(data, oldEntry.lastUsedSeq, oldEntry.imageView, oldEntry.image, NULL, NULL);
            textureData->ohosExternalCache[evictIndex] = imported;
            entryIndex = evictIndex;
        }
    }

    if (textureData->ohosActiveReleaseFn) {
        VULKAN_Image emptyImage;
        SDL_zero(emptyImage);
        VULKAN_RetireExternalFrame(data, textureData->ohosLastUsedSeq, VK_NULL_HANDLE, emptyImage,
                                   textureData->ohosActiveReleaseFn, textureData->ohosActiveReleaseUserdata);
        textureData->ohosActiveReleaseFn = NULL;
        textureData->ohosActiveReleaseUserdata = NULL;
    }

    VULKAN_OhosExternalEntry *entry = &textureData->ohosExternalCache[entryIndex];
    entry->image.imageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VULKAN_RecordExternalImageBarrier(data,
        VK_ACCESS_NONE,
        VK_ACCESS_SHADER_READ_BIT,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        entry->image.image,
        &entry->image.imageLayout);

    textureData->images[0] = entry->image;
    textureData->imageViews[0] = entry->imageView;
    textureData->numImages = 1;
    textureData->numImageViews = 1;
    textureData->yuvPipeline = entry->yuvPipeline;
    textureData->width = entry->width;
    textureData->height = entry->height;
    textureData->ohosActiveEntry = entryIndex;
    textureData->ohosLastUsedSeq = 0;
    textureData->ohosActiveReleaseFn = releaseFn;
    textureData->ohosActiveReleaseUserdata = releaseUserdata;
    return RDNX_VULKAN_UPLOAD_OK;
#else
    (void)renderer;
    (void)texture;
    (void)nativeBuffer;
    (void)logicalWidth;
    (void)logicalHeight;
    (void)releaseFn;
    (void)releaseUserdata;
    SDL_SetError("External Vulkan video is only supported on OpenHarmony");
    return RDNX_VULKAN_UPLOAD_ERROR;
#endif
}

static RdnxVulkanVideoUpload vulkanVideoUpload = {
    VULKAN_AcquireVideoUpload,
    VULKAN_FinishVideoUpload,
    VULKAN_ReleaseVideoUpload,
    VULKAN_SubmitVideoUpload,
    VULKAN_SupportsExternalVideo,
    VULKAN_PresentExternalVideo
};
