#ifndef MAGNUS_RADIO_UART_H
#define MAGNUS_RADIO_UART_H
#include <stddef.h>
#include <stdint.h>

enum class RadioPort { Modem, Bluetooth };
constexpr int radio_uart_empty = -1;
constexpr int radio_uart_fault = -2;
bool radio_uart_open(RadioPort port, bool rts_cts);
void radio_uart_close(RadioPort port);
bool radio_uart_write(RadioPort port, const uint8_t *bytes, size_t count);
int radio_uart_read(RadioPort port);
void radio_uart_irq(RadioPort port);
#endif
