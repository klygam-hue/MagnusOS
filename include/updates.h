#ifndef MAGNUS_UPDATES_H
#define MAGNUS_UPDATES_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint16_t major, minor, patch; } ReleaseVersion;
extern const ReleaseVersion magnus_os_version;

enum { UPDATE_MAX_ROWS = 66, UPDATE_CATALOG_SIZE = 8 + UPDATE_MAX_ROWS * 168 };
typedef enum { UPDATE_OS = 1, UPDATE_APP = 3 } UpdateKind;
typedef enum { UPDATE_NO_ENTRY, UPDATE_CURRENT, UPDATE_NEWER, UPDATE_LOCAL_NEWER,
               UPDATE_OTHER_BUILD, UPDATE_UNVERSIONED } UpdateStatus;
typedef enum { UPDATE_NO_SOURCE, UPDATE_READY, UPDATE_OFFLINE, UPDATE_INVALID } UpdateConnection;
typedef struct {
    UpdateKind kind;
    const char *path;
    ReleaseVersion installed, available;
    UpdateStatus status;
} UpdateRow;

/* Перечисляет только компоненты, присутствующие в текущей системе. */
unsigned updates_report(UpdateRow rows[UPDATE_MAX_ROWS]);
UpdateConnection updates_refresh(void);
int updates_loaded(void);
int updates_version_known(ReleaseVersion value);
void updates_format_version(ReleaseVersion value, char out[18]);
void updates_command(unsigned argc, char **argv);
#ifdef __cplusplus
}
#endif
#endif
