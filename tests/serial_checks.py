"""Validate the serial target images and test their shared kernel loop on the host."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent/'scripts'))
from build_serial import COMMON, TARGETS
from common import ROOT, executable
from releases import release_versions
import user_profiles


def verify(name):
    directory = ROOT/'build'/name
    number, base, rust, family, _ = TARGETS[name]
    image_name = 'kernel7.img' if family == 'armv7' else 'kernel.bin'
    elf = (directory/'kernel.elf').read_bytes()
    image = (directory/image_name).read_bytes()
    rv64 = name == 'rv64'
    assert elf[:7] == b'\x7fELF'+bytes((2 if rv64 else 1, 1, 1))
    assert struct.unpack_from('<HH', elf, 16) == (2, 40 if family == 'armv7' else 243)
    entry, ph = struct.unpack_from('<QQ' if rv64 else '<II', elf, 24)
    stride, count = struct.unpack_from('<HH', elf, 54 if rv64 else 42)
    assert entry == base and stride == (56 if rv64 else 32)
    segments = []
    end = base
    last_file_end = 0
    for i in range(count):
        pos = ph+i*stride
        if rv64:
            kind, flags, offset, addr, phys, size, mem, align = struct.unpack_from('<II6Q', elf, pos)
        else:
            kind, offset, addr, phys, size, mem, flags, align = struct.unpack_from('<8I', elf, pos)
        assert kind not in (2, 3)
        if kind != 1:
            continue
        assert addr == phys and end <= addr and addr % align == offset % align
        assert size <= mem and offset+size <= len(elf) and addr+mem <= base+4194304
        if not segments:
            assert addr == base and size > 32
        assert elf[offset:offset+size] == image[addr-base:addr-base+size]
        segments.append(flags)
        last_file_end = addr-base+size
        end = addr+mem
    assert segments == [5,4,6] and last_file_end == len(image) and end >= base+len(image)+1048576
    assert (directory/'updates.muc').read_bytes()[:5] == b'MUC1'+bytes([number])
    with zipfile.ZipFile(ROOT/'build'/f'MagnusOS-{name.upper()}.zip') as z:
        assert z.testzip() is None
        info = json.loads(z.read('manifest.json'))
        assert info['target'] == rust and info['version'] == release_versions()['os']
        assert not info['hardware_boot_tested'] and int(info['entry'], 16) == entry
        for file in ('kernel.elf', image_name, 'updates.muc'):
            assert (directory/file).read_bytes() == z.read(file)
            assert hashlib.sha256(z.read(file)).hexdigest() == info['sha256'][file]
    print(f'PASS: {name} ELF, entry, segments, raw data, catalog and ZIP')


def host_test():
    out = ROOT/'build/serial-host'
    out.mkdir(exist_ok=True)
    user_profiles.generate(out/'test_accounts.c', None)
    sources = [ROOT/p for p in COMMON if p != 'src/magnus64/runtime.c']
    sources += [ROOT/'build/rv64'/(p+'.c') for p in ('antivirus_catalog','config','initfs','versions')]
    sources += [ROOT/'tests/serial_host.c', out/'test_accounts.c']
    flags = ['-O2','-Wall','-Wextra','-Werror','-DMAGNUS_SERIAL_PORT=3','-I',ROOT/'include','-I',ROOT/'arch/serial']
    objects = []
    for i,src in enumerate(sources):
        obj = out/f'{i}.o'
        std = '-std=c11' if src.suffix == '.c' else '-std=c++20'
        subprocess.run([executable('clang'),*flags,std,'-c',src,'-o',obj], check=True)
        objects.append(obj)
    rust = out/'rust.a'
    subprocess.run([executable('rustc'), ROOT/'src/magnus64/rust/lib.rs', '--edition=2021',
                    '--crate-type=staticlib', '-C','panic=abort','-C','opt-level=2','-o',rust], check=True)
    binary = out/'serial-tests.exe'
    subprocess.run([executable('clang++'),*objects,rust,'-static','-o',binary],check=True)
    subprocess.run([binary],check=True,timeout=60)


if __name__ == '__main__':
    for target in TARGETS:
        verify(target)
    host_test()
