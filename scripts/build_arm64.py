"""Собирает собственное ARM64-ядро: Linux Image для m1n1/U-Boot, без BIOS/QEMU."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from common import ROOT,executable,run
from build import rust_flags
from localization import generate
from arm64_image import validate_elf
from initfs import generate as generate_initfs
from system_settings import generate as generate_settings
from antivirus_catalog import generate as generate_antivirus
from releases import generate_catalog, generate_source as generate_versions, release_versions
from user_profiles import generate as generate_accounts, PROFILE as ACCOUNTS_PROFILE

TARGET='aarch64-unknown-none-softfloat'
def build(initfs_manifest=None,settings_path=None,accounts_path=ACCOUNTS_PROFILE):
    out=ROOT/'build/arm64'; out.mkdir(parents=True,exist_ok=True)
    clang,linker,objcopy,rustc=[executable(x) for x in ('clang','ld.lld','llvm-objcopy','rustc')]
    if not rust_flags(rustc,TARGET):
        targets=subprocess.check_output([rustc,'--print','sysroot'],text=True).strip()
        if not (Path(targets)/'lib/rustlib'/TARGET/'lib').is_dir():
            raise RuntimeError('Нет Rust ARM64 target. Выполните .\\setup.ps1 -Arm64.')
    catalog=out/'i18n_catalog.c'; generate(catalog)
    antivirus=out/'antivirus_catalog.c'; generate_antivirus(antivirus)
    config=out/'system_config.c'; generate_settings(config,settings_path)
    accounts=out/'boot_accounts.c'; profile_count=generate_accounts(accounts,accounts_path)
    inventory=[]
    initfs=out/'initfs.c'; generate_initfs(initfs,initfs_manifest,inventory=inventory)
    shared=['src/compat/elf.c','src/compat/initfs.c','src/compat/process.c','src/compat/commands.cpp',
            'src/settings/settings.c','src/settings/commands.cpp','src/screen_render/fb_console.c',
            'src/screen_render/font.c','src/magnus64/runtime.c','src/magnus64/memory.c','src/magnus64/i18n.c',
            'src/magnus64/process_manager.cpp',
            'src/magnus64/sha256.c','src/security/antivirus.c','src/security/antivirus_cli.cpp','src/security/accounts.cpp',
            'src/screen_render/utf8.c','src/screen_render/cyrillic_font.c','src/screen_render/surface.c',
            'src/screen_render/graphics.c','src/audio/pcm.c','src/apps/terminal/shell.cpp',
            'src/apps/terminal/info.cpp']
    shared+=['src/settings/updates.cpp','src/magnus64/serial_transfer.cpp']
    versions=release_versions()
    release_source=out/'release_versions.c'; generate_versions(release_source,versions)
    generate_catalog(out/'updates.muc',2,versions,inventory)
    sources=[ROOT/'arch/aarch64/entry.S',catalog,initfs,config,accounts,antivirus,release_source]+[ROOT/p for p in shared]
    sources+=sorted((ROOT/'arch/aarch64').glob('*.c'))+sorted((ROOT/'arch/aarch64').glob('*.cpp'))
    flags=['--target=aarch64-unknown-none-elf','-DMAGNUS_ARM64=1','-ffreestanding','-fno-builtin',
           '-fno-stack-protector','-fpie','-fvisibility=hidden','-mgeneral-regs-only','-mstrict-align',
           '-O2','-g','-Wall','-Wextra','-Werror','-ffunction-sections','-fdata-sections','-I',ROOT/'include']
    objects=[]
    for i,source in enumerate(sources):
        obj=out/f'{i:02d}_{source.stem}.o'
        extra=['-std=c11'] if source.suffix=='.c' else ['-std=c++20','-nostdinc++','-fno-exceptions','-fno-rtti','-fno-threadsafe-statics','-fno-use-cxa-atexit'] if source.suffix=='.cpp' else []
        run([clang,*flags,*extra,'-c',source,'-o',obj]); objects.append(obj)
    rustlib=out/'libmagnus_core.a'
    run([rustc,ROOT/'src/magnus64/rust/lib.rs','--edition=2021','--crate-name=magnus_core','--crate-type=staticlib',
         '--target='+TARGET,*rust_flags(rustc,TARGET),'-C','panic=abort','-C','opt-level=2','-C','relocation-model=pic','-o',rustlib])
    elf=out/'kernel.elf'; image=out/'Image'
    run([linker,'-m','aarch64elf','-pie','--no-dynamic-linker','-z','text','-T',ROOT/'arch/aarch64/kernel.ld',
         '--build-id=none','--gc-sections','-Map',out/'kernel.map','-o',elf,*objects,rustlib])
    run([objcopy,'-O','binary',elf,image])
    data=image.read_bytes(); validation=validate_elf(elf,data)
    manifest={'architecture':'aarch64','format':'Linux ARM64 Image','boot_chain':'m1n1 / U-Boot booti',
              'os_version':versions['os'],
              'hardware_boot_tested':False,'emulator_used':False,'linux_elf_execution':False,'kernel_bytes':len(data),**validation,
              'process_manager':'system component inventory and available service control',
              'interface':'Terminal',
              'boot_account_count':profile_count,
              'antivirus':'Built-in SHA-256 signatures, initfs integrity and rejection log',
              'image_sha256':hashlib.sha256(data).hexdigest(),
              'features':['EL1','single CPU','16 KiB MMU','W^X','stack guard','FDT framebuffer','physical UART','RAMFS','ru/en','themes/profiles'],
              'settings_profile_sha256':hashlib.sha256(config.read_bytes()).hexdigest(),
              'missing_drivers':['Apple AIC/SMP','USB keyboard/trackpad','Ethernet/Wi-Fi/SIM','Apple audio','GPU acceleration','NVMe/APFS','power/reset'],
              'clang':subprocess.check_output([clang,'--version'],text=True).splitlines()[0],
              'rustc':subprocess.check_output([rustc,'--version'],text=True).strip()}
    (out/'manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print(f'Готов ARM64 Image: {image}\nФайл: {len(data)} байт; резерв ядра: {validation["reserved_bytes"]} байт.')
    print('Экспериментальный порт. Для загрузки нужны U-Boot и дерево устройств.')

if __name__=='__main__':
    try:
        parser=argparse.ArgumentParser()
        parser.add_argument('--initfs',type=Path,default=ROOT/'packages/initfs.json')
        parser.add_argument('--settings',type=Path,default=ROOT/'config/system.json')
        parser.add_argument('--accounts',type=Path,default=ACCOUNTS_PROFILE)
        args=parser.parse_args()
        build(args.initfs if args.initfs.is_file() else None,args.settings,args.accounts)
    except (RuntimeError,ValueError,OSError,subprocess.CalledProcessError) as error:
        print('Ошибка ARM64-сборки: '+str(error),file=sys.stderr); sys.exit(1)
