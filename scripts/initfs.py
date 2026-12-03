"""Embed validated Linux files in the read-only initfs during the kernel build."""
import hashlib
import json
from pathlib import Path
from antivirus_catalog import c_digest, deny_reason, rules
from releases import release_versions, version
ROOT=Path(__file__).resolve().parent.parent
MAX_BYTES=192*1024

def load_entries(manifest, include_versions=False):
    root=Path(manifest).resolve().parent
    entries=json.loads(Path(manifest).read_text(encoding='utf-8'))
    result=[]; paths=set(); total=0; catalog=rules()
    if not isinstance(entries,list) or len(entries)>64: raise ValueError('Initfs contains more than 64 files')
    for entry in entries:
        path=entry['path']; source=(root/entry['source']).resolve()
        if not isinstance(path,str) or not path.startswith('/') or len(path)>127 or any(ord(c)<33 or ord(c)>126 for c in path):
            raise ValueError('Invalid initfs filename')
        parts=path.split('/')[1:]
        if not parts or any(part in ('','..','.') for part in parts) or path in paths:
            raise ValueError('Non-normalized or duplicate initfs path')
        if source.stat().st_size>MAX_BYTES-total: raise ValueError('Initfs exceeds 192 KiB')
        data=source.read_bytes(); total+=len(data)
        if total>MAX_BYTES: raise ValueError('Initfs exceeds the 192 KiB BIOS build limit')
        if reason := deny_reason(data, catalog): raise ValueError(f'Antivirus rejected {path}: {reason}')
        ver=version(entry['version']) if 'version' in entry else (0,0,0)
        paths.add(path); result.append((path,data,ver) if include_versions else (path,data))
    return result

def generate(destination,manifest=None,defaults=(),inventory=None):
    apps=release_versions()['apps']
    entries=[(path, data, version(apps[path]) if path in apps else (0,0,0)) for path,data in defaults]
    if manifest: entries+=load_entries(manifest, include_versions=True)
    names=[p for p,_,_ in entries]
    if len(entries)>64 or len(set(names))!=len(names) or sum(len(d) for _,d,_ in entries)>MAX_BYTES: raise ValueError('Conflicting entries or initfs limit exceeded')
    lines=['#include "linux_compat.h"']
    for i,(_,data,_) in enumerate(entries):
        values=','.join(str(byte) for byte in data) or '0'
        lines.append(f'static const uint8_t data_{i}[] = {{{values}}};')
    lines.append('const InitFile init_files[] = {')
    for i,(path,data,ver) in enumerate(entries):
        lines.append('{'+json.dumps(path)+f',data_{i},{len(data)},'+c_digest(hashlib.sha256(data).digest())
                     + ',{' + ','.join(map(str,ver)) + '}},')
    if not entries: lines.append('{0,0,0,{0},{0}},')
    lines+=['};',f'const size_t init_file_count = {len(entries)};','']
    Path(destination).write_text('\n'.join(lines),encoding='utf-8')
    if inventory is not None:
        inventory.extend(entries)
    return len(entries)
