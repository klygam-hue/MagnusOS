#include "i18n.h"
#include "kernel.h"
#include "settings.h"
namespace {
void apply(uint8_t text, uint8_t accent) {
  i18n_set_language(settings_get()->language);
  console_reconfigure(text, accent);
  console_color(settings_text_color());
}
} // namespace
extern "C" void settings_startup() {
  uint8_t text = settings_text_color(), accent = settings_accent_color();
  settings_reset();
  if (!settings_load(boot_settings_profile, strlen(boot_settings_profile)))
    settings_reset();
  apply(text, accent);
}
extern "C" void settings_restore(const SystemSettings *profile) {
  uint8_t text = settings_text_color(), accent = settings_accent_color();
  settings_set_profile(profile);
  apply(text, accent);
}
extern "C" void settings_command(unsigned argc, char **argv) {
  uint8_t text = settings_text_color(), accent = settings_accent_color();
  if (argc == 1 || (argc == 2 && !strcmp(argv[1], "help"))) {
    console_message(
        "settings show | themes | theme <name> | set <key> <value>\n");
    console_message("settings palette <0..15> <RRGGBB> | save <file> | load "
                    "<file> | reset\n");
    console_message(
        "Keys: foreground background accent scale prompt language welcome\n");
    return;
  }
  if (argc == 2 && !strcmp(argv[1], "themes")) {
    for (size_t i = 0; i < system_theme_count; ++i) {
      console_write(system_themes[i].name);
      console_putc('\n');
    }
    return;
  }
  if (argc == 2 && !strcmp(argv[1], "show")) {
    char profile[1536];
    size_t n = settings_export(profile, sizeof(profile));
    if (n)
      console_write(profile);
    return;
  }
  if (argc == 3 && !strcmp(argv[1], "save")) {
    char profile[1536];
    size_t n = settings_export(profile, sizeof(profile));
    if (n && shell_store_file(argv[2], profile, n))
      console_message("Settings profile saved in RAM.\n");
    else
      console_message("Unable to save settings profile.\n");
    return;
  }
  int success = 0;
  if (argc == 2 && !strcmp(argv[1], "reset")) {
    settings_reset();
    success = 1;
  } else if (argc == 3 && !strcmp(argv[1], "theme"))
    success = settings_set("theme", argv[2]);
  else if (argc == 4 && !strcmp(argv[1], "set"))
    success = settings_set(argv[2], argv[3]);
  else if (argc == 4 && !strcmp(argv[1], "palette")) {
    size_t n = strlen(argv[2]);
    char key[12] = "palette";
    if (n && n <= 2) {
      memcpy(key + 7, argv[2], n + 1);
      success = settings_set(key, argv[3]);
    }
  } else if (argc == 3 && !strcmp(argv[1], "load")) {
    const void *data;
    size_t n;
    if (shell_read_file(argv[2], &data, &n))
      success = settings_load(data, n);
  }
  if (!success) {
    console_message(
        "Invalid settings; current profile kept. Use settings help.\n");
    return;
  }
  apply(text, accent);
  console_message(
      "Settings applied. Font scaling is available on framebuffer displays.\n");
}
