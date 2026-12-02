#ifndef MAGNUS_PLATFORM_H
#define MAGNUS_PLATFORM_H
#include "kernel.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Оболочка не должна исполнять инструкции другой архитектуры. */
void platform_cpu(void);
void platform_version(void);
void platform_uptime(void);
void platform_memory(void);
void platform_welcome(void);
void platform_reboot(void);
void platform_halt(void);
void platform_fault(unsigned argc, char **argv);
#ifdef __cplusplus
}
#endif
#endif
