#include "i18n.h"
#include "graphics.h"
#include "kernel.h"
#include "display.h"
extern "C" void graphics_command() {
  console_message("Graphics backend: software XRGB8888 surfaces\n");
  DisplayInfo info;
  if(display_info(&info)) {
    console_message("Display: VBE framebuffer, software XRGB8888\n");
    console_uint(info.width,10); console_write("x"); console_uint(info.height,10); console_putc('\n');
  } else console_message("Display: VGA text; no compatible VBE framebuffer\n");
  console_message("Vulkan: runtime, loader and ICD unavailable\n");
  console_message("Direct3D 12: Windows/WDDM compatibility unavailable\n");
}
