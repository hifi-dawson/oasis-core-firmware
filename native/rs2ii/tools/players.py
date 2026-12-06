"""Which players are on the cable, told apart by what each one is, not by its ADB serial.

An ADB serial does not name a player. The HiBys build theirs from the last four hex digits of the
Wi-Fi address, and their Broadcom and Cypress radios ship with the placeholder 00:90:4c:11:22:33:
the AP80 Pro Max and the TempoTec V1 both say ingenic_2233, and the RS2 II and the R1 both say ingenic_.
So each player is asked, read only, what it is:

  model     SonixOS's system-info.json device-name, else HiBy's config.json (company and device),
            else the older HiBy OS's model_info.ini (the Surfans F28)
  firmware  the version beside the model in the same file
  unit      which one of that model: a short hash of the chip's own ID, burnt into it at the factory
            (/proc/jz/efuse/efuse_chip_id on the Ingenic X1600), else of the Bluetooth address, else of
            the Wi-Fi address when it is not a placeholder. Only the hash is kept, never the ID itself

Each unit the PC has seen is kept in a list on the PC, not in Git ($OASIS_PLAYERS, or
~/.config/oasis-core/players.json), under a name the user can give it. A unit is known again by the
strongest ID it shares with what it showed before, so one seen with its chip ID and Bluetooth address is
still known when only one of them answers, and two players with the same firmware-given Wi-Fi address but
different chips are two units.

  players.py                 list what is connected: transport, serial, state, name, model, firmware, unit
  players.py --json          the same, as JSON
  players.py which WHO       the transport id of the one player WHO names, for adb -t; WHO is a unit
                             (u-...), a name from the list, or a model key (RS2II, R1, R3PROII, AP80,
                             M1PLUS, V1, F28, or the model as it is shown). Refuses if none or several
  players.py name UNIT NAME  give a unit its name

Nothing is written to any player. ADB is $OASIS_ADB, else adb.
"""
import hashlib
import shlex
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ADB = os.environ.get('OASIS_ADB', 'adb')
REGISTRY = Path(os.environ.get('OASIS_PLAYERS', Path.home() / '.config/oasis-core/players.json'))
# Probes by transport id: a transport id is never reused while the ADB server runs, and a player
# plugged in again gets a new one, so a cached probe can only be for the same connection.
CACHE = Path(os.environ.get('OASIS_PLAYERS_CACHE', '/tmp/oasis-players-cache.json'))

# Read only. Each part after a marker line, so a missing file is an empty part.
PROBE = r'''
for part in chip bt wlan sysinfo config modelinfo kernel oasis; do
  echo "@@$part"
  case $part in
    chip) cat /proc/jz/efuse/efuse_chip_id 2>/dev/null || cmd_efuse read CHIP_ID 2>/dev/null ;;
    bt) cat /sys/class/bluetooth/hci0/address 2>/dev/null ;;
    wlan) cat /sys/class/net/wlan0/address 2>/dev/null ;;
    sysinfo) cat /usr/resource/sonix/components/system-info.json 2>/dev/null ;;
    config) cat /usr/resource/config.json 2>/dev/null ;;
    modelinfo) cat /usr/resource/model_info.ini 2>/dev/null ;;
    kernel) uname -r ;;
    oasis) pidof oasis-ui ;;
  esac
done
echo "@@end"
'''

# The short names the PC tools have used (ADB_PLAYER), for the model each means.
MODEL_KEYS = {
    'rs2ii': 'hibyrs2ii', 'r1': 'hibyr1', 'r3proii': 'hibyr3proii', 'ap80': 'hidizsap80promax',
    'm1plus': 'shanlingm1plus', 'v1': 'tempotecv1', 'f28': 'f28',
}
ID_ORDER = ('chip', 'bluetooth', 'wifi')  # strongest first
# Wi-Fi addresses that are not the unit's own: Broadcom's default, and none at all.
PLACEHOLDER_MAC = re.compile(r'^(00:90:4c:|00:00:00:00:00:00$|ff:ff:ff:ff:ff:ff$)', re.I)


def norm(s):
    return re.sub(r'[^a-z0-9]', '', (s or '').lower())


def adb(*args, timeout=20):
    env = {k: v for k, v in os.environ.items() if k != 'ADB_PLAYER'}  # never through adbw's own choice
    try:
        p = subprocess.run([ADB, *args], capture_output=True, text=True, timeout=timeout,
                           stdin=subprocess.DEVNULL, env=env)
    except subprocess.TimeoutExpired:  # a device slow to answer is one that does not, never an error of ours
        return 124, ''
    return p.returncode, p.stdout.replace('\r', '')


def connected():
    """Every transport the ADB server lists, in any state."""
    _, out = adb('devices', '-l')
    found = []
    for line in out.splitlines()[1:]:
        parts = line.split()
        if len(parts) < 2:
            continue
        tid = next((p.split(':', 1)[1] for p in parts if p.startswith('transport_id:')), None)
        if parts[0].startswith('emulator-'):  # Android Studio's: never a player, not asked
            continue
        found.append({'serial': parts[0], 'state': parts[1], 'transport': tid})
    return found


def parse_probe(text):
    parts, cur = {}, None
    for line in text.splitlines():
        if line.startswith('@@'):
            cur = line[2:].strip()
            parts[cur] = []
        elif cur:
            parts[cur].append(line)
    return {k: '\n'.join(v).strip() for k, v in parts.items()}


def model_of(p):
    """The model and firmware version, from the first of the three files the player has."""
    m = re.search(r'"device-name"\s*:\s*"([^"]+)"', p.get('sysinfo', ''))
    if m:
        v = re.search(r'"(?:version|os-version|firmware-version)"\s*:\s*"([^"]+)"', p['sysinfo'])
        return m.group(1), (v.group(1) if v else None)
    try:
        product = next(x for x in json.loads(p.get('config') or '[]') if x.get('type') == 'product')
        model = ' '.join(x for x in (product.get('company'), product.get('device')) if x)
        if model:
            return model, product.get('version')
    except (ValueError, StopIteration, AttributeError):
        pass
    m = re.search(r'<model>([^<]+)</model>', p.get('modelinfo', ''))
    if m:
        v = re.search(r'<version>([^<]+)</version>', p['modelinfo'])
        return m.group(1).strip(), (v.group(1).strip() if v else None)
    return None, None


def unit_keys(p):
    """The hashes this player can be known by, the strongest first."""
    keys = []
    chip = re.sub(r'^.*?:\s*', '', p.get('chip', '')).strip().lower()
    if re.fullmatch(r'[0-9a-f]{8,}', chip) and set(chip) != {'0'}:
        keys.append(('chip', chip))
    bt = p.get('bt', '').strip().lower()
    if re.fullmatch(r'([0-9a-f]{2}:){5}[0-9a-f]{2}', bt) and not PLACEHOLDER_MAC.match(bt):
        keys.append(('bluetooth', bt))
    wlan = p.get('wlan', '').strip().lower()
    if re.fullmatch(r'([0-9a-f]{2}:){5}[0-9a-f]{2}', wlan) and not PLACEHOLDER_MAC.match(wlan):
        keys.append(('wifi', wlan))
    return [(src, 'u-' + hashlib.sha256(f'{src}:{val}'.encode()).hexdigest()[:10]) for src, val in keys]


def probe(transport):
    cache = {}
    try:
        cache = json.loads(CACHE.read_text())
    except (OSError, ValueError):
        pass
    known = cache.get(transport)
    if known and 'unanswered_at' not in known:
        return known, False
    if known and time.time() - known['unanswered_at'] < 60:  # not asked again at every command (adbw's)
        return None, False
    code, out = adb('-t', transport, 'shell', 'sh -c ' + shlex.quote(PROBE), timeout=10)
    if code or '@@end' not in out:
        # Another device on the same ADB (a phone on Wi-Fi, D259's day) that does not answer the probe, or answers
        # slowly: not a player, asked again in a minute, and never an error that stops a command for the one asked for.
        cache[transport] = {'unanswered_at': time.time()}
        save_cache(cache)
        return None, False
    p = parse_probe(out)
    model, firmware = model_of(p)
    info = {'model': model, 'firmware': firmware, 'keys': unit_keys(p), 'kernel': p.get('kernel') or None,
            'oasis_running': bool(p.get('oasis'))}
    cache[transport] = info
    save_cache(cache)
    return info, True


def save_cache(cache):
    try:
        tmp = CACHE.with_name(f'{CACHE.name}.{os.getpid()}')
        tmp.write_text(json.dumps(cache))
        tmp.replace(CACHE)
    except OSError:
        pass


def load_registry():
    try:
        return json.loads(REGISTRY.read_text())
    except (OSError, ValueError):
        return {'units': {}}


def save_registry(reg):
    REGISTRY.parent.mkdir(parents=True, exist_ok=True)
    tmp = REGISTRY.with_name(f'{REGISTRY.name}.{os.getpid()}')
    tmp.write_text(json.dumps(reg, indent=2, sort_keys=True) + '\n')
    tmp.replace(REGISTRY)


def same_unit(known, seen):
    """Whether two sets of IDs ({source: hash}) are one unit: decided by the strongest source both have,
    never by a weaker one. A Wi-Fi or Bluetooth address can be a constant of the firmware (every F28 has
    the Wi-Fi address in its /firmware/wifimac.txt), so two players sharing one are two units when their
    chip IDs differ."""
    for src in ID_ORDER:
        if src in known and src in seen:
            return known[src] == seen[src]
    return False


def remember(reg, info, fresh=True):
    """The unit this probe is, from the list, adding it or its new IDs. None when it shows no ID.
    A probe taken from the cache leaves the unit's record as it is."""
    hashes = [h for _, h in info['keys']]
    if not hashes or not info['model']:  # not a player that names itself (a phone on the same ADB): not kept
        return None
    ids = {src: h for src, h in info['keys']}
    unit = next((u for u, e in reg['units'].items() if same_unit(e.get('ids', {}), ids)), None)
    now = time.strftime('%Y-%m-%dT%H:%M:%S')
    if unit is None:
        unit = hashes[0]
        same = sum(1 for e in reg['units'].values() if e.get('model') == info['model'])
        name = (info['model'] or 'Unknown player') + (f' {same + 1}' if same else '')
        reg['units'][unit] = {'name': name, 'model': info['model'], 'ids': {}, 'first_seen': now}
    e = reg['units'][unit]
    e['ids'] = {**e.get('ids', {}), **ids}
    if not fresh and 'last_seen' in e:
        return unit
    e['id_from'] = info['keys'][0][0]
    e['model'] = info['model'] or e.get('model')
    e['firmware'] = info['firmware']
    e['last_seen'] = now
    return unit


def survey():
    """Every connected transport, each player in it asked once per connection (adbw runs this at
    every command, so a probe is cached by transport and the list written only after a new one)."""
    reg = load_registry()
    rows = []
    changed = False
    for d in connected():
        row = dict(d, model=None, firmware=None, unit=None, name=None, id_from=None, oasis_running=None)
        if d['state'] == 'device' and d['transport']:
            info, fresh = probe(d['transport'])
            if info:
                known = {u: dict(e.get('ids', {})) for u, e in reg['units'].items()}
                unit = remember(reg, info, fresh)
                if unit and (fresh or known.get(unit) != reg['units'][unit]['ids']):
                    changed = True
                row.update(model=info['model'], firmware=info['firmware'], oasis_running=info['oasis_running'],
                           unit=unit, id_from=info['keys'][0][0] if info['keys'] else None,
                           name=reg['units'][unit]['name'] if unit else info['model'])
        rows.append(row)
    if changed:
        save_registry(reg)
    serials = [r['serial'] for r in rows]
    for r in rows:
        r['serial_shared'] = serials.count(r['serial']) > 1
    return rows, reg


def matches(row, who):
    w = norm(who)
    if not w:
        return False
    if row['unit'] and (who == row['unit']):
        return True
    if row['name'] and norm(row['name']) == w:
        return True
    m = norm(row['model'])
    return bool(m) and (m == w or MODEL_KEYS.get(w) == m)


def show(rows):
    head = ('transport', 'serial', 'state', 'name', 'model', 'firmware', 'unit', 'id from')
    table = [head] + [(r['transport'] or '-', r['serial'] + (' *' if r['serial_shared'] else ''), r['state'],
                       r['name'] or '-', r['model'] or '-', r['firmware'] or '-', r['unit'] or '-',
                       r['id_from'] or ('not answering' if r['state'] != 'device' else 'no ID shown'))
                      for r in rows]
    widths = [max(len(str(t[i])) for t in table) for i in range(len(head))]
    for t in table:
        print('  '.join(str(c).ljust(w) for c, w in zip(t, widths)).rstrip())
    if any(r['serial_shared'] for r in rows):
        print('* this serial is on more than one connected player: pick by name or unit, never by serial')


def main(argv):
    if argv[:1] in (['-h'], ['--help']):
        print(__doc__)
        return 0
    if argv[:1] == ['name']:
        if len(argv) != 3:
            sys.exit('players.py name UNIT NAME')
        reg = load_registry()
        if argv[1] not in reg['units']:
            sys.exit(f'No unit {argv[1]} in {REGISTRY}; run players.py with it connected first')
        reg['units'][argv[1]]['name'] = argv[2]
        save_registry(reg)
        print(f'{argv[1]} is now {argv[2]!r}')
        return 0
    rows, _ = survey()
    if argv[:1] == ['which']:
        if len(argv) < 2:
            sys.exit('players.py which WHO')
        hits = [r for r in rows if r['state'] == 'device' and matches(r, argv[1])]
        if len(hits) != 1:
            names = ', '.join(f"{r['name']} ({r['unit']}, transport {r['transport']})" for r in hits)
            print(f"players.py: {'no player' if not hits else 'more than one player'} matches {argv[1]!r}"
                  + (f': {names}; name the unit instead' if hits else ''), file=sys.stderr)
            return 2
        r = hits[0]
        print(r['transport'], r['serial'], r['name'], sep='\t')
        return 0
    if argv[:1] == ['--json']:
        print(json.dumps(rows, indent=2))
        return 0
    show(rows)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
