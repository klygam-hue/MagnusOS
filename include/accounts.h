#ifndef MAGNUS_ACCOUNTS_H
#define MAGNUS_ACCOUNTS_H
#include <stddef.h>
#include <stdint.h>
#define ACCOUNT_MAX 8u
#define ACCOUNT_NAME_MAX 24u
#define ACCOUNT_SALT_BYTES 16u
#define ACCOUNT_ROUNDS 600000u
/* Reserved COM1 bytes for the SSH gateway session. */
#define ACCOUNT_SERIAL_OPEN 30
#define ACCOUNT_SERIAL_CLOSE 31
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    char name[ACCOUNT_NAME_MAX + 1];
    uint8_t admin, salt[ACCOUNT_SALT_BYTES], verifier[32];
} BootAccount;
extern const BootAccount boot_accounts[];
extern const size_t boot_account_count;
void accounts_start(void);
/* Return nonzero if authentication consumed the input before it reached the shell. */
int accounts_input(int key, int serial);
void accounts_poll(void);
int accounts_ready(void);
int accounts_locked(void);
int accounts_admin(void);
unsigned accounts_id(void);
int accounts_source_allowed(int serial);
void accounts_input_activity(void);
int accounts_idle_due(void);
void accounts_lock(void);
void accounts_logout(void);
void accounts_command(unsigned argc, char **argv);
void accounts_password(void);
void accounts_identity(void);
void accounts_autolock(const char *minutes);
const char *accounts_name(void);
void shell_account_open(void);
void shell_account_erase(unsigned id);
uint64_t platform_auth_nonce(void);
void console_serial_access(int enabled);
void console_secure_clear(void);
#ifdef __cplusplus
}
#endif
#endif
