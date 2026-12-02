#include "settings.h"
#include "kernel.h"
#include "terminal_text.h"
static SystemSettings current;
static int initialized;
static const SystemTheme *find_theme(const char *name) {
  for (size_t i = 0; i < system_theme_count; ++i)
    if (!strcmp(name, system_themes[i].name))
      return &system_themes[i];
  return 0;
}
static void theme_apply(SystemSettings *s, const SystemTheme *theme) {
  memcpy(s->palette, theme->palette, sizeof(s->palette));
  memset(s->theme, 0, sizeof(s->theme));
  memcpy(s->theme, theme->name, strlen(theme->name) + 1);
  s->foreground = theme->foreground;
  s->background = theme->background;
  s->accent = theme->accent;
}
void settings_reset(void) {
  memset(&current, 0, sizeof(current));
  theme_apply(&current, &system_themes[0]);
  memcpy(current.prompt, "magnus> ", 9);
  memcpy(current.language, "ru", 3);
  current.welcome = 1;
  initialized = 1;
}
const SystemSettings *settings_get(void) {
  if (!initialized)
    settings_reset();
  return &current;
}
uint8_t settings_text_color(void) {
  const SystemSettings *s = settings_get();
  return s->foreground | (s->background << 4);
}
uint8_t settings_accent_color(void) {
  const SystemSettings *s = settings_get();
  return s->accent | (s->background << 4);
}
static int number(const char *text, unsigned max, unsigned *out) {
  if (!*text)
    return 0;
  unsigned value = 0;
  for (size_t i = 0; text[i]; ++i) {
    if (text[i] < '0' || text[i] > '9')
      return 0;
    unsigned digit = (unsigned)(text[i] - '0');
    if (digit > max || value > (max - digit) / 10)
      return 0;
    value = value * 10 + digit;
  }
  if (value > max)
    return 0;
  *out = value;
  return 1;
}
static void validate_point(void *context, uint32_t point) {
  if (point == 0xfffd || point < 32 || (point >= 127 && point < 160))
    *(int *)context = 0;
}
static int valid_prompt(const char *value) {
  size_t n = strlen(value);
  if (!n || n >= 48)
    return 0;
  TerminalDecoder decoder = {0};
  int valid = 1;
  for (size_t i = 0; i < n; ++i)
    terminal_decode(&decoder, (uint8_t)value[i], validate_point, &valid);
  terminal_flush(&decoder, validate_point, &valid);
  return valid;
}
static int assign(SystemSettings *s, const char *key, const char *value) {
  unsigned n;
  if (!strcmp(key, "theme")) {
    const SystemTheme *theme = find_theme(value);
    if (!theme)
      return 0;
    theme_apply(s, theme);
    return 1;
  }
  if (!strcmp(key, "foreground") || !strcmp(key, "background") ||
      !strcmp(key, "accent")) {
    if (!number(value, 15, &n))
      return 0;
    if (!strcmp(key, "foreground"))
      s->foreground = (uint8_t)n;
    else if (!strcmp(key, "background"))
      s->background = (uint8_t)n;
    else
      s->accent = (uint8_t)n;
    return 1;
  }
  if (!strcmp(key, "scale")) {
    if (!number(value, 3, &n))
      return 0;
    s->scale = (uint8_t)n;
    return 1;
  }
  if (!strcmp(key, "welcome")) {
    if (strcmp(value, "on") && strcmp(value, "off"))
      return 0;
    s->welcome = !strcmp(value, "on");
    return 1;
  }
  if (!strcmp(key, "language")) {
    if (strcmp(value, "ru") && strcmp(value, "en"))
      return 0;
    memcpy(s->language, value, 3);
    return 1;
  }
  if (!strcmp(key, "prompt")) {
    if (!valid_prompt(value))
      return 0;
    memset(s->prompt, 0, sizeof(s->prompt));
    memcpy(s->prompt, value, strlen(value) + 1);
    return 1;
  }
  if (strlen(key) > 7 && !memcmp(key, "palette", 7)) {
    if (!number(key + 7, 15, &n) || strlen(value) != 6)
      return 0;
    uint32_t color = 0;
    for (unsigned i = 0; i < 6; ++i) {
      unsigned char c = (unsigned char)value[i];
      unsigned v;
      if (c >= '0' && c <= '9')
        v = c - '0';
      else if (c >= 'a' && c <= 'f')
        v = c - 'a' + 10;
      else if (c >= 'A' && c <= 'F')
        v = c - 'A' + 10;
      else
        return 0;
      color = (color << 4) | v;
    }
    s->palette[n] = color;
    return 1;
  }
  return 0;
}
int settings_set(const char *key, const char *value) {
  if (!key || !value)
    return 0;
  SystemSettings candidate = *settings_get();
  if (!assign(&candidate, key, value))
    return 0;
  current = candidate;
  return 1;
}
typedef struct {
  char key[24], value[64];
} Property;
int settings_load(const void *data, size_t bytes) {
  /* Разбор идёт в локальную копию: повреждённый профиль не меняет настройки. */
  if (!data || !bytes || bytes > 1536)
    return 0;
  const char *input = data;
  Property properties[28];
  unsigned count = 0;
  for (size_t p = 0; p < bytes;) {
    size_t end = p;
    while (end < bytes && input[end] != '\n')
      ++end;
    size_t length = end - p;
    if (length && input[p + length - 1] == '\r')
      --length;
    if (!length) {
      p = end + 1;
      continue;
    }
    if (count == 28)
      return 0;
    size_t equal = 0;
    while (equal < length && input[p + equal] != '=')
      ++equal;
    if (!equal || equal >= sizeof(properties[count].key) || equal == length ||
        length - equal - 1 >= sizeof(properties[count].value))
      return 0;
    Property *item = &properties[count];
    memcpy(item->key, input + p, equal);
    item->key[equal] = 0;
    memcpy(item->value, input + p + equal + 1, length - equal - 1);
    item->value[length - equal - 1] = 0;
    for (size_t i = p; i < end; ++i)
      if (!input[i])
        return 0;
    for (unsigned i = 0; i < count; ++i)
      if (!strcmp(properties[i].key, item->key))
        return 0;
    ++count;
    p = end + 1;
  }
  SystemSettings candidate = *settings_get();
  int version = 0;
  for (unsigned i = 0; i < count; ++i) {
    if (!strcmp(properties[i].key, "version")) {
      if (strcmp(properties[i].value, "1"))
        return 0;
      version = 1;
    }
    if (!strcmp(properties[i].key, "theme") &&
        !assign(&candidate, "theme", properties[i].value))
      return 0;
  }
  if (!version)
    return 0;
  for (unsigned i = 0; i < count; ++i)
    if (strcmp(properties[i].key, "version") &&
        strcmp(properties[i].key, "theme") &&
        !assign(&candidate, properties[i].key, properties[i].value))
      return 0;
  current = candidate;
  return 1;
}
static int append(char *out, size_t cap, size_t *used, const char *text) {
  size_t n = strlen(text);
  if (*used >= cap || n >= cap - *used)
    return 0;
  memcpy(out + *used, text, n);
  *used += n;
  out[*used] = 0;
  return 1;
}
void settings_set_profile(const SystemSettings *profile) { current = *profile; }

size_t settings_export(char *out, size_t cap) {
  if (!out || !cap)
    return 0;
  const SystemSettings *s = settings_get();
  size_t used = 0;
  out[0] = 0;
  if (!append(out, cap, &used, "version=1\ntheme=") ||
      !append(out, cap, &used, s->theme))
    return 0;
  const char *keys[] = {
      "\nforeground=", "\nbackground=", "\naccent=", "\nscale="};
  unsigned values[] = {s->foreground, s->background, s->accent, s->scale};
  for (unsigned i = 0; i < 4; ++i) {
    char value[3];
    unsigned n = values[i], p = 0;
    if (n >= 10)
      value[p++] = '1';
    value[p++] = (char)('0' + n % 10);
    value[p] = 0;
    if (!append(out, cap, &used, keys[i]) || !append(out, cap, &used, value))
      return 0;
  }
  if (!append(out, cap, &used,
              s->welcome ? "\nwelcome=on\nlanguage="
                         : "\nwelcome=off\nlanguage=") ||
      !append(out, cap, &used, s->language) ||
      !append(out, cap, &used, "\nprompt=") ||
      !append(out, cap, &used, s->prompt))
    return 0;
  for (unsigned i = 0; i < 16; ++i) {
    char key[16], value[7];
    memcpy(key, "\npalette", 8);
    unsigned p = 8;
    if (i >= 10)
      key[p++] = '1';
    key[p++] = (char)('0' + i % 10);
    key[p++] = '=';
    key[p] = 0;
    for (unsigned j = 0; j < 6; ++j)
      value[j] = "0123456789ABCDEF"[(s->palette[i] >> (20 - j * 4)) & 15];
    value[6] = 0;
    if (!append(out, cap, &used, key) || !append(out, cap, &used, value))
      return 0;
  }
  return append(out, cap, &used, "\n") ? used : 0;
}
