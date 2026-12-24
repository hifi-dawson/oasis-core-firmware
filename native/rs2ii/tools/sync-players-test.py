"""The shared spec's player table (tools/sync-players.json, sync-spec/players.json) against Oasis's own (D458).

An app makes a named backup for a player by this table: `product` is the backup's `device`, which a player holds against
its own name before it puts its hardware settings back (D172), and `settings` is the folder the backup is made from
(D108). So each must be what src/device.c says, letter for letter: python3 tools/sync-players-test.py"""
import json, re
from pathlib import Path

HERE = Path(__file__).resolve().parent
# Players of Oasis's that the table leaves out, and why. Each goes from here when it joins the table.
LEFT_OUT = {
    'Surfans F28': 'a program and a row of its own, not in the table: no list the service serves has it',
    'TempoTec Variations V1': 'started, not released (docs/PLAYERS.md)',
}


def devices(source):
    """Each row of DEVICES[]: its device_name, product and settings_dir."""
    body = re.search(r'\bDEVICES\[\] = \{\n(.*?)\n\};', source, re.S).group(1)
    body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
    rows = re.findall(r'\{"([^"]+)", "([^"]+)",([^{}]*)\}', body)
    assert rows and len(rows) == body.count('{'), 'a row of DEVICES[] this does not read'
    found = {}
    for model, product, rest in rows:
        settings = re.findall(r'"(settings[^"]*)"', rest)
        assert len(settings) == 1, f'{model}: its settings folder is not read'
        found[model] = (product, settings[0])
    assert len(found) == len(rows), 'two rows of one model'
    return found


table = json.loads((HERE / 'sync-players.json').read_text(encoding='utf-8'))
ours = devices((HERE.parent / 'src/device.c').read_text(encoding='utf-8'))
assert len({row['model'] for row in table}) == len(table), 'a model twice in the table'
for row in table:
    assert row['model'] in ours, f"{row['model']}: in the table, and no player of Oasis's"
    assert (row['product'], row['settings']) == ours[row['model']], \
        f"{row['model']}: {row['product']}, {row['settings']} in the table; {', '.join(ours[row['model']])} in src/device.c"
missing = set(ours) - {row['model'] for row in table}
assert missing == set(LEFT_OUT), f'not in the table: {sorted(missing)}; left out knowingly: {sorted(LEFT_OUT)}'
print(f'sync-players-test: {len(table)} players as src/device.c has them, {len(LEFT_OUT)} left out knowingly')
