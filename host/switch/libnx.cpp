// FFmpeg lists its NVIDIA hardware decoder for the console. The game never opens it, so these
// functions only let the link finish.
#include <stdint.h>

extern "C" {

int mmuRequestSetAndWait(int, uint32_t, bool) {
    return -1;
}

int mmuRequestGet(int, uint32_t *) {
    return -1;
}

int nvioctlChannel_Submit() {
    return -1;
}

int nvMapCreate() {
    return -1;
}

void nvMapClose() {
}

int nvioctlChannel_MapCommandBuffer() {
    return -1;
}

int nvioctlChannel_UnmapCommandBuffer() {
    return -1;
}

int nvFenceWait() {
    return -1;
}
}

// The Vulkan path of host/gfx is never taken on the console.
extern "C" int SDL_Vulkan_GetInstanceExtensions(void *, unsigned *, const char **) {
    return 0;
}

extern "C" int SDL_Vulkan_CreateSurface(void *, void *, void *) {
    return 0;
}
