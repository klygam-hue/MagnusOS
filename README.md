# MagnusOS

MagnusOS is an experimental operating system kernel written in C, C++, Rust, and assembly. It includes a terminal, RAM filesystem, basic device drivers and partial support for statically linked Linux ELF binaries on x86-64. Version 0.5.0 builds for x86-64 BIOS, AArch64, ARMv7-A, RV32IMAC and RV64IMAC. See the [architecture and boot guide](docs/architectures.md).

## Build on Windows

```powershell
.\setup.ps1 -AllArch
.\build-all.ps1
```

Use `.\build-all.ps1 -Target rv64` to build one target. Build outputs are under `build/`. Run `.\tools\python\python.exe tests/serial_checks.py` after building all targets to check the serial ports on the build host.

Sign in as an administrator and enter `kernel status` for diagnostics or `info kernel` for process, service and security operations. See the [administration guide](docs/kernel.md), [antivirus guide](docs/antivirus.md) and [Task Manager guide](docs/task-manager.md).

The x86-64 build also supports a key-authenticated SSH console gateway, passive Bluetooth LE discovery, and AT controls for LTE and 5G UART modems. See the [connection guide](docs/ssh-radio.md).

Licensed under the [MIT License](LICENSE).
