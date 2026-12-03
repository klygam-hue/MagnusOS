#ifndef MAGNUS_ARM64_MMU_H
#define MAGNUS_ARM64_MMU_H
#include <stdint.h>
#include <stddef.h>
#define ARM_PAGE 16384ull
#define ARM_TABLES 24
#define ARM_RO (1ull<<7)
#define ARM_XN ((1ull<<53)|(1ull<<54))
#define ARM_NORMAL (3ull<<8)
#define ARM_DEVICE (1ull<<2)
#define ARM_NOCACHE ((2ull<<2)|(3ull<<8))
/* The caller must align the structure to a 16 KiB boundary. */
typedef struct { uint64_t table[ARM_TABLES][2048]; unsigned used; } ArmPageMap;
void arm_map_init(ArmPageMap *map);
int arm_map_range(ArmPageMap *map,uint64_t address,uint64_t bytes,uint64_t flags);
uint64_t arm_map_lookup(const ArmPageMap *map,uint64_t address);
#endif
