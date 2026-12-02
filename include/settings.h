#ifndef MAGNUS_SETTINGS_H
#define MAGNUS_SETTINGS_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  const char *name;
  uint32_t palette[16];
  uint8_t foreground, background, accent;
} SystemTheme;
typedef struct {
  uint32_t palette[16];
  char theme[20], prompt[48], language[3];
  uint8_t foreground, background, accent, scale, welcome;
} SystemSettings;
extern const SystemTheme system_themes[];
extern const size_t system_theme_count;
extern const char boot_settings_profile[];
const SystemSettings *settings_get(void);
void settings_reset(void);
int settings_set(const char *key, const char *value);
int settings_load(const void *data, size_t bytes);
size_t settings_export(char *out, size_t capacity);
uint8_t settings_text_color(void);
uint8_t settings_accent_color(void);
void settings_startup(void);
void settings_restore(const SystemSettings *profile);
void settings_set_profile(const SystemSettings *profile);
void settings_command(unsigned argc, char **argv);
void console_reconfigure(uint8_t previous_text, uint8_t previous_accent);
int shell_store_file(const char *name, const void *data, size_t bytes);
int shell_read_file(const char *name, const void **data, size_t *bytes);
#ifdef __cplusplus
}
#endif
#endif
