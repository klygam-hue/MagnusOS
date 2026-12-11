# MagnusOS

MagnusOS is an experimental operating system kernel written in C, C++, Rust, and assembly. It includes memory management, a terminal, basic device drivers, and partial support for statically linked Linux ELF binaries on x86-64. The build targets are x86-64 BIOS and an experimental ARM64 image for U-Boot.

## Build on Windows

```powershell
.\setup.ps1 -Arm64
.\build.ps1
.\build-arm64.ps1
```

If you only need the x86-64 build, run `setup.ps1` without `-Arm64`. The builds produce `build/MagnusOS.img` and `build/arm64/Image`, respectively.

Version 0.4.1 improves the built-in antivirus. Repeated reads of verified read-only initfs files reuse a cached result. Launches and manual scans always recheck the data. See the [antivirus guide](docs/antivirus.md).

Version 0.4.0 adds an interactive terminal Task Manager with live process and memory metrics, service controls, and confirmation for disruptive actions. Open it with `taskmgr` as an administrator. See the [Task Manager guide](docs/task-manager.md).

The x86-64 build also supports a key-authenticated SSH console gateway, passive Bluetooth LE discovery, and AT controls for LTE and 5G UART modems. See the [connection guide](docs/ssh-radio.md).

Licensed under the [MIT License](LICENSE).
