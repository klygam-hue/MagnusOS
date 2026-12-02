#include "display.h"
#include "kernel.h"
extern "C" void *protection_map_framebuffer(uint64_t address, size_t bytes);
namespace {
uint64_t revision;
struct BootVideo {
    uint32_t magic, address, width, height, stride, bpp;
};
uint8_t *framebuffer;
uint32_t physical_stride;
DisplayInfo info;
} // namespace
extern "C" int display_info(DisplayInfo *out) {
    if (!out || !framebuffer) {
        return 0;
    }
    *out = info;
    return 1;
}
extern "C" void display_init() {
    BootVideo video;
    memcpy(&video, reinterpret_cast<void *>(0x6000), sizeof(video));
    if (video.magic != 0x4d464230 || !video.address || video.bpp != 32 || video.width < 320 ||
        video.width > 1920 || video.height < 200 || video.height > 1080 ||
        video.stride < video.width * 4 || video.stride > 16384 || (video.stride & 3)) {
        return;
    }
    size_t bytes = size_t(video.stride) * video.height;
    framebuffer = static_cast<uint8_t *>(protection_map_framebuffer(video.address, bytes));
    if (!framebuffer) {
        return;
    }
    physical_stride = video.stride;
    info = {video.width, video.height, video.width * 4};
    fb_console_clear(7);
}
extern "C" int display_write(size_t offset, const void *data, size_t bytes) {
    if (!framebuffer || !data || offset % 4 || bytes % 4 ||
        offset > size_t(info.stride) * info.height ||
        bytes > size_t(info.stride) * info.height - offset) {
        return 0;
    }
    const uint8_t *source = static_cast<const uint8_t *>(data);
    while(bytes) {
        size_t column=offset%info.stride,span=info.stride-column;
        if(span>bytes) span=bytes;
        auto *target=reinterpret_cast<volatile uint32_t *>(framebuffer+(offset/info.stride)*physical_stride+column);
        for(size_t i=0;i<span/4;++i) {
            uint32_t value; __builtin_memcpy(&value,source+i*4,4); target[i]=value;
        }
        offset+=span; source+=span; bytes-=span;
    }
    ++revision;
    return 1;
}
extern "C" uint64_t display_revision(void) { return revision; }
