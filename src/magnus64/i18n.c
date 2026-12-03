#include "i18n.h"
#include "kernel.h"

void console_message(const char *english) {
  console_write(english ? english : "");
}

void i18n_command(unsigned argc, char **argv) {
  if (!argc || !argv)
    return;
  if (argc == 1 || (argc == 2 && !strcmp(argv[1], "en"))) {
    console_write("Terminal language: en\n");
  } else if (argc == 2 && !strcmp(argv[1], "list")) {
    console_write("en - English\n");
  } else {
    console_write("usage: lang en|list\n");
  }
}
