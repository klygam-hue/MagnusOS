#ifndef MAGNUS_RADIO_H
#define MAGNUS_RADIO_H
#ifdef __cplusplus
extern "C" {
#endif
void bluetooth_command(unsigned argc, char **argv);
void bluetooth_poll(void);
void bluetooth_shutdown(void);
void mobile_shutdown(void);
#ifdef __cplusplus
}
#endif
#endif
