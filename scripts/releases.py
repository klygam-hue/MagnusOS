"""Manage component versions and generate the binary MagnusOS update catalog."""
import hashlib
import json
from pathlib import Path
import re
import struct

ROOT = Path(__file__).resolve().parent.parent
HEADER = struct.Struct('<4sBBH')
RECORD = struct.Struct('<BBHHH32s128s')
LIMIT = 66
CATALOG_SIZE = HEADER.size + LIMIT * RECORD.size


def version(text):
    if not isinstance(text, str) or not re.fullmatch(r'\d{1,5}\.\d{1,5}\.\d{1,5}', text, re.ASCII):
        raise ValueError('Use the version format 1.2.3')
    result = tuple(map(int, text.split('.')))
    if max(result) > 65535 or not any(result):
        raise ValueError('The version must be between 0.0.1 and 65535.65535.65535')
    return result


def release_versions():
    return json.loads((ROOT / 'config/releases.json').read_text(encoding='utf-8'))


def generate_source(path, versions):
    number = ','.join(map(str, version(versions['os'])))
    Path(path).write_text('#include "updates.h"\n'
                         f'const ReleaseVersion magnus_os_version = {{{number}}};\n',
                         encoding='ascii')


def generate_catalog(destination, architecture, versions, entries):
    records = [RECORD.pack(1, 0, *version(versions['os']), bytes(32), b'')]
    for path, data, ver in entries:
        if data.startswith(b'\x7fELF'):
            records.append(RECORD.pack(3, 0, *ver, hashlib.sha256(data).digest(), path.encode('ascii')))
    if len(records) > LIMIT:
        raise ValueError('The catalog contains too many programs')
    data = HEADER.pack(b'MUC1', architecture, 0, len(records)) + b''.join(records)
    Path(destination).write_bytes(data.ljust(CATALOG_SIZE, b'\0'))
