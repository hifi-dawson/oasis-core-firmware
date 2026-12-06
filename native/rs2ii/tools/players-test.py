"""players.py's reading of a player, without a player: python3 tools/players-test.py"""
import json, os, sys, tempfile
from pathlib import Path

tmp = Path(tempfile.mkdtemp())
os.environ['OASIS_PLAYERS'] = str(tmp / 'players.json')
os.environ['OASIS_PLAYERS_CACHE'] = str(tmp / 'cache.json')
sys.path.insert(0, str(Path(__file__).resolve().parent))
import players as P

V1 = '''@@chip
CHIP_ID: 0123456789abcdef0000000000000001
@@bt
d0:31:10:00:00:02
@@wlan
00:90:4c:11:22:33
@@sysinfo
@@config
[{"type":"slef","version":1},{"type":"product","company":"TempoTec","device":"V1","version":"1.2"}]
@@modelinfo
@@kernel
4.4.94+
@@oasis
@@end'''
F28 = '''@@chip
@@bt
@@wlan
00:90:4c:11:22:33
@@sysinfo
@@config
@@modelinfo
<model>F28</model>
<type>1</type>
<version>F28 V2.5</version>
@@kernel
3.10.14
@@oasis
@@end'''
R1 = '''@@chip
CHIP_ID: 0123456789abcdef0123456789abcdef
@@bt
@@wlan
@@sysinfo
{"device-name": "HiBy R1", "version": "1.3.0"}
@@config
[{"type":"product","company":"HiBy","device":"R1","version":"1.0"}]
@@modelinfo
@@kernel
4.4.94-sonix
@@oasis
1234
@@end'''


def info(text):
    p = P.parse_probe(text)
    m, f = P.model_of(p)
    return {'model': m, 'firmware': f, 'keys': P.unit_keys(p), 'kernel': p.get('kernel'), 'oasis_running': bool(p.get('oasis'))}


v1, f28, r1 = info(V1), info(F28), info(R1)
assert (v1['model'], v1['firmware']) == ('TempoTec V1', '1.2'), v1
assert [s for s, _ in v1['keys']] == ['chip', 'bluetooth'], 'the placeholder Wi-Fi address is no ID'
assert (f28['model'], f28['firmware'], f28['keys']) == ('F28', 'F28 V2.5', []), f28
assert (r1['model'], r1['firmware']) == ('HiBy R1', '1.3.0'), 'SonixOS before HiBy config'
assert r1['oasis_running']

reg = {'units': {}}
u = P.remember(reg, v1)
assert u == v1['keys'][0][1] and reg['units'][u]['name'] == 'TempoTec V1'
# The same unit later with its Bluetooth off: known by the chip alone
again = dict(v1, keys=v1['keys'][:1])
assert P.remember(reg, again) == u
# Seen only by Bluetooth: still the same unit
assert P.remember(reg, dict(v1, keys=v1['keys'][1:])) == u
# A second V1 gets its own entry and name
other = dict(v1, keys=[('chip', 'u-0000000001')])
u2 = P.remember(reg, other)
assert u2 != u and reg['units'][u2]['name'] == 'TempoTec V1 2'
assert P.remember(reg, f28) is None, 'no ID shown, no unit'
# Two F28s: the same Wi-Fi address from the firmware's wifimac.txt, different chips: two units
f28a = dict(f28, keys=[('chip', 'u-aaaaaaaaaa'), ('wifi', 'u-ffffffffff')])
f28b = dict(f28, keys=[('chip', 'u-bbbbbbbbbb'), ('wifi', 'u-ffffffffff')])
ua, ub = P.remember(reg, f28a), P.remember(reg, f28b)
assert ua != ub and reg['units'][ub]['name'] == 'F28 2', 'a shared Wi-Fi address never joins two chips'
assert P.remember(reg, f28a) == ua

row = lambda r, unit, name: {'model': r['model'], 'unit': unit, 'name': name}
assert P.matches(row(v1, u, 'TempoTec V1'), 'V1')
assert P.matches(row(v1, u, 'TempoTec V1'), 'tempotec v1')
assert P.matches(row(v1, u, 'TempoTec V1'), u)
assert not P.matches(row(v1, u, 'TempoTec V1'), 'AP80'), 'a shared serial never makes a V1 an AP80'
assert P.matches(row({'model': 'Hidizs AP80 PRO MAX'}, 'u-1', 'x'), 'AP80')
assert P.matches(row(r1, 'u-2', 'x'), 'R1') and not P.matches(row(r1, 'u-2', 'x'), 'R3PROII')
assert P.matches(row(f28, None, 'F28'), 'F28')
print('players-test: all passed')
