/* Exercise serial_kernel using a simulated UART and clock on the build host. */
#include "board.h"
#include "antivirus.h"
#include "accounts.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void serial_kernel(const void *tree);
void rust_eh_personality(void) { abort(); }
static uint64_t counter;
static char output[32768];
static unsigned used, offset;
static const char script[] =
    "serial test account 0\rserial test account 0\rlang en\r"
    "kernel check\rkernel services\rkernel status\r"
    "av off initfs\rconfirm 1\rav on\rfault ro\r"
    "write note 'sample file'\rcat note\r"
    "kernel shutdown\rconfirm 2\r";
const char *board_name(void) { return "test board"; }
unsigned board_setup(const void *tree) { assert(!tree); return 1000000; }
uint64_t board_counter(void) { return counter += 100; }
int serial_read(void) {
    assert(offset < sizeof(script)-1);
    return script[offset++];
}
void serial_write_byte(uint8_t c) {
    assert(used+1 < sizeof(output));
    output[used++] = (char)c;
}
void board_reset(void) { abort(); }
void board_halt(void) {
    assert(offset == sizeof(script)-1 && accounts_admin());
    assert(!strstr(output, "serial test account"));
    assert(strstr(output, "SELFTEST PASS") && strstr(output, "self-test passed"));
    assert(strstr(output, "network  unavailable") && strstr(output, "antivirus  active"));
    assert(strstr(output, "ramfs=on  initfs=off  exec=on") && av_enabled() == AV_ALL);
    assert(strstr(output, "Fault probes require a protected MMU port."));
    assert(strstr(output, "\r\nsample file\r\n"));
    assert(strstr(output, "System halted."));
    puts("PASS: serial kernel main loop, first login, shell, AV, RAMFS, halt");
    exit(0);
}
int main(void) {
    serial_kernel(NULL);
    return 1;
}
