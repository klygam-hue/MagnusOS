"""Устанавливает переносимые инструменты в tools; права администратора не нужны."""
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
    print(f'Загрузка {name}...', flush=True)
    partial = target.with_suffix(target.suffix + '.part')
    request = urllib.request.Request(url, headers={'User-Agent':'MagnusOS-setup/0.1'})
    with urllib.request.urlopen(request, timeout=90) as response, partial.open('wb') as output:
        shutil.copyfileobj(response, output)
    with partial.open('rb') as stream:
        actual = hashlib.file_digest(stream, 'sha256').hexdigest()
    if actual != expected:
        raise RuntimeError(f'SHA256 не совпадает для {name}: {actual}')
    partial.replace(target)
    return target

def package(name):
    return download(name, *PACKAGES[name])

def rust_setup(target_name="x86_64-unknown-none"):
    try:
        rustc = executable('rustc')
    except RuntimeError:
        # Rustup запускается с локальными CARGO_HOME/RUSTUP_HOME и без изменения PATH.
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
        raise RuntimeError('Для автоматической установки target необходим стабильный Rust')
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
    print(f'Rust {version}, target {target_name}: готово',flush=True)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--arm64',action='store_true',help='Установить также bare-metal Rust target ARM64')
    args=parser.parse_args()
    if os.name != 'nt':
        raise RuntimeError('Этот установщик предназначен для Windows. На Linux установите clang, lld, llvm и Rust через менеджер пакетов.')
    TOOLS.mkdir(exist_ok=True)
    if not (LLVM/'clang.exe').is_file():
        with zipfile.ZipFile(package('llvm.zip')) as archive:
            archive.extractall(TOOLS)
    rust_setup()
    if args.arm64: rust_setup("aarch64-unknown-none-softfloat")
    for name in ('clang','ld.lld','llvm-objcopy','rustc'):
        print(name+': '+executable(name))
    print('Инструменты сборки готовы.')

if __name__=='__main__':
    try: main()
    except Exception as error:
        print(f'Ошибка подготовки: {error}',file=sys.stderr)
        sys.exit(1)

