"""Build the ARMv7 and RISC-V kernels with a serial terminal."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import antivirus_catalog
from build import rust_flags
from common import ROOT, TOOLS, executable
import initfs
import releases
import system_settings
import user_profiles

# Catalog ID, load address, Rust target, architecture directory and Clang flags.
TARGETS = {
    'rv64': (3, 0x80200000, 'riscv64imac-unknown-none-elf', 'riscv',
             ['--target=riscv64-unknown-none-elf', '-march=rv64imac_zicsr', '-mabi=lp64', '-mcmodel=medany']),
    'rv32': (4, 0x80400000, 'riscv32imac-unknown-none-elf', 'riscv',
             ['--target=riscv32-unknown-none-elf', '-march=rv32imac_zicsr', '-mabi=ilp32', '-mcmodel=medany']),
    'armv7': (5, 0x8000, 'armv7a-none-eabi', 'armv7',
              ['--target=armv7a-none-eabi', '-mcpu=cortex-a7', '-marm', '-mfloat-abi=soft', '-mno-unaligned-access']),
}
COMMON = """
src/compat/elf.c src/compat/initfs.c src/compat/commands.cpp
src/settings/settings.c src/settings/commands.cpp src/settings/updates.cpp
src/magnus64/runtime.c src/magnus64/memory.c src/magnus64/i18n.c src/magnus64/sha256.c
src/magnus64/process_manager.cpp src/magnus64/serial_transfer.cpp
src/security/accounts.cpp src/security/antivirus.c src/security/antivirus_cli.cpp
src/screen_render/utf8.c src/screen_render/surface.c src/screen_render/graphics.c src/audio/pcm.c
src/apps/terminal/shell.cpp src/apps/terminal/info.cpp
arch/serial/kernel.c arch/serial/capabilities.c
""".split()


def build(name):
    number, base, rust_target, family, machine = TARGETS[name]
    out = ROOT/'build'/name
    out.mkdir(parents=True, exist_ok=True)
    compiler = [executable('clang')]
    if family == 'riscv' and os.name == 'nt':
        zig = TOOLS/'ziglang'
        compiler = [zig/'zig.exe', 'clang', '-isystem', zig/'lib/include']
    rustc = executable('rustc')
    versions = releases.release_versions()
    inventory = []
    manifest = ROOT/'packages/initfs.json'
    antivirus_catalog.generate(out/'antivirus_catalog.c')
    system_settings.generate(out/'config.c', ROOT/'config/system.json')
    user_profiles.generate(out/'accounts.c', user_profiles.PROFILE)
    initfs.generate(out/'initfs.c', manifest if manifest.is_file() else None, inventory=inventory)
    releases.generate_source(out/'versions.c', versions)
    releases.generate_catalog(out/'updates.muc', number, versions, inventory)
    sources = [ROOT/'arch'/family/'entry.S', ROOT/'arch'/family/'board.c']
    if family == 'riscv':
        sources.append(ROOT/'arch/aarch64/fdt.c')
    sources += [ROOT/p for p in COMMON]
    sources += [out/(p+'.c') for p in ('antivirus_catalog','config','accounts','initfs','versions')]
    flags = [*machine, f'-DMAGNUS_SERIAL_PORT={number}', '-ffreestanding', '-fno-builtin',
             '-fno-stack-protector', '-fno-pic', '-fno-pie', '-O2', '-Wall', '-Wextra', '-Werror',
             '-ffunction-sections', '-fdata-sections', '-I', ROOT/'include', '-I', ROOT/'arch/serial']
    objects = []
    for i, source in enumerate(sources):
        obj = out/f'{i}_{source.stem}.o'
        extra = []
        if source.suffix == '.c':
            extra = ['-std=c11']
        elif source.suffix == '.cpp':
            extra = ['-std=c++20', '-nostdinc++', '-fno-exceptions', '-fno-rtti',
                     '-fno-threadsafe-statics', '-fno-use-cxa-atexit']
        subprocess.run([*compiler, *flags, *extra, '-c', source, '-o', obj], check=True)
        objects.append(obj)
    lib = out/'libmagnus_core.a'
    subprocess.run([rustc, ROOT/'src/magnus64/rust/lib.rs', '--edition=2021', '--crate-name=magnus_core',
                    '--crate-type=staticlib', '--target='+rust_target, *rust_flags(rustc, rust_target),
                    '-C', 'panic=abort', '-C', 'opt-level=2', '-C', 'relocation-model=static', '-o', lib], check=True)
    elf = out/'kernel.elf'
    image = out/('kernel7.img' if family == 'armv7' else 'kernel.bin')
    subprocess.run([executable('ld.lld'), '--defsym=LOAD_BASE='+hex(base), '--gc-sections',
                    '--build-id=none', '-T', ROOT/'arch/serial/kernel.ld', '-Map', out/'kernel.map',
                    '-o', elf, *objects, lib], check=True)
    subprocess.run([executable('llvm-objcopy'), '-O', 'binary', elf, image], check=True)
    hashes = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in [elf, image, out/'updates.muc']}
    info = dict(architecture=name, target=rust_target, version=versions['os'], entry=hex(base),
                reserve_bytes=4194304, sha256=hashes, hardware_boot_tested=False,
                console='SBI' if family == 'riscv' else 'PL011 115200 8N1', mmu=False, linux_execution=False)
    (out/'manifest.json').write_text(json.dumps(info, indent=2)+'\n', encoding='utf-8')
    with zipfile.ZipFile(ROOT/'build'/f'MagnusOS-{name.upper()}.zip','w',zipfile.ZIP_DEFLATED) as z:
        for p in [elf, image, out/'updates.muc', out/'manifest.json', ROOT/'docs/architectures.md', ROOT/'docs/kernel.md']:
            z.write(p,p.name)
    print(f'{name}: {image} ({image.stat().st_size} bytes), entry {base:#x}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('target', choices=[*TARGETS, 'all'], default='all', nargs='?')
    target = parser.parse_args().target
    for name in TARGETS if target == 'all' else [target]:
        build(name)
