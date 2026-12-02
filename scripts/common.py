"""Поиск инструментов: приоритет у локальных копий внутри проекта."""
import os
import json
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parent.parent
TOOLS = ROOT / "tools"
LLVM = TOOLS / "llvm-mingw-20261104-ucrt-x86_64" / "bin"

def executable(name):
    suffix = ".exe" if os.name == "nt" else ""
    candidates = [LLVM / (name + suffix)]
    if name == "rustc":
        manifest = TOOLS / 'rust-compiler.json'
        if manifest.is_file():
            candidates.append(Path(json.loads(manifest.read_text(encoding='utf-8'))['path']))
        candidates += [TOOLS / "cargo/bin/rustc.exe"]
        candidates += sorted((TOOLS / 'rustup/toolchains').glob('*/bin/rustc.exe'), reverse=True)
        candidates += sorted((Path.home() / ".rustup/toolchains").glob("*/bin/rustc.exe"), reverse=True)
    for path in candidates:
        if path.is_file():
            return str(path)
    found = shutil.which(name)
    if found:
        return found
    raise RuntimeError(f"Не найден {name}. Выполните .\\setup.ps1 или установите инструмент в PATH.")

def run(args, **kwargs):
    print("+", subprocess.list2cmdline([str(x) for x in args]), flush=True)
    subprocess.run([str(x) for x in args], cwd=ROOT, check=True, **kwargs)

