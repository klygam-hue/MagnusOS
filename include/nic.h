#ifndef MAGNUS_NIC_H
#define MAGNUS_NIC_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  uint16_t vendor, device, io;
  uint8_t bus, slot, function, revision, kind;
} NicInfo;
int nic_probe(NicInfo *info);
int nic_start(int experimental, uint8_t mac[6]);
void nic_stop(void);
int nic_link(void);
int nic_send(void *context, const uint8_t *data, size_t size);
void nic_poll(void (*receive)(const uint8_t *, size_t));
#ifdef __cplusplus
}
#endif
#endif
