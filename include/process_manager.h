#ifndef MAGNUS_PROCESS_MANAGER_H
#define MAGNUS_PROCESS_MANAGER_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void process_command(unsigned argc, char **argv);
void process_services_poll(int foreground);
void task_manager_command(unsigned argc, char **argv);
int task_manager_active(void);
void task_manager_session_end(void);
void task_manager_input_activity(void);
void task_manager_cancel(void);
int task_manager_refresh(void);
void process_request_av_off(unsigned mask);
void process_request_shell(const char *input, size_t length, int admin, const char *warning);
void shell_confirmed(char *input, size_t length);
enum { NETWORK_FOUND = 1, NETWORK_UP = 2, NETWORK_DISCOVERY = 4 };
unsigned network_service_state(void);
int mobile_service_active(void);
int audio_service_active(void);
int bluetooth_service_state(void);
unsigned physics_service_dimension(void);
#ifdef __cplusplus
}
#endif
#endif
