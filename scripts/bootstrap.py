"""Install portable build tools in tools without administrator privileges."""
import hashlib
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import urllib.request
import zipfile
sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import ROOT, TOOLS, LLVM, executable, run

PACKAGES = {
    'llvm.zip': ('https://github.com/mstorsjo/llvm-mingw/releases/download/20261104/llvm-mingw-20261104-ucrt-x86_64.zip',
                 '552191b5754c49a5a20723276a6fc56541ea1922c4c50b7b669022333fc1b40f'),
}

def download(name, url, expected):
    target = TOOLS / name
    if target.is_file():
        with target.open('rb') as stream:
            if hashlib.file_digest(stream, 'sha256').hexdigest() == expected:
                return target
    print(f'Downloading {name}...', flush=True)
    partial = target.with_suffix(target.suffix + '.part')
    request = urllib.request.Request(url, headers={'User-Agent':'MagnusOS-setup/0.1'})
    with urllib.request.urlopen(request, timeout=90) as response, partial.open('wb') as output:
        shutil.copyfileobj(response, output)
    with partial.open('rb') as stream:
        actual = hashlib.file_digest(stream, 'sha256').hexdigest()
    if actual != expected:
        raise RuntimeError(f'SHA-256 mismatch for {name}: {actual}')
    partial.replace(target)
    return target

def package(name):
    return download(name, *PACKAGES[name])

def rust_setup(target_name="x86_64-unknown-none"):
    try:
        rustc = executable('rustc')
    except RuntimeError:
        # Run rustup with local CARGO_HOME and RUSTUP_HOME and leave PATH intact.
        url = 'https://static.rust-lang.org/rustup/dist/x86_64-pc-windows-msvc/rustup-init.exe'
        expected = urllib.request.urlopen(url+'.sha256', timeout=90).read().decode().split()[0]
        installer = download('rustup-init.exe',url,expected)
        env=os.environ.copy()
        env['CARGO_HOME']=str(TOOLS/'cargo')
        env['RUSTUP_HOME']=str(TOOLS/'rustup')
        run([installer,'-y','--no-modify-path','--profile','minimal','--default-host',
             'x86_64-pc-windows-gnu','--default-toolchain','1.99.1'],env=env)
        rustc = str(TOOLS/'rustup/toolchains/1.99.1-x86_64-pc-windows-gnu/bin/rustc.exe')
    version = subprocess.check_output([rustc,'--version'],text=True).split()[1]
    if not all(c.isdigit() or c == '.' for c in version):
        raise RuntimeError('Automatic target installation requires a stable Rust toolchain')
    sysroot = TOOLS/'rust-sysroot'
    marker = sysroot/'lib/rustlib'/target_name/'version.txt'
    target = sysroot/'lib/rustlib'/target_name/'lib'
    if not (target.is_dir() and marker.is_file() and marker.read_text().strip()==version):
        name = f'rust-std-{version}-{target_name}'
        source = TOOLS/name
        if not source.is_dir():
            url = f'https://static.rust-lang.org/dist/{name}.tar.xz'
            expected = urllib.request.urlopen(url+'.sha256',timeout=90).read().decode().split()[0]
            archive=download(name+'.tar.xz',url,expected)
            with tarfile.open(archive) as stream:
                stream.extractall(TOOLS,filter='data')
        shutil.copytree(source/('rust-std-'+target_name)/'lib',sysroot/'lib',dirs_exist_ok=True)
        marker.write_text(version+'\n',encoding='utf-8')
    (TOOLS/'rust-compiler.json').write_text(json.dumps({'path':rustc,'version':version},indent=2)+'\n',encoding='utf-8')
    print(f'Rust {version}, target {target_name}: ready',flush=True)

def serial_setup():
    for target in ('riscv64imac-unknown-none-elf', 'riscv32imac-unknown-none-elf', 'armv7a-none-eabi'):
        rust_setup(target)
    # Use Clang and its headers from Zig because llvm-mingw lacks the RISC-V backend.
    archive = download('zig-0.14.1.whl',
        'https://files.pythonhosted.org/packages/9d/53/b15661c6f4442c0e1ec1223c17f7a47e5cc108cb171bbdadbc675479582d/ziglang-0.14.1-py3-none-win_amd64.whl',
        'e4f7e089a44d5ce34181853a90cdb8456e63c6640f5d44b844a117055326c375')
    with zipfile.ZipFile(archive) as z:
        z.extractall(TOOLS, [name for name in z.namelist() if name.startswith(
            ('ziglang/zig.exe','ziglang/lib/include/','ziglang/LICENSE'))])

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--arm64',action='store_true',help='Also install the bare-metal ARM64 Rust target')
    parser.add_argument("--all-arch", action="store_true", help="Install targets for all five builds")
    args=parser.parse_args()
    if os.name != 'nt':
        raise RuntimeError('This installer runs on Windows. On Linux, install clang, lld, LLVM, and Rust using your package manager.')
    TOOLS.mkdir(exist_ok=True)
    if not (LLVM/'clang.exe').is_file():
        with zipfile.ZipFile(package('llvm.zip')) as archive:
            archive.extractall(TOOLS)
    rust_setup()
    if args.arm64 or args.all_arch: rust_setup("aarch64-unknown-none-softfloat")
    if args.all_arch: serial_setup()
    for name in ('clang','ld.lld','llvm-objcopy','rustc'):
        print(name+': '+executable(name))
    print('Build tools are ready.')

if __name__=='__main__':
    try: main()
    except Exception as error:
        print(f'Setup failed: {error}',file=sys.stderr)
        sys.exit(1)

