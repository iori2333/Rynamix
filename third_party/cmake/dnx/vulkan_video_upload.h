#pragma once

#include <SDL3/SDL_render.h>

#define RDNX_PROP_VULKAN_VIDEO_UPLOAD "rdnx.renderer.vulkan.video_upload"

typedef enum RdnxVulkanUploadResult {
    RDNX_VULKAN_UPLOAD_OK,
    RDNX_VULKAN_UPLOAD_DISCARDED,
    RDNX_VULKAN_UPLOAD_ERROR
} RdnxVulkanUploadResult;

typedef void (SDLCALL *RdnxVulkanExternalReleaseFn)(void *userdata);

// Acquire, finish and release may run on the decoder thread. Submit and
// presentExternal run on the render thread. The client must retire all leases
// before SDL_DestroyRenderer.
typedef struct RdnxVulkanVideoUpload {
    Uint8 *(SDLCALL *acquire)(SDL_Renderer *renderer, Uint32 size, Uint64 *token);
    void (SDLCALL *finish)(SDL_Renderer *renderer, Uint64 token);
    void (SDLCALL *release)(SDL_Renderer *renderer, Uint64 token);
    RdnxVulkanUploadResult (SDLCALL *submit)(SDL_Renderer *renderer,
                                           SDL_Texture *texture, Uint64 token,
                                           Uint32 pitch, Uint32 uvOffset);
    bool (SDLCALL *supportsExternal)(SDL_Renderer *renderer);
    RdnxVulkanUploadResult (SDLCALL *presentExternal)(
        SDL_Renderer *renderer, SDL_Texture *texture, void *nativeBuffer,
        Uint32 logicalWidth, Uint32 logicalHeight,
        RdnxVulkanExternalReleaseFn releaseFn, void *releaseUserdata);
} RdnxVulkanVideoUpload;
