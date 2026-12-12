#!/usr/bin/env python3
"""firmware_feed.py's checks: the feed it writes, what it refuses, and withdrawing a release (D330, Task 4).

  python3 tools/firmware_feed_test.py [WORK_DIR]

Every case makes its own keys and its own stand-in programs, so nothing here needs the build PC's development key or a
built Oasis: `update_file.py make` signs a small script that says which program it is, exactly as the C update test
does. The git time and tag the script reads come from a git repository this makes, so the real path through
`git show -s` is the one tested.
"""
from pathlib import Path
import base64, hashlib, json, os, shutil, subprocess, sys, tempfile

HERE = Path(__file__).resolve().parent
FEED = HERE / 'firmware_feed.py'
UPDATE_FILE = HERE / 'update_file.py'
checks = 0
commits = 0
failed = []


def check(ok, what):
    global checks
    checks += 1
    if not ok:
        failed.append(what)
        print(f'FAIL {what}')


def run(*args, cwd=None, keys=None):
    """firmware_feed.py with these arguments. Returns (rc, out)."""
    env = dict(os.environ)
    if keys:
        env['OASIS_UPDATE_KEYS_H'] = str(keys)
    p = subprocess.run([sys.executable, str(FEED), *[str(a) for a in args]], cwd=str(cwd or HERE), env=env,
                       capture_output=True, text=True, timeout=120)
    return p.returncode, p.stdout + p.stderr


def keygen(path):
    """A key pair: the file at path, and its public half in base64."""
    p = subprocess.run([sys.executable, str(UPDATE_FILE), 'keygen', str(path)], capture_output=True, text=True,
                       timeout=60, check=True)
    for line in p.stdout.splitlines():
        line = line.strip()
        if len(line) == 44 and line.endswith('='):
            return line
    raise AssertionError('keygen printed no public key: ' + p.stdout)


def keys_header(path, public_b64):
    """A stand-in src/update_keys.h whose development key is this one, for --trial."""
    raw = base64.b64decode(public_b64)
    body = ', '.join(f'0x{b:02x}' for b in raw)
    path.write_text('static const OasisUpdateKey OASIS_UPDATE_KEYS[] = {\n'
                    f'    {{"development", {{{body}}}}},\n}};\n', encoding='ascii')
    return path


def program(path, version, which, extra=64):
    """A stand-in program saying which it is, as update_file.py reads it."""
    head = (f'#!/bin/sh\nexit 0\nOASIS-PROGRAM-ID version={version} program={which}').encode('ascii') + b'\0'
    path.write_bytes(head + bytes((i * 37) & 0xff for i in range(extra)))


def update_bin(work, version, which, key, out=None):
    """oasis-update.bin for a stand-in program of this version, signed with key."""
    src = work / f'program-{which}'
    program(src, version, which)
    out = out or work / f'{which}-{version}.bin'
    subprocess.run([sys.executable, str(UPDATE_FILE), 'make', str(src), str(out), '--key', str(key)],
                   capture_output=True, text=True, timeout=60, check=True)
    return out


def repo(work, when='2026-12-10T15:00:00', tag=None):
    """A git repository with one commit at `when` (UTC), tagged if asked."""
    d = work / 'repo'
    d.mkdir(exist_ok=True)
    env = dict(os.environ, GIT_AUTHOR_DATE=f'{when}+0000', GIT_COMMITTER_DATE=f'{when}+0000',
               GIT_AUTHOR_NAME='t', GIT_AUTHOR_EMAIL='t@t', GIT_COMMITTER_NAME='t', GIT_COMMITTER_EMAIL='t@t')
    if not (d / '.git').is_dir():
        subprocess.run(['git', 'init', '-q', '-b', 'main'], cwd=d, check=True, timeout=60)
    global commits
    commits += 1
    (d / 'a.txt').write_text(f'{when} {commits}', encoding='ascii')
    subprocess.run(['git', 'add', 'a.txt'], cwd=d, check=True, timeout=60)
    subprocess.run(['git', 'commit', '-q', '-m', when], cwd=d, env=env, check=True, timeout=60)
    if tag:
        subprocess.run(['git', 'tag', '-f', tag], cwd=d, check=True, timeout=60, capture_output=True)
    return d


def feed_of(out, channel='beta'):
    return json.loads((out / f'{channel}.json').read_text(encoding='utf-8'))


def words_of(feed):
    """A feed as text without its files' sums: those are new every run, and now and then one has "f28" in it by chance."""
    return json.dumps([feed[k] for k in feed if k != 'releases'] + [
        {**r, 'files': [{k: v for k, v in f.items() if k != 'sha256'} for f in r['files']]} for r in feed['releases']])


# ---- the cases ----

NOTE = 'Wi-Fi comes back after sleep\n\n- New: Format card in Settings.\n- Fixed: Wi-Fi came back.'


def good_note(work):
    """A file holding a release's note in the form listeners read (docs/RELEASE-NOTES.md)."""
    path = work / 'good-note.txt'
    path.write_text(NOTE + '\n', encoding='utf-8')
    return path


def note_form(work):
    """A release needs a note of the form the apps draw; `notes` says what is wrong with one; a trial takes any."""
    key = work / 'k6.private'
    keygen(key)
    d = repo(work, '2026-12-12T09:00:00', 'v0.9.0-beta.2')
    one = update_bin(work, '0.9.0-beta.2', 'hiby', key)
    rc, said = run('make', '--channel', 'beta', '--out', work / 'out6', '--key', key, one, cwd=d)
    check(rc != 0 and 'note' in said, f'a release with no note is refused ({said.strip()[:70]})')
    rc, said = run('notes', good_note(work))
    check(rc == 0, f'notes passes a note of the form ({said.strip()[:70]})')
    bad = {
        'no headline': '- Fixed: Wi-Fi came back.',
        'headline is 61 characters': 'W' * 61 + '\n\n- Fixed: Wi-Fi came back.',
        'full stop': 'Wi-Fi comes back.\n\n- Fixed: Wi-Fi came back.',
        'no blank line': 'Wi-Fi comes back\n- Fixed: Wi-Fi came back.',
        'no changes': 'Wi-Fi comes back',
        'is not a change': 'Wi-Fi comes back\n\nWi-Fi came back after a sleep, because the switch was shared.',
        'is not a change"': 'Wi-Fi comes back\n\n- Changed: Wi-Fi came back.',
        'over five': 'Wi-Fi comes back\n\n' + '\n'.join(f'- Fixed: Thing {i}.' for i in range(6)),
        'out of order': 'Wi-Fi comes back\n\n- Fixed: Wi-Fi came back.\n- New: Format card in Settings.',
        'over 240': 'Wi-Fi comes back\n\n- Fixed: ' + 'W' * 241,
        'by number': 'Wi-Fi comes back\n\n- Fixed: Wi-Fi came back (#138).',
        'Markdown': 'Wi-Fi comes back\n\n- Fixed: **Wi-Fi** came back.',
    }
    for want, text in bad.items():
        path = work / 'bad-note.txt'
        path.write_text(text + '\n', encoding='utf-8')
        rc, said = run('notes', path)
        check(rc != 0 and want.rstrip('"') in said, f'notes refuses a note with {want.rstrip(chr(34))} ({said.strip()[-70:]})')
    rc, said = run('make', '--channel', 'beta', '--out', work / 'out6b', '--key', key, '--notes', path, one, cwd=d)
    check(rc != 0 and 'RELEASE-NOTES' in said, f'a release with a note of another form is refused ({said.strip()[:70]})')


def three_programs(work):
    """A feed of three programs' files has the design's fields, and check passes it; a changed byte fails."""
    key = work / 'k.private'
    public = keygen(key)
    d = repo(work, '2026-12-10T15:00:00', 'v0.9.0-beta.2')
    bins = [update_bin(work, '0.9.0-beta.2', w, key) for w in ('hiby', 'm1plus', 'f28')]
    notes = work / 'notes.txt'
    notes.write_text(NOTE + '\r\n', encoding='utf-8', newline='')
    out = work / 'out'
    rc, said = run('make', '--channel', 'beta', '--out', out, '--key', key, '--notes', notes, *bins, cwd=d)
    check(rc == 0, f'three programs: made ({said.strip()})')
    if rc:
        return
    feed = feed_of(out)
    check(feed.get('schema') == 1 and feed.get('app') == 'com.hifioasis.firmware' and feed.get('channel') == 'beta',
          f'three programs: schema, app and channel ({feed.get("app")})')
    check(len(feed['releases']) == 1, 'three programs: one release')
    r = feed['releases'][0]
    check(r['version'] == '0.9.0-beta.2', f'three programs: version ({r["version"]})')
    check(r['build'] == 202612101500, f'three programs: build is the commit time ({r["build"]})')
    check(r['date'] == '2026-12-10T15:00:00Z', f'three programs: date ({r["date"]})')
    check(r['notes'] == NOTE, f'three programs: notes ({r.get("notes")!r})')
    # The F28 is held back from the feeds (held_back below): its file is given, as a release's are, and left out.
    check({f['arch'] for f in r['files']} == {'hiby', 'm1plus'}, 'three programs: one file each, the held-back one left out')
    check('f28' in said and 'left out' in said, f'three programs: make says what it left out ({said.strip()})')
    check(not list(out.glob('*f28*')), 'three programs: no named copy of the held-back file')
    check(all(f['kind'] == 'firmware' for f in r['files']), 'three programs: kind is firmware')
    for f in r['files']:
        want = f'Oasis-Core-Firmware-Beta-0.9.0-beta.2-{f["arch"]}.bin'
        copied = out / f['name']
        check(f['name'] == want, f'three programs: name ({f["name"]})')
        check(copied.is_file() and copied.stat().st_size == f['size'], f'three programs: {f["arch"]} copied, its size')
        check(hashlib.sha256(copied.read_bytes()).hexdigest() == f['sha256'], f'three programs: {f["arch"]} sha256')
    sig = (out / 'beta.json.sig').read_text(encoding='ascii').strip()
    check(len(base64.b64decode(sig)) == 64, 'three programs: the sig is a signature in base64')
    rc, said = run('check', out / 'beta.json', '--public', public)
    check(rc == 0, f'three programs: check passes it ({said.strip()})')
    # A changed byte: the feed's own, then a file's.
    spoiled = work / 'spoiled'
    shutil.rmtree(spoiled, ignore_errors=True)
    shutil.copytree(out, spoiled)
    text = (spoiled / 'beta.json').read_text(encoding='utf-8')
    (spoiled / 'beta.json').write_text(text.replace('Wi-Fi came back.', 'Wi-Fi came back!'), encoding='utf-8')
    rc, said = run('check', spoiled / 'beta.json', '--public', public)
    check(rc != 0, 'a changed byte in the feed fails check')
    rc, said = run('check', out / 'beta.json', '--public', keygen(work / 'other.private'))
    check(rc != 0, 'the feed fails check against another key')


def refusals(work):
    """A +development file, two versions, two files of one program, a foreign key; a pre-release taken on stable (D335)."""
    key = work / 'k2.private'
    keygen(key)
    other = work / 'k2-other.private'
    keygen(other)
    out = work / 'out2'

    d = repo(work, '2026-12-11T09:00:00', 'v0.9.0-beta.2')
    dev = update_bin(work, '0.9.0-beta.2+development', 'hiby', key, out=work / 'dev.bin')
    rc, said = run('make', '--channel', 'beta', '--out', out, '--key', key, '--notes', good_note(work), dev, cwd=d)
    check(rc != 0 and 'development' in said, f'a +development file is refused ({said.strip()[:70]})')

    two = [update_bin(work, '0.9.0-beta.2', 'hiby', key), update_bin(work, '0.9.0-beta.3', 'm1plus', key)]
    rc, said = run('make', '--channel', 'beta', '--out', out, '--key', key, '--notes', good_note(work), *two, cwd=d)
    check(rc != 0, f'files of two versions are refused ({said.strip()[:70]})')

    same = [update_bin(work, '0.9.0-beta.2', 'hiby', key),
            update_bin(work, '0.9.0-beta.2', 'hiby', key, out=work / 'hiby-again.bin')]
    rc, said = run('make', '--channel', 'beta', '--out', out, '--key', key, '--notes', good_note(work), *same, cwd=d)
    check(rc != 0, f'two files of one program are refused ({said.strip()[:70]})')

    one = update_bin(work, '0.9.0-beta.2', 'hiby', key)
    rc, said = run('make', '--channel', 'stable', '--out', work / 'out2-stable', '--key', key,
                   '--notes', good_note(work), one, cwd=d)
    check(rc == 0 and (work / 'out2-stable' / 'Oasis-Core-Firmware-0.9.0-beta.2-hiby.bin').exists(),
          f'--channel stable takes a pre-release version, firmware having one line of releases (D335) ({said.strip()[:70]})')

    foreign = update_bin(work, '0.9.0-beta.2', 'f28', other, out=work / 'foreign.bin')
    rc, said = run('make', '--channel', 'beta', '--out', out, '--key', key, '--notes', good_note(work), one, foreign, cwd=d)
    check(rc != 0, f'a file not signed by the same key is refused ({said.strip()[:70]})')

    plain = repo(work, '2026-12-11T10:00:00')
    subprocess.run(['git', 'tag', '-d', 'v0.9.0-beta.2'], cwd=plain, capture_output=True, timeout=60)
    rc, said = run('make', '--channel', 'beta', '--out', out, '--key', key, '--notes', good_note(work), one, cwd=plain)
    check(rc != 0 and 'tag' in said.lower(), f'an untagged HEAD is refused ({said.strip()[:70]})')

    mismatched = repo(work, '2026-12-11T11:00:00', 'v0.9.0-beta.9')
    rc, said = run('make', '--channel', 'beta', '--out', out, '--key', key, '--notes', good_note(work), one, cwd=mismatched)
    check(rc != 0, f'a HEAD tagged for another version is refused ({said.strip()[:70]})')


def trial(work):
    """--trial takes an untagged HEAD and a +development file, and only with the development key."""
    key = work / 'k3.private'
    public = keygen(key)
    header = keys_header(work / 'update_keys.h', public)
    other = work / 'k3-other.private'
    keygen(other)
    out = work / 'out3'
    d = repo(work, '2026-12-12T08:30:00')
    subprocess.run(['git', 'tag', '-d', 'v0.9.0-beta.2'], cwd=d, capture_output=True, timeout=60)

    good = update_bin(work, '0.9.0-beta.2+development', 'hiby', key, out=work / 'trial.bin')
    rc, said = run('make', '--channel', 'beta', '--out', out, '--key', key, '--trial', good, cwd=d, keys=header)
    check(rc == 0, f'--trial takes an untagged HEAD and a +development file ({said.strip()[:90]})')
    if rc == 0:
        r = feed_of(out)['releases'][0]
        check(r['version'] == '0.9.0-beta.2+development', f'--trial keeps the version as it is ({r["version"]})')
        check(r['build'] == 202612120830, f'--trial: build is the commit time ({r["build"]})')

    stranger = update_bin(work, '0.9.0-beta.2+development', 'hiby', other, out=work / 'trial-other.bin')
    rc, said = run('make', '--channel', 'beta', '--out', work / 'out3b', '--key', other, '--trial', stranger, cwd=d,
                   keys=header)
    check(rc != 0 and 'development key' in said, f'--trial with another key is refused ({said.strip()[:70]})')

    rc, said = run('make', '--channel', 'beta', '--out', work / 'out3c', '--key', key, '--notes', good_note(work), good, cwd=d, keys=header)
    check(rc != 0, 'without --trial the same file and HEAD are refused')


def earlier(work):
    """--earlier keeps ten releases, newest first, refuses another key's feed and a build not above it."""
    key = work / 'k4.private'
    public = keygen(key)
    header = keys_header(work / 'keys4.h', public)
    out = work / 'out4'
    made = []
    for i in range(12):
        version = f'0.9.0-beta.{i + 1}+development'
        d = repo(work, f'2026-12-{13 + i:02d}T07:00:00')
        subprocess.run(['git', 'tag', '-d', 'v0.9.0-beta.2'], cwd=d, capture_output=True, timeout=60)
        one = update_bin(work, version, 'hiby', key, out=work / f'e-{i}.bin')
        args = ['make', '--channel', 'beta', '--out', out, '--key', key, '--trial', one]
        if made:
            args += ['--earlier', out / 'beta.json']
        rc, said = run(*args, cwd=d, keys=header)
        if rc:
            check(False, f'earlier: release {i + 1} ({said.strip()[:90]})')
            return
        made.append(version)
    feed = feed_of(out)
    check(len(feed['releases']) == 10, f'--earlier keeps ten releases ({len(feed["releases"])})')
    builds = [r['build'] for r in feed['releases']]
    check(builds == sorted(builds, reverse=True), f'--earlier: newest first ({builds})')
    check(feed['releases'][0]['version'] == made[-1], 'the newest release is this one')
    check(made[0] not in [r['version'] for r in feed['releases']], 'the oldest releases fall off the end')

    # A build not above the earlier feed's: the same commit again.
    d = repo(work, '2026-12-24T07:00:00')
    subprocess.run(['git', 'tag', '-d', 'v0.9.0-beta.2'], cwd=d, capture_output=True, timeout=60)
    one = update_bin(work, '0.9.0-beta.13+development', 'hiby', key, out=work / 'e-same.bin')
    older = repo(work, '2026-12-13T07:00:00')
    subprocess.run(['git', 'tag', '-d', 'v0.9.0-beta.2'], cwd=older, capture_output=True, timeout=60)
    rc, said = run('make', '--channel', 'beta', '--out', work / 'out4b', '--key', key, '--trial', one,
                   '--earlier', out / 'beta.json', cwd=older, keys=header)
    check(rc != 0 and 'build' in said.lower(), f'a build not above the earlier feed is refused ({said.strip()[:70]})')

    # An earlier feed signed by another key.
    stranger = work / 'k4-other.private'
    other_public = keygen(stranger)
    strangers = work / 'out4c'
    strangers.mkdir(exist_ok=True)
    shutil.copy(out / 'beta.json', strangers / 'beta.json')
    sign = subprocess.run([sys.executable, '-c',
                           'import sys; sys.path.insert(0, sys.argv[1]);'
                           'import update_file as u, base64, pathlib;'
                           'k = u.read_private(sys.argv[2]);'
                           'print(base64.b64encode(k.sign(pathlib.Path(sys.argv[3]).read_bytes())).decode())',
                           str(HERE), str(stranger), str(strangers / 'beta.json')],
                          capture_output=True, text=True, timeout=60, check=True)
    (strangers / 'beta.json.sig').write_text(sign.stdout.strip() + '\n', encoding='ascii')
    rc, said = run('check', strangers / 'beta.json', '--public', other_public)
    check(rc == 0, 'the stranger feed is a feed, signed by its own key')
    d = repo(work, '2026-12-25T07:00:00')
    subprocess.run(['git', 'tag', '-d', 'v0.9.0-beta.2'], cwd=d, capture_output=True, timeout=60)
    one = update_bin(work, '0.9.0-beta.14+development', 'hiby', key, out=work / 'e-14.bin')
    rc, said = run('make', '--channel', 'beta', '--out', work / 'out4d', '--key', key, '--trial', one,
                   '--earlier', strangers / 'beta.json', cwd=d, keys=header)
    check(rc != 0, f'an earlier feed signed by another key is refused ({said.strip()[:70]})')


def withdrawing(work):
    """withdraw marks the one release and leaves every other field as it was."""
    key = work / 'k5.private'
    public = keygen(key)
    header = keys_header(work / 'keys5.h', public)
    out = work / 'out5'
    for i, when in ((0, '2026-12-26T06:00:00'), (1, '2026-12-27T06:00:00')):
        d = repo(work, when)
        subprocess.run(['git', 'tag', '-d', 'v0.9.0-beta.2'], cwd=d, capture_output=True, timeout=60)
        one = update_bin(work, f'0.9.0-beta.{20 + i}+development', 'hiby', key, out=work / f'w-{i}.bin')
        args = ['make', '--channel', 'beta', '--out', out, '--key', key, '--trial', one]
        if i:
            args += ['--earlier', out / 'beta.json']
        rc, said = run(*args, cwd=d, keys=header)
        check(rc == 0, f'withdraw: release {i} made ({said.strip()[:80]})')
    before = feed_of(out)
    gone = work / 'out5b'
    rc, said = run('withdraw', out / 'beta.json', '0.9.0-beta.20+development', '--key', key, '--out', gone)
    check(rc == 0, f'withdraw runs ({said.strip()[:80]})')
    if rc:
        return
    after = feed_of(gone)
    marked = [r for r in after['releases'] if r.get('withdrawn')]
    check(len(marked) == 1 and marked[0]['version'] == '0.9.0-beta.20+development',
          f'withdraw marks the one release ({[r["version"] for r in marked]})')
    for was, now in zip(before['releases'], after['releases']):
        rest = {k: v for k, v in now.items() if k != 'withdrawn'}
        check(rest == was, f'withdraw leaves every other field as it was ({was["version"]})')
    check({k: v for k, v in after.items() if k != 'releases'} == {k: v for k, v in before.items() if k != 'releases'},
          'withdraw leaves the feed itself as it was')
    rc, said = run('check', gone / 'beta.json', '--public', public)
    check(rc == 0, f'the withdrawn feed is signed again ({said.strip()[:80]})')
    rc, said = run('withdraw', out / 'beta.json', '0.9.0-beta.99', '--key', key, '--out', work / 'out5c')
    check(rc != 0, 'withdrawing a version the feed does not have is refused')


def signed_by_hand(out, feed, key, channel='beta'):
    """A feed written and signed here, with the script's own two functions: the one way to have a feed that names a
    held-back program's files, as the feeds made before December 11, 2026 did."""
    sys.path.insert(0, str(HERE))
    import firmware_feed, update_file
    out.mkdir(parents=True, exist_ok=True)
    data = firmware_feed.feed_bytes(feed)
    (out / f'{channel}.json').write_bytes(data)
    (out / f'{channel}.json.sig').write_text(firmware_feed.sign(data, update_file.read_private(str(key))) + '\n',
                                             encoding='ascii')
    return out / f'{channel}.json'


def held_back(work):
    """The F28 is out of the feeds: make leaves its file out and drops it from the releases carried over, and
    hold-back takes it out of a feed already made, leaving every other field as it was."""
    key = work / 'k6.private'
    public = keygen(key)

    def a_file(version, which):
        return {'arch': which, 'kind': 'firmware', 'name': f'Oasis-Core-Firmware-Beta-{version}-{which}.bin',
                'size': 100 + len(which), 'sha256': hashlib.sha256(f'{version} {which}'.encode()).hexdigest()}

    old = {'schema': 1, 'app': 'com.hifioasis.firmware', 'channel': 'beta', 'releases': [
        {'version': '0.9.0-beta.3', 'build': 202612090000, 'date': '2026-12-09T00:00:00Z', 'notes': NOTE,
         'files': [a_file('0.9.0-beta.3', w) for w in ('f28', 'hiby', 'm1plus')]},
        {'version': '0.9.0-beta.2.1', 'build': 202612080000, 'date': '2026-12-08T00:00:00Z', 'notes': NOTE,
         'withdrawn': True, 'files': [a_file('0.9.0-beta.2.1', 'm1plus')]},
        {'version': '0.9.0-beta.2', 'build': 202612070000, 'date': '2026-12-07T00:00:00Z', 'notes': NOTE,
         'files': [a_file('0.9.0-beta.2', w) for w in ('f28', 'hiby')]},
        {'version': '0.9.0-beta.1', 'build': 202612060000, 'date': '2026-12-06T00:00:00Z', 'notes': NOTE,
         'files': [a_file('0.9.0-beta.1', 'f28')]}]}
    before = signed_by_hand(work / 'old', old, key)
    rc, said = run('check', before, '--public', public)
    check(rc == 0, f'held back: the feed made by hand is one ({said.strip()[:80]})')

    # hold-back: a feed already made, signed again without the held-back program.
    out = work / 'out6'
    rc, said = run('hold-back', before, '--key', key, '--out', out)
    check(rc == 0, f'hold-back runs ({said.strip()[:120]})')
    if rc:
        return
    after = feed_of(out)
    check('f28' not in words_of(after), 'hold-back: the feed no longer names the program anywhere')
    check([r['version'] for r in after['releases']] == ['0.9.0-beta.3', '0.9.0-beta.2.1', '0.9.0-beta.2'],
          f'hold-back: a release left with no files goes, the rest stay in order ({[r["version"] for r in after["releases"]]})')
    for now in after['releases']:
        was = next(r for r in old['releases'] if r['version'] == now['version'])
        check({k: v for k, v in now.items() if k != 'files'} == {k: v for k, v in was.items() if k != 'files'},
              f'hold-back leaves a release\'s other fields as they were ({now["version"]})')
        check(now['files'] == [f for f in was['files'] if f['arch'] != 'f28'],
              f'hold-back leaves the other files as they were ({now["version"]})')
    check({k: v for k, v in after.items() if k != 'releases'} == {k: v for k, v in old.items() if k != 'releases'},
          'hold-back leaves the feed itself as it was')
    check('3 files' in said and '1 release' in said, f'hold-back says what it took out ({said.strip()})')
    rc, said = run('check', out / 'beta.json', '--public', public)
    check(rc == 0, f'the feed is signed again ({said.strip()[:80]})')
    rc, said = run('hold-back', before, '--key', keygen_only(work / 'other6.private'), '--out', work / 'out6b')
    check(rc != 0, 'hold-back refuses a feed signed with another key')
    rc, said = run('hold-back', out / 'beta.json', '--key', key, '--out', work / 'out6c')
    check(rc == 0 and '0 files' in said, f'hold-back on a feed with nothing held back changes nothing ({said.strip()})')
    check((work / 'out6c' / 'beta.json').read_bytes() == (out / 'beta.json').read_bytes(),
          'hold-back: the same feed again, byte for byte')

    # make: the releases carried over from a feed made before lose the held-back files too.
    d = repo(work, '2026-12-10T15:00:00', 'v0.9.0-beta.4')
    bins = [update_bin(work, '0.9.0-beta.4', w, key) for w in ('hiby', 'f28')]
    out = work / 'out7'
    rc, said = run('make', '--channel', 'beta', '--out', out, '--key', key, '--notes', good_note(work),
                   '--earlier', before, *bins, cwd=d)
    check(rc == 0, f'held back: a release on top of the old feed is made ({said.strip()[:120]})')
    if rc == 0:
        feed = feed_of(out)
        check('f28' not in words_of(feed), 'held back: nothing carried over names the program')
        check([r['version'] for r in feed['releases']] == ['0.9.0-beta.4', '0.9.0-beta.3', '0.9.0-beta.2.1', '0.9.0-beta.2'],
              f'held back: the releases carried over ({[r["version"] for r in feed["releases"]]})')
        rc, said = run('check', out / 'beta.json', '--public', public)
        check(rc == 0, f'held back: that feed checks ({said.strip()[:80]})')

    # make: a release of the held-back program alone has nothing to say.
    d = repo(work, '2026-12-11T15:00:00', 'v0.9.0-beta.5')
    only = update_bin(work, '0.9.0-beta.5', 'f28', key)
    rc, said = run('make', '--channel', 'beta', '--out', work / 'out8', '--key', key, '--notes', good_note(work), only,
                   cwd=d)
    check(rc != 0 and 'held back' in said, f'held back: a release of that program alone is refused ({said.strip()[:120]})')
    check(not (work / 'out8' / 'beta.json').exists(), 'held back: and no feed is written')


def keygen_only(path):
    keygen(path)
    return path


def main():
    if not FEED.is_file():
        sys.exit(f'FAIL no such module: {FEED}')
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix='firmware-feed-test-'))
    root.mkdir(parents=True, exist_ok=True)
    for case in (three_programs, refusals, trial, earlier, withdrawing, held_back, note_form):
        work = root / case.__name__
        shutil.rmtree(work, ignore_errors=True)
        work.mkdir(parents=True)
        case(work)
    if failed:
        print(f'OASIS_FIRMWARE_FEED_TEST_FAILED {len(failed)} of {checks} checks')
        for f in failed:
            print('  ' + f)
        sys.exit(1)
    print(f'OASIS_FIRMWARE_FEED_TEST_OK {checks} checks')


if __name__ == '__main__':
    main()
