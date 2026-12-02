#ifndef MAGNUS_PROCESS_MANAGER_H
#define MAGNUS_PROCESS_MANAGER_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void process_command(unsigned argc, char **argv);
void process_services_poll(int foreground);
enum { NETWORK_FOUND = 1, NETWORK_UP = 2, NETWORK_DISCOVERY = 4 };
unsigned network_service_state(void);
int mobile_service_active(void);
int audio_service_active(void);
#ifdef __cplusplus
}
#endif
#endif
