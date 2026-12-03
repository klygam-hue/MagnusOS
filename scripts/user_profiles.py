"""Manage account profiles embedded in the MagnusOS boot image."""
import argparse
import getpass
import hashlib
import json
from pathlib import Path
import re
import secrets
import sys
import tempfile
import warnings

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import ROOT

PROFILE = ROOT / 'config/accounts.local.json'
ROUNDS = 600_000
NAME = re.compile(r'[a-z][a-z0-9_-]{0,23}')


def validate(rows):
    if not isinstance(rows, list) or len(rows) > 8:
        raise ValueError('Up to 8 accounts are supported')
    names, salts = set(), set()
    for row in rows:
        if (not isinstance(row, dict) or set(row) != {'name', 'role', 'salt', 'verifier'} or
                any(not isinstance(value, str) for value in row.values())):
            raise ValueError('Invalid account profile entry')
        name, salt = row['name'], row['salt']
        if (not NAME.fullmatch(name) or row['role'] not in ('admin', 'user') or
                not re.fullmatch('[0-9a-f]{32}', salt) or
                not re.fullmatch('[0-9a-f]{64}', row['verifier']) or name in names or salt in salts):
            raise ValueError('Invalid or duplicate account')
        names.add(name)
        salts.add(salt)
    if rows and not any(row['role'] == 'admin' for row in rows):
        raise ValueError('The profile must retain at least one administrator')
    return rows


def load(path):
    if path is None:
        return []
    if not path.exists() and path == PROFILE:
        return []
    with path.open(encoding='utf-8') as source:
        return validate(json.load(source))


def generate(output, path=PROFILE):
    rows = load(path)
    lines = ['#include "accounts.h"', 'const BootAccount boot_accounts[] = {']
    for row in rows:
        salt, digest = (','.join(hex(byte) for byte in bytes.fromhex(row[key])) for key in ('salt', 'verifier'))
        lines.append(f'    {{"{row["name"]}",{int(row["role"] == "admin")},{{{salt}}},{{{digest}}}}},')
    lines += ['    {{0},0,{0},{0}}', '};', f'const size_t boot_account_count = {len(rows)};', '']
    output.write_text('\n'.join(lines), encoding='ascii')
    return len(rows)


def new_verifier(name, role):
    with warnings.catch_warnings():
        warnings.simplefilter('error', getpass.GetPassWarning)
        password = getpass.getpass('New password: ')
        if (not 15 <= len(password) <= 96 or not all(' ' <= char <= '~' for char in password)):
            raise ValueError('Use 15 to 96 printable ASCII characters')
        if password != getpass.getpass('Repeat password: '):
            raise ValueError('Passwords do not match')
    salt = secrets.token_bytes(16)
    verifier = hashlib.pbkdf2_hmac('sha256', password.encode('ascii'), salt, ROUNDS)
    return {'name': name, 'role': role, 'salt': salt.hex(), 'verifier': verifier.hex()}


def save(path, rows, original):
    validate(rows)
    path.parent.mkdir(parents=True, exist_ok=True)
    lock = path.with_name(path.name + '.lock')
    with lock.open('x'):
        pass
    try:
        current = load(path) if path.exists() else []
        if current != original:
            raise ValueError('The profile changed while you were entering input. Please try again.')
        with tempfile.NamedTemporaryFile(dir=path.parent, mode='w', encoding='utf-8', delete=False) as output:
            pending = Path(output.name)
            json.dump(rows, output, indent=2)
            output.write('\n')
        try:
            pending.replace(path)
        finally:
            pending.unlink(missing_ok=True)
    finally:
        lock.unlink()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--file', type=Path, default=PROFILE)
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('list')
    change = commands.add_parser('set')
    change.add_argument('name')
    change.add_argument('--role', required=True, choices=('admin', 'user'))
    commands.add_parser('remove').add_argument('name')
    args = parser.parse_args()
    try:
        rows = load(args.file) if args.file.exists() else []
        if args.command == 'list':
            for row in rows:
                print(row['name'], row['role'])
            return
        if not NAME.fullmatch(args.name):
            raise ValueError('Start the name with a lowercase ASCII letter and use up to 24 characters from a-z, 0-9, underscore, or hyphen')
        new = [row for row in rows if row['name'] != args.name]
        if args.command == 'set':
            if len(new) >= 8 or args.role == 'user' and not any(row['role'] == 'admin' for row in new):
                raise ValueError('Check the 8-account limit and make sure an administrator remains')
            new.append(new_verifier(args.name, args.role))
        elif len(new) == len(rows):
            raise ValueError('Account not found')
        elif not any(row['role'] == 'admin' for row in new):
            raise ValueError('The last administrator cannot be removed')
        save(args.file, new, rows)
        print(f'Profile saved to {args.file}. Rebuild the boot image to apply the changes.')
    except (OSError, ValueError, EOFError, getpass.GetPassWarning) as error:
        parser.exit(1, f'Account profile error: {error}\n')


if __name__ == '__main__':
    main()
