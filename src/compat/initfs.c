#include "kernel.h"
#include "linux_compat.h"
const InitFile *initfs_find(const char *path) {
    if (!path) {
        return 0;
    }
    for (size_t i = 0; i < init_file_count; ++i) {
        if (!strcmp(path, init_files[i].path)) {
            return &init_files[i];
        }
    }
    return 0;
}
