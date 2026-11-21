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

static RdnxVulkanVideoUpload vulkanVideoUpload = {
    VULKAN_AcquireVideoUpload,
    VULKAN_FinishVideoUpload,
    VULKAN_ReleaseVideoUpload,
    VULKAN_SubmitVideoUpload
};
