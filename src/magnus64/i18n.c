#include "i18n.h"
#include "kernel.h"
/* Язык меняется только явно; исходные команды, файлы и данные не переводятся.
 */
static unsigned russian = 1;
const char *i18n_language(void) { return russian ? "ru" : "en"; }
int i18n_set_language(const char *code) {
  if (!code)
    return 0;
  if (!strcmp(code, "ru")) {
    russian = 1;
    return 1;
  }
  if (!strcmp(code, "en")) {
    russian = 0;
    return 1;
  }
  return 0;
}
const char *i18n_translate(const char *english) {
  if (!english)
    return "";
  if (!russian)
    return english;
  size_t left = 0, right = i18n_catalog_count;
  while (left < right) {
    size_t mid = left + (right - left) / 2;
    int order = strcmp(english, i18n_catalog[mid].english);
    if (!order)
      return i18n_catalog[mid].russian;
    if (order < 0)
      right = mid;
    else
      left = mid + 1;
  }
  return english;
}
void console_message(const char *english) {
  console_write(i18n_translate(english));
}
void i18n_command(unsigned argc, char **argv) {
  if (!argc || !argv)
    return;
  if (argc == 1) {
    console_message("Terminal language: ");
    console_write(i18n_language());
    console_putc('\n');
    return;
  }
  if (argc == 2 && !strcmp(argv[1], "list")) {
    console_write("ru - Русский\nen - English\n");
    return;
  }
  if (argc != 2 || !i18n_set_language(argv[1])) {
    console_message("usage: lang ru|en|list (unknown language leaves the "
                    "current selection unchanged)\n");
    return;
  }
  console_message("Terminal language changed: ");
  console_write(i18n_language());
  console_putc('\n');
}
