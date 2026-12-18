#!/usr/bin/env python3
"""Makes src/clock_zones.inc, the time zones Oasis knows, from the tz database: every zone's name with its rule (the
POSIX string that ends its file), the spells that rule does not say, and the places to choose from. Linux, with the
distribution's tzdata:

    python3 tools/zones-gen.py            # write it, from /usr/share/zoneinfo
    python3 tools/zones-gen.py check      # is it what this tzdata makes

Run it before a release, with tzdata up to date: where a place changes its rules, a player is right only from the next
firmware on. Move SINCE up then, so that spells gone by leave the table."""
import os
import re
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

SINCE = datetime(2026, 10, 1, tzinfo=timezone.utc)
UNTIL = datetime(2038, 1, 1, tzinfo=timezone.utc)
ROOT = Path('/usr/share/zoneinfo')
OUT = Path(__file__).resolve().parent.parent / 'src/clock_zones.inc'
# A zone's own place where its name in the database is not how it is written, or is another's too.
NAMES = {
    'America/Argentina/San_Juan': 'San Juan, Arg.', 'America/Indiana/Knox': 'Knox, IN',
    'America/Indiana/Marengo': 'Marengo, IN', 'America/Indiana/Petersburg': 'Petersburg, IN',
    'America/Indiana/Tell_City': 'Tell City, IN', 'America/Indiana/Vevay': 'Vevay, IN',
    'America/Indiana/Vincennes': 'Vincennes, IN', 'America/Indiana/Winamac': 'Winamac, IN',
    'America/Kentucky/Monticello': 'Monticello, KY', 'America/North_Dakota/Beulah': 'Beulah, ND',
    'America/North_Dakota/Center': 'Center, ND', 'America/North_Dakota/New_Salem': 'New Salem, ND',
    'America/St_Johns': "St. John's", 'America/St_Barthelemy': 'St. Barthelemy', 'America/St_Kitts': 'St. Kitts',
    'America/St_Lucia': 'St. Lucia', 'America/St_Thomas': 'St. Thomas', 'America/St_Vincent': 'St. Vincent',
    'America/Cayman': 'Cayman Islands', 'Atlantic/St_Helena': 'St. Helena', 'Atlantic/Canary': 'Canary Islands',
    'Atlantic/Faroe': 'Faroe Islands', 'Antarctica/DumontDUrville': "Dumont d'Urville", 'Australia/Lord_Howe': 'Lord Howe',
    'Asia/Ho_Chi_Minh': 'Ho Chi Minh City', 'Indian/Christmas': 'Christmas Island', 'Indian/Cocos': 'Cocos Islands',
    'Pacific/Chatham': 'Chatham Islands', 'Pacific/Easter': 'Easter Island', 'Pacific/Norfolk': 'Norfolk Island',
    'Pacific/Wake': 'Wake Island',
}
# Large cities, and names people look for, that the database files under another city.
MORE = {
    'America/New_York': 'Atlanta, Baltimore, Boston, Charlotte, Cleveland, Columbus, Miami, Orlando, Philadelphia, Pittsburgh, '
                        'Tampa, Washington',
    'America/Chicago': 'Austin, Dallas, Houston, Kansas City, Memphis, Milwaukee, Minneapolis, Nashville, New Orleans, '
                       'Oklahoma City, San Antonio, St. Louis',
    'America/Denver': 'Albuquerque, Salt Lake City',
    'America/Los_Angeles': 'Las Vegas, Portland, Sacramento, San Diego, San Francisco, Seattle',
    'America/Toronto': 'Hamilton, Montreal, Ottawa, Quebec City', 'America/Edmonton': 'Calgary', 'America/Vancouver': 'Victoria',
    'America/Regina': 'Saskatoon', 'America/St_Johns': 'Newfoundland', 'America/Mexico_City': 'Guadalajara, Puebla',
    'America/Sao_Paulo': 'Belo Horizonte, Brasilia, Curitiba, Porto Alegre, Rio de Janeiro',
    'America/Bogota': 'Medellin', 'America/Guayaquil': 'Quito', 'Pacific/Honolulu': 'Hawaii',
    'Europe/London': 'Birmingham, Cardiff, Edinburgh, Glasgow, Leeds, Liverpool, Manchester', 'Europe/Dublin': 'Cork',
    'Europe/Berlin': 'Cologne, Dusseldorf, Frankfurt, Hamburg, Munich, Stuttgart',
    'Europe/Paris': 'Bordeaux, Lyon, Marseille, Toulouse', 'Europe/Madrid': 'Barcelona, Seville, Valencia',
    'Europe/Rome': 'Florence, Milan, Naples, Turin, Venice', 'Europe/Amsterdam': 'Rotterdam, The Hague',
    'Europe/Brussels': 'Antwerp', 'Europe/Zurich': 'Basel, Geneva', 'Europe/Warsaw': 'Gdansk, Krakow, Wroclaw',
    'Europe/Prague': 'Brno', 'Europe/Lisbon': 'Porto', 'Europe/Stockholm': 'Gothenburg', 'Europe/Oslo': 'Bergen',
    'Europe/Copenhagen': 'Aarhus', 'Europe/Moscow': 'St. Petersburg', 'Europe/Istanbul': 'Ankara, Izmir',
    'Europe/Kyiv': 'Lviv, Odesa', 'Europe/Athens': 'Thessaloniki',
    'Asia/Shanghai': 'Beijing, Chengdu, Chongqing, Guangzhou, Hangzhou, Harbin, Nanjing, Shenzhen, Wuhan, Xiamen',
    'Asia/Kolkata': 'Bengaluru, Chennai, Hyderabad, Mumbai, New Delhi', 'Asia/Karachi': 'Islamabad, Lahore',
    'Asia/Dhaka': 'Chittagong', 'Asia/Tokyo': 'Fukuoka, Nagoya, Osaka, Sapporo', 'Asia/Seoul': 'Busan', 'Asia/Taipei': 'Kaohsiung',
    'Asia/Ho_Chi_Minh': 'Da Nang', 'Asia/Bangkok': 'Hanoi', 'Asia/Manila': 'Cebu', 'Asia/Jakarta': 'Bandung, Surabaya',
    'Asia/Makassar': 'Bali', 'Asia/Kuala_Lumpur': 'Penang', 'Asia/Dubai': 'Abu Dhabi', 'Asia/Riyadh': 'Jeddah, Mecca',
    'Asia/Jerusalem': 'Haifa, Tel Aviv', 'Asia/Almaty': 'Astana', 'Africa/Johannesburg': 'Cape Town, Durban, Pretoria',
    'Africa/Lagos': 'Abuja', 'Africa/Casablanca': 'Marrakesh, Rabat', 'Africa/Cairo': 'Alexandria',
    'Australia/Sydney': 'Canberra', 'Australia/Brisbane': 'Gold Coast', 'Pacific/Auckland': 'Christchurch, Wellington',
    'Pacific/Apia': 'Samoa',
}
MORE = [(name, zone) for zone, names in MORE.items() for name in names.split(', ')] + [('San Juan, PR', 'America/Puerto_Rico')]


def footer(name):
    return (ROOT / name).read_bytes().rstrip(b'\n').rsplit(b'\n', 1)[1].decode('ascii')


def east(text):
    """A POSIX offset, which counts westward, as seconds east."""
    parts = [int(x) for x in text.lstrip('+-').split(':')]
    return (1 if text.startswith('-') else -1) * sum(v * 60 ** (2 - i) for i, v in enumerate(parts))


def forward(rule):
    """A rule that calls winter the exception (Dublin's), said the usual way round."""
    m = re.fullmatch(r'(<[^>]+>|[A-Za-z]+)([-+0-9:]+)(<[^>]+>|[A-Za-z]+)([-+0-9:]*),([^,]+),([^,]+)', rule)
    if not m:
        return rule
    a, a_off, b, b_off, start, end = m.groups()
    if not b_off or east(b_off) >= east(a_off):
        return rule
    return f'{b}{b_off}{a}{a_off},{end},{start}'


TZ_NOW = [None]


def offset(tz, at):
    if TZ_NOW[0] != tz:
        os.environ['TZ'] = TZ_NOW[0] = tz
        time.tzset()
    return time.localtime(at).tm_gmtoff


def spells(name, rule):
    """Where the zone's file and its rule differ, as (from, until, minutes)."""
    first, last, step = int(SINCE.timestamp()), int(UNTIL.timestamp()), 3 * 3600
    file = [offset(':' + name, t) for t in range(first, last, step)]
    said = [offset(rule, t) for t in range(first, last, step)]
    out, at = [], None
    def edge(low, high, like_high):  # the first moment that is as `high` is
        while high - low > 1:
            mid = (low + high) // 2
            low, high = (low, mid) if like_high(mid) else (mid, high)
        return high
    for i, (f, s) in enumerate(zip(file, said)):
        t = first + i * step
        if at and (f == s or f != at[1]):
            was = at[1]
            out.append((at[0], edge(t - step, t, lambda m: offset(':' + name, m) in (offset(rule, m),) or offset(':' + name, m) != was),
                        was // 60))
            at = None
        if not at and f != s:
            at = (t if i == 0 else edge(t - step, t, lambda m: offset(':' + name, m) != offset(rule, m)), f)
    if at:
        out.append((at[0], last, at[1] // 60))
    return out


def make():
    version, links = None, {}
    for text in (ROOT / 'tzdata.zi').read_text(encoding='utf-8').splitlines():
        if text.startswith('# version '):
            version = text.split()[2]
        parts = text.split()
        if len(parts) == 3 and parts[0] == 'L':
            links[parts[2]] = parts[1]
    cities = [x.split('\t')[2].strip() for x in (ROOT / 'zone.tab').read_text(encoding='utf-8').splitlines() if x[0] != '#']
    def target(name):
        while not (ROOT / name).exists():
            name = links[name]
        return name
    # The names a zone may go by, the older ones too, as whoever says where the player is may answer with any.
    rules = {n: forward(footer(target(n))) for n in set(cities) | set(links) | {'Etc/UTC', 'UTC'}}
    found = {}
    for n in rules:
        key = ((ROOT / target(n)).read_bytes(), rules[n])
        if key not in found:
            found[key] = spells(target(n), rules[n])
        rules[n] = (rules[n], found[key])
    zones = sorted(rules)
    number = {n: i for i, n in enumerate(zones)}
    texts = sorted({r for r, _ in rules.values()})
    assert len(texts) < 256
    places = [(NAMES.get(n, n.rsplit('/', 1)[1].replace('_', ' ')), n, True) for n in cities] + [(p, n, False) for p, n in MORE]
    names = [p[0].lower() for p in places]
    assert len(names) == len(set(names)), {n for n in names if names.count(n) > 1}
    assert all(n.isascii() and len(n) < 48 for n in names + zones)
    places.sort(key=lambda p: p[0].lower())
    day = '%Y-%m-%d %H:%M'
    out = [f'/* Made by tools/zones-gen.py from tzdata {version}: do not edit. */', f'#define ZONES_TZDATA "{version}"',
           'typedef struct {', '    const char *zone;', '    unsigned char rule;', '} ZoneEntry;',
           '/* Offset minutes from one moment until another, where the zone\'s rule says otherwise. */',
           'typedef struct {', '    short zone, minutes;', '    long long from, until;', '} ZoneOnce;',
           'typedef struct {', '    const char *name;', '    short zone;', '    bool own; /* the zone\'s own city */', '} ZonePlace;',
           'static const char *const ZONE_RULES[] = {'] + [f'    "{r}",' for r in texts] + ['};']
    out += ['static const ZoneEntry ZONES[] = {'] + [f'    {{"{n}", {texts.index(rules[n][0])}}},' for n in zones] + ['};']
    out += [f'/* From {SINCE:%Y-%m-%d} to {UNTIL:%Y-%m-%d}. */', 'static const ZoneOnce ZONE_ONCE[] = {']
    for n in zones:
        for a, b, minutes in rules[n][1]:
            said = [datetime.fromtimestamp(t, timezone.utc).strftime(day) for t in (a, b)]
            out.append(f'    {{{number[n]}, {minutes}, {a}, {b}}}, /* {n}, {said[0]} to {said[1]} UTC */')
    out += ['};', 'static const ZonePlace PLACES[] = {']
    out += [f'    {{"{p}", {number[z]}, {"true" if own else "false"}}},' for p, z, own in places] + ['};']
    print(f'tzdata {version}: {len(zones)} zones, {len(texts)} rules, {len(places)} places')
    return version, '\n'.join(out) + '\n'


version, text = make()
if sys.argv[1:] == ['check']:
    had = OUT.read_text(encoding='utf-8')
    if had == text:
        print('clock_zones.inc agrees')
    elif f'ZONES_TZDATA "{version}"' not in had:
        print(f"clock_zones.inc is from another tzdata than this computer's {version}: not compared")
    else:
        sys.exit('clock_zones.inc is not what tools/zones-gen.py makes')
else:
    OUT.write_text(text, encoding='utf-8', newline='\n')
