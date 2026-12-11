"""Validate the local SHA-256 signature database without network access."""
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent.parent
EICAR = bytes.fromhex('275a021bbfb6489e54d471899f7db9d1663fc695ec2fe2a2c4538aabf651fd0f')
EICAR_SAMPLE = b'X5O!P%@AP[4' + bytes([92]) + b'PZX54(P^)7CC)7}$EICAR-STANDARD-ANTIVIRUS-TEST-FILE!$H+H*'


def rules(path=ROOT / 'config/antivirus.json'):
    entries = json.loads(Path(path).read_text(encoding='utf-8'))
    if not isinstance(entries, list) or len(entries) > 256:
        raise ValueError('The signature database supports up to 256 entries')
    result = {}
    for row in entries:
        if not isinstance(row, dict):
            raise ValueError('Each signature entry must be an object')
        name, digest = row.get('name'), row.get('sha256')
        if (not isinstance(name, str) or not re.fullmatch(r'[A-Za-z0-9 ._/-]{1,48}', name) or
                not isinstance(digest, str) or not re.fullmatch(r'[0-9A-Fa-f]{64}', digest)):
            raise ValueError('Invalid name or SHA-256 in the signature database')
        key = bytes.fromhex(digest)
        if key in result or key == EICAR:
            raise ValueError('Duplicate SHA-256 in the signature database')
        result[key] = name
    return result


def deny_reason(data, catalog):
    if (68 <= len(data) <= 128 and data.startswith(b'X5O!') and
            all(c in b' \t\r\n\x1a' for c in data[68:]) and hashlib.sha256(data[:68]).digest() == EICAR):
        return 'EICAR-AV-Test'
    return catalog.get(hashlib.sha256(data).digest()) if catalog else None


def c_digest(value):
    return '{' + ','.join(f'0x{byte:02x}' for byte in value) + '}'


def generate(destination, catalog_path=ROOT / 'config/antivirus.json'):
    catalog = rules(catalog_path)
    lines = ['#include "antivirus.h"', 'const AvSignature antivirus_signatures[] = {']
    if not catalog:
        lines.append('    {0,{0}},')
    lines.extend('    {' + json.dumps(label) + ',' + c_digest(digest) + '},'
                 for digest, label in sorted(catalog.items()))
    assert len(EICAR_SAMPLE) == 68 and hashlib.sha256(EICAR_SAMPLE).digest() == EICAR
    lines.extend(('};', f'const size_t antivirus_signature_count = {len(catalog)};',
                  f'const uint8_t antivirus_eicar_sha256[32] = {c_digest(EICAR)};',
                  'const uint8_t antivirus_eicar_sample[68] = ' +
                  c_digest(bytes(byte ^ 0xa5 for byte in EICAR_SAMPLE)) + ';', ''))
    Path(destination).write_text('\n'.join(lines), encoding='ascii')
