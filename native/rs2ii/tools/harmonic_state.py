"""Read only the identified Harmonic Controller parameter in the stock player.

Pins the player binary hash and RS2II identity before reading exactly eight
bytes. Does not attach a debugger, pause playback, or write process memory.
Only applicable to the supplied stock 1.2 executable (non-PIE MIPS ELF).
"""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import shlex
import struct
import subprocess

from capture import normalize_output, select_device

ROOT = Path(__file__).resolve().parents[2]
PLAYER_SHA256 = '4644656481623ce3fcc06617c1e6e339d15ed75d33c37ac70c19ead6293b61cf'
PARAMETER_ADDRESS = 0x9a0538


def script():
    return f'''export LC_ALL=C
if ! grep -Eq '"device"[[:space:]]*:[[:space:]]*"RS2II"' /usr/resource/config.json; then
    echo 'ERROR: wrong model'; exit 78
fi
hash=$(sha256sum /usr/bin/hiby_player)
if [ "${{hash%% *}}" != "{PLAYER_SHA256}" ]; then
    echo 'ERROR: unrecognized player binary'; exit 78
fi
pid=$(pidof hiby_player)
case "$pid" in ''|*[!0-9]*) echo 'ERROR: expected one stock player'; exit 78;; esac
if [ "$(readlink /proc/$pid/exe)" != /usr/bin/hiby_player ]; then
    echo 'ERROR: unexpected executable'; exit 78
fi
echo 'RS2II_HARMONIC_STATE_V1'
echo "PID $pid"
dd if=/proc/$pid/mem bs=4 skip={PARAMETER_ADDRESS // 4} count=2 2>/dev/null | od -An -tx4
echo 'RS2II_HARMONIC_STATE_COMPLETE'
'''


def parse_state(data):
    text = normalize_output(data).decode('ascii')
    match = re.fullmatch(r'RS2II_HARMONIC_STATE_V1\nPID (\d+)\n\s*([0-9a-f]{8})\s+([0-9a-f]{8})\s*\nRS2II_HARMONIC_STATE_COMPLETE\n?', text)
    if not match:
        raise ValueError('Harmonic parameter read was refused, incomplete, or malformed.')
    level, bits = int(match[2], 16), int(match[3], 16)
    if not 0 <= level <= 255:
        raise ValueError('Unexpected harmonic level; do not interpret this capture.')
    scale = struct.unpack('<f', struct.pack('<I', bits))[0]
    expected = (65536 - level) / 65536
    if scale != expected:
        raise ValueError('Parameter changed during the read or disagrees with the static analysis; capture again.')
    return {'pid': int(match[1]), 'player_sha256': PLAYER_SHA256,
            'parameter_address': hex(PARAMETER_ADDRESS), 'level': level,
            'negative_sample_scale_bits': hex(bits), 'negative_sample_scale': scale,
            'scope': 'Eight-byte parameter observation, not an audio-output equivalence test.'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--adb', default='adb')
    parser.add_argument('--serial')
    parser.add_argument('--expect-level', type=int, choices=range(256), metavar='0..255')
    parser.add_argument('--out-dir', type=Path, default=ROOT / '.work/captures')
    args = parser.parse_args()
    devices = subprocess.run([args.adb, 'devices'], capture_output=True, text=True, check=True, timeout=20)
    serial = select_device(devices.stdout, args.serial)
    command = 'sh -c ' + shlex.quote(script())
    result = subprocess.run([args.adb, '-s', serial, 'shell', command],
                            stdin=subprocess.DEVNULL, capture_output=True, timeout=30)
    if result.returncode:
        raise RuntimeError('ADB read failed: ' + result.stderr.decode(errors='replace'))
    state = parse_state(result.stdout)
    if args.expect_level is not None and state['level'] != args.expect_level:
        raise ValueError(f"Observed {state['level']}, expected {args.expect_level}; leave the UI stable and retry.")
    stamp = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S.%fZ')
    state['captured_at_utc'] = stamp
    args.out_dir.mkdir(parents=True, exist_ok=True)
    path = args.out_dir / f'rs2ii-harmonic-state-{stamp}.json'
    with path.open('x', encoding='utf-8') as f:
        f.write(json.dumps(state, indent=2) + '\n')
    print(json.dumps(state, indent=2))
    print(path.resolve())


if __name__ == '__main__':
    main()
