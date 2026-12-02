"""Сборка ELF и загрузочного BIOS-образа без WSL, make и сторонних Python-пакетов."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import ROOT, TOOLS, executable, run
from localization import generate as generate_i18n
from initfs import generate as generate_initfs
from system_settings import generate as generate_settings
from antivirus_catalog import generate as generate_antivirus
from releases import generate_catalog, generate_source as generate_versions, release_versions
from user_profiles import generate as generate_accounts, PROFILE as ACCOUNTS_PROFILE

BUILD = ROOT / "build"

def interrupt_source():
    # Исключения с аппаратным error code не требуют дополнительного push 0.
    errors = {8, 10, 11, 12, 13, 14, 17, 21, 29, 30}
    lines = ['.intel_syntax noprefix', '.text', '.extern interrupt_dispatch']
    for vector in range(256):
        lines += [f'isr_{vector}:']
        if vector not in errors:
            lines += ['push 0']
        lines += [f'push {vector}', 'jmp isr_common']
    regs = 'rax rbx rcx rdx rbp rsi rdi r8 r9 r10 r11 r12 r13 r14 r15'.split()
    lines += ['isr_common:', 'cld'] + [f'push {r}' for r in regs]
    # Сохраняем исходный стек и соблюдаем выравнивание SysV ABI перед call.
    lines += ['mov rdi, rsp', 'mov rbx, rsp', 'and rsp, -16', 'call interrupt_dispatch', 'mov rsp, rbx']
    lines += [f'pop {r}' for r in reversed(regs)]
    lines += ['add rsp, 16', 'iretq', '.section .rodata', '.global isr_table', 'isr_table:']
    lines += [f'.quad isr_{i}' for i in range(256)]
    lines += ['.section .note.GNU-stack,"",@progbits']
    return '\n'.join(lines) + '\n'

def rust_flags(rustc, target="x86_64-unknown-none"):
    # Отдельный sysroot позволяет не менять установленный Rust пользователя.
    sysroot = TOOLS / "rust-sysroot"
    if (sysroot / "lib/rustlib" / target / "lib").is_dir():
        marker = sysroot / 'lib/rustlib' / target / 'version.txt'
        if not marker.is_file(): marker = sysroot / 'version.txt' # Совместимость со старым setup.
        version = subprocess.check_output([rustc, '--version'], text=True).split()[1]
        if not marker.is_file() or marker.read_text().strip() != version:
            raise RuntimeError('Версия локального Rust-target устарела. Выполните .\\setup.ps1.')
        return ['--sysroot', str(sysroot)]
    return []

def build(initfs_manifest=None,settings_path=None,accounts_path=ACCOUNTS_PROFILE, *, hyper_v=False):
    build_dir = BUILD / 'hyper-v' if hyper_v else BUILD
    build_dir.mkdir(parents=True, exist_ok=True)
    clang, linker, objcopy, rustc = [executable(x) for x in ('clang','ld.lld','llvm-objcopy','rustc')]
    generated = build_dir / 'interrupt_stubs.S'
    generated.write_text(interrupt_source(), encoding='utf-8')
    catalog=build_dir/'i18n_catalog.c'
    generate_i18n(catalog)
    antivirus = build_dir/'antivirus_catalog.c'; generate_antivirus(antivirus)
    config=build_dir/'system_config.c'; generate_settings(config,settings_path)
    accounts=build_dir/'boot_accounts.c'; profile_count=generate_accounts(accounts, None if hyper_v else accounts_path)
    flags = ['--target=x86_64-unknown-none-elf', '-ffreestanding', '-fno-builtin',
             '-fno-stack-protector', '-fno-pic', '-fno-pie', '-mno-red-zone',
             '-mgeneral-regs-only', '-mcmodel=small', '-Oz', '-g', '-Wall', '-Wextra', '-Werror',
             '-ffunction-sections', '-fdata-sections',
             '-I', str(ROOT / 'include')]
    if hyper_v:
        flags.append('-DMAGNUS_HYPERV')
    initfs=build_dir/'initfs.c'
    inventory = []
    initfs_count=generate_initfs(initfs,initfs_manifest,inventory=inventory)
    versions = release_versions()
    release_source = build_dir/'release_versions.c'; generate_versions(release_source, versions)
    generate_catalog(build_dir/'updates.muc', 1, versions, inventory)
    sources = [ROOT/'boot/entry.S',ROOT/'boot/video16.S',
               ROOT/'boot/linux_user.S', generated, catalog,initfs,config,accounts,antivirus,release_source]
    sources += sorted((ROOT/'src').rglob('*.c')) + sorted((ROOT/'src').rglob('*.cpp'))
    objects = []
    for index, source in enumerate(sources):
        obj = build_dir / f'{index:02d}_{source.stem}.o'
        extra = []
        if source.suffix == '.c':
            extra = ['-std=c11']
        elif source.suffix == '.cpp':
            extra = ['-std=c++20', '-nostdinc++', '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics', '-fno-use-cxa-atexit']
        source_flags=flags+['-O2'] if source.parent.name == 'screen_render' else flags
        run([clang, *source_flags, *extra, '-c', source, '-o', obj])
        objects.append(obj)
    rustlib = build_dir / 'libmagnus_core.a'
    run([rustc, ROOT/'src/magnus64/rust/lib.rs', '--edition=2021', '--crate-name=magnus_core',
         '--crate-type=staticlib', '--target=x86_64-unknown-none', *rust_flags(rustc),
         '-C', 'panic=abort', '-C', 'opt-level=2', '-C', 'relocation-model=static',
         '-C', 'no-redzone=yes', '-o', rustlib])
    elf, binary = build_dir/'kernel.elf', build_dir/'kernel.bin'
    run([linker, '-m', 'elf_x86_64', '-T', ROOT/'boot/kernel.ld', '--build-id=none', '--gc-sections',
         '-Map', build_dir/'kernel.map', '-o', elf, *objects, rustlib])
    run([objcopy, '-O', 'binary', elf, binary])
    kernel = binary.read_bytes()
    sectors = (len(kernel) + 511) // 512
    if not kernel or sectors > 896:
        raise RuntimeError('Ядро не помещается в область загрузки BIOS 0x10000..0x80000')
    bios_flags = ['-DMAGNUS_HYPERV'] if hyper_v else []
    run([clang, '--target=i386-unknown-none-elf', '-c', '-x', 'assembler-with-cpp',
         f'-DKERNEL_SECTORS={sectors}', *bios_flags,
         ROOT/'boot/bios.S', '-o', build_dir/'bios.o'])
    run([linker, '-m', 'elf_i386', '-Ttext', '0x7c00', '--image-base=0', '--oformat=binary', '-e', '_boot',
         '-o', build_dir/'boot.bin', build_dir/'bios.o'])
    boot = (build_dir/'boot.bin').read_bytes()
    if len(boot) != 512 or boot[510:] != b'\x55\xaa':
        raise RuntimeError('Неверный размер или сигнатура загрузочного сектора')
    image = boot + kernel.ljust(sectors * 512, b'\0')
    image = image.ljust(16 * 1024 * 1024, b'\0')
    (build_dir/'MagnusOS.img').write_bytes(image)
    manifest = {'architecture':'x86_64', 'firmware':'BIOS', 'kernel_bytes':len(kernel),
                'os_version':versions['os'],
                'hardware_boot_tested':False,'linux_cpu_transition_tested':False,
                'linux_abi':'static ELF64 x86_64 subset','initfs_file_count':initfs_count,
                'process_manager':'PID, preemptive scheduling and service control',
                'interface':'Terminal',
                'boot_account_count':profile_count,
                'antivirus':'Built-in SHA-256 signatures, initfs integrity and rejection log',
                'settings_profile_sha256':hashlib.sha256(config.read_bytes()).hexdigest(),
                'kernel_sectors':sectors, 'image_bytes':len(image),
                'image_sha256':hashlib.sha256(image).hexdigest(),
                'clang':subprocess.check_output([clang,'--version'],text=True).splitlines()[0],
                'rustc':subprocess.check_output([rustc,'--version'],text=True).strip()}
    if hyper_v:
        manifest['virtualization_profile'] = 'hyper-v-gen1-vga'
        manifest['serial_console_protocol'] = 1
    (build_dir/'manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+'\n', encoding='utf-8')
    print(f"\nГотово: {build_dir/'MagnusOS.img'}\nЯдро: {len(kernel)} байт, {sectors} секторов.")

if __name__ == '__main__':
    try:
        parser=argparse.ArgumentParser()
        parser.add_argument('--initfs',type=Path,default=ROOT/'packages/initfs.json')
        parser.add_argument('--settings',type=Path,default=ROOT/'config/system.json')
        parser.add_argument('--accounts',type=Path,default=ACCOUNTS_PROFILE)
        parser.add_argument('--hyper-v', action='store_true',
                            help='Образ Hyper-V Gen 1 с VGA и без встроенных аккаунтов')
        args=parser.parse_args()
        build(args.initfs if args.initfs.is_file() else None,args.settings,args.accounts,hyper_v=args.hyper_v)
    except (RuntimeError,ValueError,OSError,subprocess.CalledProcessError) as error:
        print(f'Ошибка сборки: {error}', file=sys.stderr)
        sys.exit(1)

