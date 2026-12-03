#include "kernel.h"
#include "arm64_boot.h"
#include "i18n.h"
#include "audio.h"
#include "net.h"
#include "location.h"
#include "radio.h"
#include "devices.h"
#include "graphics.h"
/* ARM64 excludes x86 drivers. Unsupported driver operations report an error. */
extern "C" void network_command(unsigned, char **) { console_message("ARM64: Ethernet/Wi-Fi/SIM drivers are not implemented.\n"); }
extern "C" void router_command(unsigned, char **) { console_message("ARM64: router management requires a working network driver.\n"); }
extern "C" void mobile_command(unsigned, char **) { console_message("ARM64: modem driver is not implemented.\n"); }
extern "C" void bluetooth_command(unsigned, char **) { console_message("ARM64: Bluetooth UART driver is not implemented.\n"); }
extern "C" void bluetooth_shutdown() {}
extern "C" void mobile_shutdown() {}
extern "C" void location_command(unsigned, char **) { console_message("ARM64: GNSS driver is not implemented.\n"); }
extern "C" void audio_command(unsigned, char **) { console_message("ARM64: Apple audio driver is not implemented.\n"); }
extern "C" void audio_stop() {}
extern "C" int audio_play_wav(const void *,size_t) { return 0; }
extern "C" void devices_command(unsigned,char **) {
    console_message("Machine: "); console_write(arm_boot.model); console_putc('\n');
    console_message("Framebuffer: "); console_uint(arm_boot.fb.width,10); console_putc('x'); console_uint(arm_boot.fb.height,10); console_putc('\n');
    console_message("UART kind (0=none, 1=Apple S5L, 2=PL011): "); console_uint(arm_boot.uart_kind,10); console_putc('\n');
    console_message("Apple PCIe/USB device management is not implemented.\n");
}
extern "C" void graphics_command() {
    console_message("Graphics backend: software XRGB8888 surfaces\n");
    if(arm_boot.fb.format) console_message("Display: bootloader framebuffer, UTF-8 terminal\n");
    else console_message("Display: no supported framebuffer in device tree\n");
    console_message("Vulkan/Directx12: GPU runtime is not implemented on ARM64!\n");
}