#include "kernel.h"
#include "platform.h"
#include "audio.h"
#include "devices.h"
#include "display.h"
#include "graphics.h"
#include "i18n.h"
#include "linux_compat.h"
#include "location.h"
#include "net.h"
#include "process_manager.h"
#include "radio.h"

/* These ports lack user page mappings.
      User ELF execution returns an unsupported operation error. */
int lx_arch_supported(void) { return 0; }
int lx_run(const char *p, unsigned n, char **args) { (void)p; (void)n; (void)args; return -95; }
int lx_spawn(const char *p, unsigned n, char **args) { return lx_run(p,n,args); }
int lx_restart(unsigned pid) { (void)pid; return -95; }
int lx_foreground(unsigned pid) { (void)pid; return -95; }
void lx_session_end(void) {}
int lx_task_info(unsigned slot, LxTaskInfo *out) { (void)slot; (void)out; return 0; }
int lx_task_log(unsigned pid, void (*emit)(char)) { (void)pid; (void)emit; return -95; }
int lx_task_control(unsigned pid, unsigned action, unsigned value) {
    (void)pid; (void)action; (void)value; return 0;
}
uint64_t lx_cpu_ticks_total(void) { return 0; }
unsigned lx_time_limit(void) { return 0; }
int lx_set_time_limit(unsigned seconds) { (void)seconds; return 0; }
int display_info(DisplayInfo *out) { (void)out; return 0; }
void bluetooth_shutdown(void) {}
void mobile_shutdown(void) {}
void audio_stop(void) {}
int audio_play_wav(const void *p, size_t n) { (void)p; (void)n; return 0; }
void platform_fault(unsigned n, char **args) { (void)n; (void)args; }
void devices_command(unsigned n, char **args) { (void)n; (void)args; platform_cpu(); }
void graphics_command(void) { console_message("Driver unavailable on this serial port.\n"); }
#define UNAVAILABLE(name) void name(unsigned n, char **args) { (void)n; (void)args; graphics_command(); }
UNAVAILABLE(network_command)
UNAVAILABLE(router_command)
UNAVAILABLE(mobile_command)
UNAVAILABLE(bluetooth_command)
UNAVAILABLE(location_command)
UNAVAILABLE(audio_command)
