"""Capture a stock RS2 II over an already-authorized ADB connection.

The shell script is sent through stdin, or as a quoted command for legacy ADB;
nothing is pushed or installed. This program never enables ADB, changes
settings, or issues mixer writes.
"""
import argparse
from datetime import datetime, timezone
from pathlib import Path
import re
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def select_device(listing, serial=None):
    devices = []
    for line in listing.splitlines():
        parts = line.split()
        if len(parts) >= 2 and parts[1] == 'device':
            devices.append(parts[0])
    if serial is not None:
        if serial not in devices:
            raise ValueError('Requested device is not connected and authorized.')
        return serial
    if len(devices) != 1:
        raise ValueError('Connect and authorize exactly one player, or use --serial.')
    return devices[0]


def validate_capture(data):
    if not data.startswith(b'RS2II_READ_ONLY_CAPTURE_V1\n'):
        raise ValueError('The device did not confirm stock RS2II identity.')
    if not data.rstrip().endswith(b'RS2II_CAPTURE_COMPLETE'):
        raise ValueError('The device capture was interrupted.')


def normalize_output(data):
    # Legacy adbd's PTY adds CR to existing CRLF as well as plain LF.
    return re.sub(rb'\r+\n', b'\n', data)


def capture_device(adb, serial, script):
    base = [adb, '-s', serial, 'shell']
    result = subprocess.run(base + ['-T', 'sh', '-s'],
                            input=script, capture_output=True, timeout=60)
    if result.returncode and b'device only supports allocating a pty' in result.stderr:
        # Pass one command, with no stdin or interactive shell echo. Legacy
        # adbd does not report remote exit status; completion markers below
        # therefore remain mandatory for both transports.
        command = 'sh -c ' + shlex.quote(script.decode('utf-8'))
        if len(command.encode('utf-8')) > 4000:
            raise ValueError('Capture exceeds the legacy ADB command limit.')
        result = subprocess.run(base + [command], stdin=subprocess.DEVNULL,
                                capture_output=True, timeout=60)
    if result.returncode:
        raise RuntimeError('Capture refused or failed: ' + result.stdout.decode(errors='replace')
                           + result.stderr.decode(errors='replace'))
    data = normalize_output(result.stdout)
    validate_capture(data)
    return data, normalize_output(result.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--adb', default='adb', help='Path to Android platform-tools adb')
    parser.add_argument('--serial', help='Required when more than one authorized ADB device is connected')
    parser.add_argument('--label', default='baseline', choices=[
        'baseline', 'pcm-playing', 'pcm-paused', 'nos-on', 'nos-off',
        'darwin-ultra', 'gain-low', 'gain-medium', 'gain-high', 'dsd-playing',
        'single-ended', 'balanced', 'after-resume'])
    parser.add_argument('--out-dir', type=Path, default=ROOT / '.work' / 'captures')
    args = parser.parse_args()
    result = subprocess.run([args.adb, 'devices'], capture_output=True, text=True, check=True, timeout=20)
    serial = select_device(result.stdout, args.serial)
    script = Path(__file__).with_suffix('.sh').read_bytes().replace(b'\r\n', b'\n')
    data, stderr = capture_device(args.adb, serial, script)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    stamp = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S.%fZ')
    path = args.out_dir / f'rs2ii-capture-{args.label}-{stamp}.txt'
    with path.open('xb') as out:
        out.write(data)
    print(path.resolve())
    if stderr:
        print('Some optional device reads reported:', stderr.decode(errors='replace'))


if __name__ == '__main__':
    main()
