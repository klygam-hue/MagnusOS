# Kernel architectures

| Build target | Image under build/ | Intended boot environment |
| --- | --- | --- |
| x86_64 | MagnusOS.img | x86-64 with NX and BIOS or Legacy/CSM |
| arm64 | arm64/Image | AArch64 through m1n1 or U-Boot with a compatible device tree |
| armv7 | armv7/kernel7.img | Raspberry Pi 2 with BCM2836 and PL011 UART0 |
| rv32 | rv32/kernel.bin | RV32IMAC in S-mode with OpenSBI at 0x80400000 |
| rv64 | rv64/kernel.bin | RV64IMAC in S-mode with OpenSBI at 0x80200000 |

All five targets share the terminal, account controls, RAM filesystem and antivirus. User Linux ELF execution is available on x86-64. Physical boot testing is pending.

## ARMv7-A

Use supporting Raspberry Pi firmware and a separate test card. Include kernel7.img on the boot partition and use these config.txt settings.

~~~ini
arm_64bit=0
kernel=kernel7.img
kernel_address=0x8000
enable_uart=1
init_uart_clock=48000000
~~~

Use GPIO14/15 UART0 PL011 at 115200 baud, 8N1 with UTF-8. This board port requires the BCM2836 peripheral map, AArch32 ARM state and a disabled MMU. The [Raspberry Pi firmware documentation](https://www.raspberrypi.com/documentation/computers/legacy_config_txt.html) describes the boot and UART options.

## RISC-V

Use kernel.elf with a compatible ELF loader or load kernel.bin at the fixed entry address. Select a single active hart in S-mode with satp = 0 and access to rdtime. Pass the hart ID in a0 and a valid DTB address in a1. Supply a 32-bit /cpus/timebase-frequency property. Reserve 4 MiB of contiguous RAM from the image base and keep firmware and DTB data outside it.

Firmware must provide SBI Debug Console or the legacy SBI character console. Reboot requires SBI System Reset. See the [RISC-V boot conventions](https://docs.kernel.org/arch/riscv/boot.html) and the [SBI console specification](https://docs.riscv.org/reference/sbi/v3.0/ext-debug-console.html).

## Verification

ARMv7 and both RISC-V builds use a single CPU and provide a polling serial terminal. MMU protection, user process execution, networking, audio and display drivers are outside these ports' current scope. Image checks cover ELF class, entry points, segments, raw data, catalogs and ZIP archives. A host test exercises the shared serial kernel loop with simulated UART input and a simulated timer.
