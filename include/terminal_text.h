#ifndef MAGNUS_TERMINAL_TEXT_H
#define MAGNUS_TERMINAL_TEXT_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  uint32_t codepoint, minimum;
  uint8_t remaining;
} TerminalDecoder;
typedef void (*TerminalEmit)(void *context, uint32_t codepoint);
void terminal_decode(TerminalDecoder *state, uint8_t byte, TerminalEmit emit,
                     void *context);
void terminal_flush(TerminalDecoder *state, TerminalEmit emit, void *context);
unsigned terminal_encode(uint32_t codepoint, uint8_t out[4]);
uint8_t terminal_cp866(uint32_t codepoint);
int terminal_patch_font(volatile uint8_t *plane, size_t capacity);
void terminal_load_font(void);
#ifdef __cplusplus
}
#endif
#endif
