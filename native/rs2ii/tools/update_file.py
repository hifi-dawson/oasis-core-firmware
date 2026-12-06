#!/usr/bin/env python3
"""oasis-update.bin, made and signed on the PC (D107, D315).

  update_file.py make PROGRAM OUT [--key PRIVATE]  the file for one built program, signed; the key from --key, else
                                                   OASIS_FIRMWARE_KEY, else the development key (see below)
  update_file.py check FILE --public KEY           whether FILE is whole and signed by KEY (base64, or a file of it)
  update_file.py keygen PRIVATE                    a new key pair: the private half written to PRIVATE, which must not
                                                   exist yet, and never shown; the public half printed, for
                                                   src/update_keys.h
  update_file.py public PRIVATE                    the public half of a key, as keygen prints it

The file is a few lines of text, an empty line, then the program, as D107 made it, with three lines more:

    OASIS-UPDATE 1
    size=4104508
    sha256=...                the program's
    version=0.9.0-beta.2      the Oasis Core it is, from VERSION and the tag (Makefile.sonix)
    program=hiby              which build: hiby (the HiBy OS players), m1plus or f28
    signature=...             Ed25519, 128 hex digits, over every byte of the lines before it and then the program

The version and the program are not given here: each program carries one line saying them, which Makefile.sonix
builds into it (OASIS-PROGRAM-ID, src/version.h), and this reads that line, so a file cannot say it is what its
program is not.

The keys are Ed25519, kept as base64 of the 32-byte private seed, as the other release keys are. The production key is
the user's, made offline and kept with the other release keys; nothing here makes or uses it unless told its path. The
development key, which only builds from an untagged commit trust (src/update_keys.h), is looked for at
`HiFi Oasis Keys/development/firmware-update.private` under APPDATA, or under Windows' AppData from WSL.

Needs Python 3.10 or newer and the `cryptography` package (as WSL's python3 has it)."""
from pathlib import Path
import argparse, base64, hashlib, os, re, shutil, subprocess, sys

MAGIC = b'OASIS-UPDATE 1\n'
PROGRAM_ID = b'OASIS-PROGRAM-ID '
PROGRAMS = ('hiby', 'm1plus', 'f28')
VERSION = re.compile(r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(-[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?(\+[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?')
DEVELOPMENT_KEY = Path('HiFi Oasis Keys/development/firmware-update.private')


def _ed25519():
    try:
        from cryptography.hazmat.primitives.asymmetric import ed25519
        from cryptography.hazmat.primitives import serialization
    except ImportError:
        sys.exit('update_file.py needs the cryptography package (pip install cryptography)')
    return ed25519, serialization


def read_private(path):
    """The key at path: base64 of its 32-byte seed."""
    ed25519, _ = _ed25519()
    seed = base64.b64decode(Path(path).read_text(encoding='ascii').strip(), validate=True)
    if len(seed) != 32:
        raise ValueError(f'{path}: not an Ed25519 key (32 bytes, in base64)')
    return ed25519.Ed25519PrivateKey.from_private_bytes(seed)


def public_of(key):
    _, serialization = _ed25519()
    return key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)


def read_public(text):
    """A public key given as base64, or as the path of a file holding it."""
    if Path(text).is_file():
        text = Path(text).read_text(encoding='ascii')
    raw = base64.b64decode(text.strip(), validate=True)
    if len(raw) != 32:
        raise ValueError('not an Ed25519 public key (32 bytes, in base64)')
    return raw


def windows_appdata():
    """From WSL, which the build PC runs session.py in: Windows' APPDATA, as Windows says it, or None."""
    if not shutil.which('cmd.exe') or not shutil.which('wslpath'):
        return None
    try:
        said = subprocess.run(['cmd.exe', '/d', '/c', 'echo %APPDATA%'], capture_output=True, text=True, timeout=20,
                              cwd=os.path.dirname(shutil.which('cmd.exe'))).stdout.strip()
        if not said or '%' in said:
            return None
        return Path(subprocess.run(['wslpath', '-u', said], capture_output=True, text=True, timeout=20).stdout.strip())
    except (OSError, subprocess.SubprocessError):
        return None


def development_key():
    """Where the build PC keeps the development key, or None."""
    roots = [Path(os.environ['APPDATA'])] if os.environ.get('APPDATA') else []
    for root in roots or [windows_appdata()]:
        if root and (root / DEVELOPMENT_KEY).is_file():
            return root / DEVELOPMENT_KEY
    return None


def chosen_key(path=None):
    path = path or os.environ.get('OASIS_FIRMWARE_KEY') or development_key()
    if not path:
        sys.exit(f'No key to sign with: give --key or OASIS_FIRMWARE_KEY, or put the development key at APPDATA/{DEVELOPMENT_KEY}')
    return Path(path)


def program_id(program):
    """What the program says it is: its version and which program, from the one line Makefile.sonix builds in."""
    at = program.find(PROGRAM_ID)
    if at < 0 or program.find(PROGRAM_ID, at + 1) >= 0:
        raise ValueError('the program does not say once which it is (OASIS-PROGRAM-ID): build it with Makefile.sonix')
    end = program.index(b'\0', at)
    fields = dict(f.split('=', 1) for f in program[at + len(PROGRAM_ID):end].decode('ascii').split(' '))
    version, which = fields.get('version', ''), fields.get('program', '')
    if not VERSION.fullmatch(version):
        raise ValueError(f'the program says version {version!r}, which is not a version')
    if which not in PROGRAMS:
        raise ValueError(f'the program says it is {which!r}, which no player runs ({", ".join(PROGRAMS)})')
    return version, which


def header(program, version, which):
    return (f'OASIS-UPDATE 1\nsize={len(program)}\nsha256={hashlib.sha256(program).hexdigest()}\n'
            f'version={version}\nprogram={which}\n').encode('ascii')


def make(program_path, out, key_path):
    """oasis-update.bin for the program at program_path, signed with the key at key_path. Its version and program."""
    program = Path(program_path).read_bytes()
    version, which = program_id(program)
    key = read_private(key_path)
    signed = header(program, version, which)
    signature = key.sign(signed + program)
    part = Path(str(out) + '.part')
    part.write_bytes(signed + b'signature=' + signature.hex().encode('ascii') + b'\n\n' + program)
    os.replace(part, out)
    return version, which


def parse(data):
    """The header's lines as Oasis reads them (src/update.c), the end of the part signed, and the program.
    Raises ValueError for a file Oasis would call damaged; a file with no signature has none in the lines."""
    if not data.startswith(MAGIC):
        raise ValueError('not an Oasis update file')
    at, lines, signed_end = len(MAGIC), {}, None
    while True:
        end = data.find(b'\n', at)
        if end < 0 or end - at > 254:
            raise ValueError('its header does not end')
        line = data[at:end].decode('ascii', 'strict')
        if not line:
            at = end + 1
            break
        if 'signature' in lines:
            raise ValueError('a line after the signature')
        name, eq, value = line.partition('=')
        if not eq or not name or (name in ('size', 'sha256', 'version', 'program') and name in lines):
            raise ValueError(f'a line that cannot be read: {line!r}')
        if name == 'signature':
            signed_end = at
        lines[name] = value
        at = end + 1
    if not lines.get('size', '').isdigit() or not re.fullmatch(r'[0-9a-f]{64}', lines.get('sha256', '')):
        raise ValueError('no size or no sha256')
    program = data[at:]
    if len(program) != int(lines['size']):
        raise ValueError(f'the program is {len(program)} bytes where the header says {lines["size"]}')
    if hashlib.sha256(program).hexdigest() != lines['sha256']:
        raise ValueError('the program is not the one its header names')
    return lines, signed_end, program


def check(path, public):
    """What FILE is, if it is whole and signed by the key; raises ValueError otherwise."""
    ed25519, _ = _ed25519()
    from cryptography.exceptions import InvalidSignature
    data = Path(path).read_bytes()
    lines, signed_end, program = parse(data)
    if signed_end is None:
        raise ValueError('it is not signed')
    if not VERSION.fullmatch(lines.get('version', '')) or lines.get('program') not in PROGRAMS:
        raise ValueError('it does not say which version and program it is')
    if not re.fullmatch(r'[0-9a-f]{128}', lines['signature']):
        raise ValueError('its signature cannot be read')
    try:
        ed25519.Ed25519PublicKey.from_public_bytes(public).verify(bytes.fromhex(lines['signature']), data[:signed_end] + program)
    except InvalidSignature:
        raise ValueError('its signature is not good for this key') from None
    return lines


def c_bytes(raw):
    return '{' + ', '.join(f'0x{b:02x}' for b in raw) + '}'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='action', required=True)
    p = sub.add_parser('make')
    p.add_argument('program')
    p.add_argument('out')
    p.add_argument('--key')
    p = sub.add_parser('check')
    p.add_argument('file')
    p.add_argument('--public', required=True)
    p = sub.add_parser('keygen')
    p.add_argument('private')
    p = sub.add_parser('public')
    p.add_argument('private')
    args = parser.parse_args()
    try:
        if args.action == 'make':
            version, which = make(args.program, args.out, chosen_key(args.key))
            sha = hashlib.sha256(Path(args.program).read_bytes()).hexdigest()
            print(f'{args.out}: Oasis Core {version}, program {which}, build {sha[:8]}, signed')
        elif args.action == 'check':
            lines = check(args.file, read_public(args.public))
            print(f'{args.file}: good, Oasis Core {lines["version"]}, program {lines["program"]}, build {lines["sha256"][:8]}')
        elif args.action == 'keygen':
            ed25519, serialization = _ed25519()
            key = ed25519.Ed25519PrivateKey.generate()
            seed = key.private_bytes(serialization.Encoding.Raw, serialization.PrivateFormat.Raw, serialization.NoEncryption())
            Path(args.private).parent.mkdir(parents=True, exist_ok=True)
            fd = os.open(args.private, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)  # never over a key that exists
            with os.fdopen(fd, 'w', encoding='ascii') as f:
                f.write(base64.b64encode(seed).decode('ascii'))
            raw = public_of(key)
            print(f'Written {args.private}. Its public half:\n  {base64.b64encode(raw).decode()}\n  {c_bytes(raw)}')
        else:
            raw = public_of(read_private(args.private))
            print(f'{base64.b64encode(raw).decode()}\n{c_bytes(raw)}')
    except (ValueError, OSError) as e:
        sys.exit(f'update_file.py {args.action}: {e}')


if __name__ == '__main__':
    main()
