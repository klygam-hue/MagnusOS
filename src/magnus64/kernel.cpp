#include "i18n.h"
#include "kernel.h"
#include "net.h"
#include "location.h"
#include "audio.h"
#include "devices.h"
#include "display.h"
#include "settings.h"
#include "linux_compat.h"
#include "process_manager.h"
#include "antivirus.h"
#include "accounts.h"
extern "C" void panic(const char *message) {
    __asm__ volatile("cli");
    audio_emergency_stop();
    console_color(0x4f);
    console_message("\nKERNEL PANIC: "); console_message(message); console_message("\nSystem halted.\n");
    for (;;) __asm__ volatile("hlt");
}
extern "C" void kernel_main() {
    console_init();
    interrupts_init();
    protection_init();
    display_init();
    settings_startup();
    if(settings_get()->welcome) {
    console_color(0x0b);
    console_message("\n  MAGNUS OS | x86_64\n");
    console_color(0x07);
    console_message("  C + C++ + Rust | BIOS | 64-bit long mode\n\n");
    }
    console_color(settings_text_color());
    memory_init();
    platform_fp_init();
    if (!memory_selftest()) panic("Memory self-test failed");
    network_init(); // Только обнаружение PCI, без DMA и отправки пакетов.
    audio_init(); // Только discovery; ни звука, ни DMA при загрузке.
    devices_init(); // Только чтение PCI inventory, без включения неизвестных устройств.
    av_boot_scan();
    shell_init();
    __asm__ volatile("sti");
    for (;;) {
        accounts_poll();
        if (accounts_ready()) process_services_poll(0);
        int c;
        /* Ограниченные партии ввода оставляют время системным службам. */
        for (unsigned n=0; n<64 && (c=keyboard_read())>=0; ++n)
            if (!accounts_input(c,0)) shell_input(static_cast<char>(c));
        for (unsigned n=0; n<64 && (c=serial_read())>=0; ++n)
            if (!accounts_input(c,1)) shell_input(static_cast<char>(c));
        /* PIT разбудит процессор, даже если символ пришёл перед hlt. */
        if (!accounts_ready() || !lx_schedule()) __asm__ volatile("hlt");
    }
}

