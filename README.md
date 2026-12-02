# MagnusOS

Экспериментальное ядро на C, C++, Rust и ассемблере. Включает управление памятью, терминал, базовые драйверы и частичную совместимость со статическими Linux ELF на x86‑64. Цели сборки — x86‑64 с BIOS и экспериментальный ARM64 Image для U-Boot.

## Сборка на Windows

```powershell
.\setup.ps1 -Arm64
.\build.ps1
.\build-arm64.ps1
```

Для одной сборки x86‑64 достаточно `setup.ps1` без `-Arm64`. Результаты — `build/MagnusOS.img` и `build/arm64/Image`.

Лицензия [MIT](LICENSE).
