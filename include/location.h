#ifndef MAGNUS_LOCATION_H
#define MAGNUS_LOCATION_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Целочисленные градусы * 1 000 000. Данные не передаются в интернет. */
typedef struct {
  int32_t latitude, longitude;
  uint8_t valid;
} GeoFix;
int location_parse_rmc(const char *sentence, size_t len, GeoFix *out);
void mobile_poll(void);
void mobile_command(unsigned argc, char **argv);
void location_command(unsigned argc, char **argv);
#ifdef __cplusplus
}
#endif
#endif
