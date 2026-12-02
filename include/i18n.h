#ifndef MAGNUS_I18N_H
#define MAGNUS_I18N_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  const char *english, *russian;
} I18nEntry;
extern const I18nEntry i18n_catalog[];
extern const size_t i18n_catalog_count;
const char *i18n_language(void);
int i18n_set_language(const char *code);
const char *i18n_translate(const char *english);
void console_message(const char *english);
void i18n_command(unsigned argc, char **argv);
#ifdef __cplusplus
}
#endif
#endif
