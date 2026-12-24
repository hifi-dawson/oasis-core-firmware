#!/usr/bin/env python3
"""Keeps lang/strings.txt up with the interface (D119): every T("...") in ui.c, the tables used
through it, and what the session and the library say. New words go at the end, nothing moves,
so the languages' lines stay in step; lines no longer used stay, doing no harm."""
import re
import sys
from pathlib import Path

here = Path(__file__).resolve().parent.parent
LIT = r'"(?:[^"\\\n]|\\.)*"'
# A name kept in one constant in model.h (FLOW_LABEL, D259) is read as the words it stands for.
NAMES = dict(re.findall(r'^#define ([A-Z_]+) (' + LIT + r')\s*$', (here / 'src/model.h').read_text(encoding='utf-8'), re.M))
def spelled(text):
    return re.sub(r'\b(' + '|'.join(NAMES) + r')\b', lambda m: NAMES[m.group(1)], text) if NAMES else text
ui = (here / 'src/ui.c').read_text(encoding='utf-8')
end = [m.start() for m in re.finditer(r'^[a-z_ ]*oasis_offscreen_test\(', ui, re.M)][-1]
# The pages ui.c includes from files of their own (the radios'), read as if they were where it includes them.
ui = ui[:end] + ''.join((here / 'src' / f).read_text(encoding='utf-8') for f in ('wireless_pages.inc', 'bluetooth_pages.inc', 'services_pages.inc', 'wifi_sync_pages.inc', 'picks_pages.inc', 'settings_pages.inc')) + ui[end:]
ui = spelled(ui)
end = [m.start() for m in re.finditer(r'^[a-z_ ]*oasis_offscreen_test\(', ui, re.M)][-1]
words = []
def add(text):
    if text and text not in words and re.search(r'[^\W\d_]{2}', text):
        words.append(text)
def joined(literals):
    return ''.join(x[1:-1] for x in re.findall(LIT, literals))
for m in re.finditer(r'\bT\(((?:\s*' + LIT + r')+)\s*\)', ui[:end]):
    add(joined(m.group(1)))
TABLES = ['GAIN_NAMES', 'THEME_NAMES', 'months', 'HOME_VIEW_NAMES', 'WALL_MENU_NAMES', 'units', 'singular', 'BOOK_TABS', 'PODCAST_TABS', 'album_orders', 'disc_views',
          'playlist_orders', 'led_modes', 'AUTO_OFF_NAMES', 'OUTPUT_NAMES', 'REPLAY_GAINS', 'skip_words', 'PARAM_TYPES', 'battery_views', 'lock_buttons',
          'BUTTON_NAMES', 'TITLES', 'SEARCH_NAMES', 'home_views', 'QUICK_ITEMS', 'STRENGTH', 'NOISE_NAMES', 'POD_PARTS', 'SERVICE_TITLES', 'DAC_FILTER_NAMES', 'DAC_ES9219_FILTER_NAMES', 'DAC_ES9069Q_FILTER_NAMES', 'RG_SAVES', 'BACKUP_KIND_NAMES', 'CROSSFADES', 'REWINDS', 'START_VOLUMES', 'DSD_OUTPUTS', 'sync_parts', 'artist_pages', 'song_checks', 'LIST_LOOKS', 'ARTIST_LOOK_NAMES', 'COLUMN_NAMES', 'WALL_EVERY_NAMES', 'NAME_LOOK_NAMES', 'FORMAT_REFUSALS', 'CHECK_REFUSALS', 'FIGURES']
for name in TABLES:
    m = re.search(r'\b' + name + r'(?:\[[^\]]*\])*\s*=\s*\{', ui[:end])
    assert m, name
    depth, j = 1, m.end()
    while depth:
        c = ui[j]
        if c == '"':
            k = re.compile(LIT).match(ui, j)
            add(k.group(0)[1:-1])
            j = k.end()
            continue
        depth += c == '{'
        depth -= c == '}'
        j += 1
# Settings: a switch's name, a section's heading and name, and what is said of each (W("..."), said through T()).
for m in re.finditer(r'\bSWITCH\(\w+, ((?:' + LIT + r'\s*)+),', ui[:end]):
    add(joined(m.group(1)))
for m in re.finditer(r'\bown_section\(\s*' + LIT + r',\s*(' + LIT + r'),\s*(' + LIT + r')', ui[:end]):
    add(joined(m.group(1)))
    add(joined(m.group(2)))
settings = []
for name in ('settings_map.c', 'settings_words.c', 'settings_find.c'):
    for m in re.finditer(r'\bW\(((?:\s*' + LIT + r')+)\s*\)', spelled((here / 'src' / name).read_text(encoding='utf-8'))):
        add(joined(m.group(1)))
        settings.append(joined(m.group(1)))
NAMED = ('DAC', 'DLNA', 'MSEB', 'NOS', 'USB', 'USB DAC', 'Oasis Core', 'Darwin', 'AirPlay')  # the same everywhere
model = spelled((here / 'src/model.c').read_text(encoding='utf-8'))
for name in ('nav_names', 'fn_names'):
    m = re.search(name + r'\[[A-Z_]+\] = \{(.*?)\};', model, re.S)
    for x in re.findall(LIT, m.group(1)):
        add(x[1:-1])
session = (here / 'src/session.c').read_text(encoding='utf-8')
for m in re.finditer(r'oasis_(?:notice|words)\(([^;]*)\)\s*[;,]', session):
    for x in re.findall(LIT, m.group(1)):
        add(x[1:-1])
for m in re.finditer(r'empty_text\s*=\s*(.*?);', session, re.S):
    for x in re.findall(LIT, m.group(1)):
        add(x[1:-1])
# Software update's refusals (D315), which ui.c says through T().
update = (here / 'src/update.c').read_text(encoding='utf-8')
for m in re.finditer(r'snprintf\(why, size, (' + LIT + r')\)', update):
    add(m.group(1)[1:-1])
lib = (here / 'src/lib_sonix.c').read_text(encoding='utf-8')
for m in re.finditer(r'detail\(out, &n, max, (' + LIT + ')', lib):
    add(m.group(1)[1:-1])
# Settings has no Music settings page, and a path to a page is "Settings › Page": what is still said the old way.
said = {w for w in words} | {x[1:-1] for f in ('wifi_sync.c', 'update.c', 'session.c') for x in re.findall(LIT, (here / 'src' / f).read_text(encoding='utf-8'))}
old = sorted(w for w in said if 'Music settings' in w or re.search(r'Settings, [A-Z]|\bin (?:Settings, )?Controls\b', w))
for w in old:
    print('old path:', w)
path = here / 'lang/strings.txt'
have = path.read_text(encoding='utf-8').split('\n') if path.exists() else []
have = [x for x in have if x]
# Settings' own words, each said in every language, by a line of its own even where it is the same.
unsaid = 0
for lang in sorted((here / 'lang').glob('??.txt')):
    lines = {x.partition('=')[0] for x in lang.read_text(encoding='utf-8').split('\n') if x.partition('=')[2]}
    for w in settings:
        if w not in have or (str(have.index(w) + 1) not in lines and w not in NAMED):
            print('unsaid:', lang.stem, w)
            unsaid += 1
if '--check' in sys.argv or old:
    sys.exit(1 if old or unsaid else 0)
new = [w for w in words if w not in have]
path.write_text('\n'.join(have + new) + '\n', encoding='utf-8')
print('strings', len(have) + len(new), 'new', len(new))
