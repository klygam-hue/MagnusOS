#include "kernel.h"
namespace {
uint8_t queue[256];
volatile unsigned head, tail;
bool left_shift, right_shift, caps, extended;
bool left_control, right_control;
void enqueue(uint8_t key) {
    unsigned next = (head + 1) & 255;
    if (key && next != tail) { queue[head] = key; head = next; }
}
const char normal[] = "\0\x1b" "1234567890-=\b\tqwertyuiop[]\n\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
const char shifted[] = "\0\x1b" "!@#$%^&*()_+\b\tQWERTYUIOP{}\n\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";
}
/* Only the IRQ1 handler writes to the queue. The kernel loop reads from it. */
extern "C" void keyboard_irq() {
    uint8_t status = inb(0x64);
    if (!(status & 1)) return;
    uint8_t code = inb(0x60);
    if (status & 0x20) return;
    if (code == 0xe0 || code == 0xe1) { extended = true; return; }
    bool was_extended = extended;
    extended = false;
    bool released = (code & 0x80) != 0;
    code &= 0x7f;
    if (code == 29) {
        (was_extended ? right_control : left_control) = !released;
        return;
    }
    if (was_extended) return;
    if (code == 42) { left_shift = !released; return; }
    if (code == 54) { right_shift = !released; return; }
    if (released) return;
    if (code == 58) { caps = !caps; return; }
    if (code >= sizeof(normal) - 1) return;
    char c = (left_shift || right_shift) ? shifted[code] : normal[code];
    if ((left_control || right_control) && code == 46) c = 3;
    if ((left_control || right_control) && code == 22) c = 21;
    if (caps && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) c ^= 32;
    enqueue(static_cast<uint8_t>(c));
}
extern "C" int keyboard_read() {
    if (head == tail) return -1;
    int key = queue[tail]; queue[tail] = 0; tail = (tail + 1) & 255;
    return key;
}

