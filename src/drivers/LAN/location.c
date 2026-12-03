#include "location.h"
/* NMEA RMC: verify the checksum and validity flag. A rejected input
 * clears the previous fix. */
static int hex(char c) {
  return c >= '0' && c <= '9'   ? c - '0'
         : c >= 'A' && c <= 'F' ? c - 'A' + 10
         : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                : -1;
}
static int coordinate(const char *s, size_t n, unsigned degrees, int32_t *out) {
  if (n < degrees + 2 || n > degrees + 9)
    return 0;
  unsigned d = 0, m = 0, fraction = 0, scale = 1;
  for (unsigned i = 0; i < degrees + 2; ++i) {
    if (s[i] < '0' || s[i] > '9')
      return 0;
    if (i < degrees)
      d = d * 10 + (unsigned)(s[i] - '0');
    else
      m = m * 10 + (unsigned)(s[i] - '0');
  }
  if (m >= 60)
    return 0;
  if (n > degrees + 2) {
    if (s[degrees + 2] != '.' || n == degrees + 3)
      return 0;
    for (size_t i = degrees + 3; i < n; ++i) {
      if (s[i] < '0' || s[i] > '9')
        return 0;
      fraction = fraction * 10 + (unsigned)(s[i] - '0');
      scale *= 10;
    }
  }
  uint64_t value = (uint64_t)d * 1000000 +
                   ((uint64_t)m * scale + fraction) * 1000000 / (60 * scale);
  unsigned max = degrees == 2 ? 90 : 180;
  if (d > max || (d == max && (m || fraction)))
    return 0;
  *out = (int32_t)value;
  return 1;
}
int location_parse_rmc(const char *s, size_t n, GeoFix *out) {
  if (!out)
    return 0;
  *out = (GeoFix){0};
  if (!s || n < 12 || n > 120 || s[0] != '$')
    return 0;
  while (n && (s[n - 1] == '\r' || s[n - 1] == '\n'))
    --n;
  if (n < 10 || s[n - 3] != '*' || hex(s[n - 2]) < 0 || hex(s[n - 1]) < 0)
    return 0;
  unsigned checksum = 0;
  for (size_t i = 1; i < n - 3; ++i)
    checksum ^= (unsigned char)s[i];
  if (checksum != (unsigned)(hex(s[n - 2]) * 16 + hex(s[n - 1])))
    return 0;
  const char *field[16] = {0};
  size_t size[16] = {0};
  unsigned fields = 0;
  size_t start = 1;
  for (size_t i = 1; i <= n - 3; ++i)
    if (s[i] == ',' || i == n - 3) {
      if (fields == 16)
        return 0;
      field[fields] = s + start;
      size[fields++] = i - start;
      start = i + 1;
    }
  if (fields < 10 || size[0] != 5 || field[0][0] != 'G' ||
      (field[0][1] != 'P' && field[0][1] != 'N') || field[0][2] != 'R' ||
      field[0][3] != 'M' || field[0][4] != 'C' || size[2] != 1 ||
      field[2][0] != 'A' || size[4] != 1 || size[6] != 1)
    return 0;
  GeoFix fix = {0};
  if (!coordinate(field[3], size[3], 2, &fix.latitude) ||
      !coordinate(field[5], size[5], 3, &fix.longitude))
    return 0;
  if (field[4][0] == 'S')
    fix.latitude = -fix.latitude;
  else if (field[4][0] != 'N')
    return 0;
  if (field[6][0] == 'W')
    fix.longitude = -fix.longitude;
  else if (field[6][0] != 'E')
    return 0;
  fix.valid = 1;
  *out = fix;
  return 1;
}
