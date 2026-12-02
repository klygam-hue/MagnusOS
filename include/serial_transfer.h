#ifndef MAGNUS_SERIAL_TRANSFER_H
#define MAGNUS_SERIAL_TRANSFER_H
#include <stddef.h>
#include <stdint.h>
bool serial_receive_blob(uint8_t *data, size_t bytes, const char *ready, const char magic[4]);
void serial_transfer_marker(const char *marker);
#endif
