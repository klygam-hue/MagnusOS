#ifndef MAGNUS_I18N_H
#define MAGNUS_I18N_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void console_message(const char *english);
void i18n_command(unsigned argc, char **argv);
#ifdef __cplusplus
}
#endif
#endif
