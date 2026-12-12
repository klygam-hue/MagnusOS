#ifndef MAGNUS_BOARD_H
#define MAGNUS_BOARD_H
#include "kernel.h"
const char *board_name(void);
unsigned board_setup(const void *tree);
uint64_t board_counter(void);
void board_reset(void);
void board_halt(void) __attribute__((noreturn));
#endif
