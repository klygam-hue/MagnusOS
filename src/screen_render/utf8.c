#include "terminal_text.h"
static void emit_valid(TerminalEmit emit, void *context, uint32_t n) {
  if (emit)
    emit(context, n);
}
void terminal_decode(TerminalDecoder *s, uint8_t c, TerminalEmit emit,
                     void *context) {
  if (!s)
    return;
  if (s->remaining) {
    if ((c & 0xc0) == 0x80) {
      s->codepoint = (s->codepoint << 6) | (c & 63);
      if (--s->remaining == 0) {
        uint32_t n = s->codepoint;
        emit_valid(emit, context,
                   n < s->minimum || n > 0x10ffff ||
                           (n >= 0xd800 && n <= 0xdfff)
                       ? 0xfffd
                       : n);
        s->codepoint = s->minimum = 0;
      }
      return;
    }
    *s = (TerminalDecoder){0};
    emit_valid(emit, context, 0xfffd);
  }
  if (c < 128) {
    emit_valid(emit, context, c);
    return;
  }
  if (c >= 0xc2 && c <= 0xdf) {
    s->remaining = 1;
    s->codepoint = c & 31;
    s->minimum = 0x80;
  } else if (c >= 0xe0 && c <= 0xef) {
    s->remaining = 2;
    s->codepoint = c & 15;
    s->minimum = 0x800;
  } else if (c >= 0xf0 && c <= 0xf4) {
    s->remaining = 3;
    s->codepoint = c & 7;
    s->minimum = 0x10000;
  } else
    emit_valid(emit, context, 0xfffd);
}
void terminal_flush(TerminalDecoder *s, TerminalEmit emit, void *context) {
  if (!s)
    return;
  if (s->remaining)
    emit_valid(emit, context, 0xfffd);
  *s = (TerminalDecoder){0};
}
unsigned terminal_encode(uint32_t n, uint8_t out[4]) {
  if (!out)
    return 0;
  if (n > 0x10ffff || (n >= 0xd800 && n <= 0xdfff))
    n = 0xfffd;
  if (n < 128) {
    out[0] = (uint8_t)n;
    return 1;
  }
  if (n < 0x800) {
    out[0] = (uint8_t)(0xc0 | (n >> 6));
    out[1] = (uint8_t)(0x80 | (n & 63));
    return 2;
  }
  if (n < 0x10000) {
    out[0] = (uint8_t)(0xe0 | (n >> 12));
    out[1] = (uint8_t)(0x80 | (n >> 6 & 63));
    out[2] = (uint8_t)(0x80 | (n & 63));
    return 3;
  }
  out[0] = (uint8_t)(0xf0 | (n >> 18));
  out[1] = (uint8_t)(0x80 | (n >> 12 & 63));
  out[2] = (uint8_t)(0x80 | (n >> 6 & 63));
  out[3] = (uint8_t)(0x80 | (n & 63));
  return 4;
}
uint8_t terminal_cp866(uint32_t n) {
  if (n >= 32 && n < 127)
    return (uint8_t)n;
  if (n >= 0x410 && n <= 0x42f)
    return (uint8_t)(n - 0x410 + 0x80);
  if (n >= 0x430 && n <= 0x43f)
    return (uint8_t)(n - 0x430 + 0xa0);
  if (n >= 0x440 && n <= 0x44f)
    return (uint8_t)(n - 0x440 + 0xe0);
  if (n == 0x401)
    return 0xf0;
  if (n == 0x451)
    return 0xf1;
  if (n == 0xa0)
    return ' ';
  if (n == 0xab || n == 0xbb)
    return '"';
  if (n == 0x2013 || n == 0x2014)
    return '-';
  return '?';
}
