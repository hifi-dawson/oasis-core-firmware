#!/usr/bin/env python3
"""The firmware's feed, made and signed on the PC (D330, docs/FIRMWARE-UPDATES-PLAN.md Task 4).

  firmware_feed.py make --channel stable|beta --out DIR --key PRIVATE [--earlier FEED] [--notes FILE] [--trial]
                        [--image KEY=PATH]… UPDATE.bin…
  firmware_feed.py withdraw FEED VERSION --key PRIVATE --out DIR
  firmware_feed.py hold-back FEED --key PRIVATE --out DIR
  firmware_feed.py check FEED --public KEY
  firmware_feed.py notes FILE

`make` writes `<channel>.json`, `<channel>.json.sig` and a named copy of each file given, into DIR. The files are the
`oasis-update.bin`s of one release, one for each program (`update_file.py make`), and they are read as a player reads
them: each must be whole and signed by the same key this feed is signed with, and say the same version.

The feed is Windows' schema 1 (`UpdateFeed` in Oasis-player-windows), so the update service serves it and every app
reads it with the code it already has:

    {"schema": 1, "app": "com.hifioasis.firmware", "channel": "beta",
     "releases": [{"version": "0.9.0-beta.2", "build": 202612101500, "date": "2026-12-10T15:00:00Z", "notes": "…",
                   "files": [{"arch": "hiby", "kind": "firmware",
                              "name": "Oasis-Core-Firmware-Beta-0.9.0-beta.2-hiby.bin",
                              "size": 6196804, "sha256": "…"}]}]}

`arch` is the program (`hiby`, `m1plus`, `f28`) and `kind` is `firmware`. `size` and `sha256` are the `.bin`'s own, as
an app checks what it downloaded, not the program inside it. A release of stable names its files
`Oasis-Core-Firmware-<version>-<program>.bin`, beta `Oasis-Core-Firmware-Beta-<version>-<program>.bin`; a character a
feed may not name a file by is written as `-`, so a `+development` version still gives a name an app will take.

Firmware has one line of releases (D335, the user, 2026-12-05): each release, `0.9.0-beta.2` as much as `1.0.0`, is made
for both channels from the same files, so the stable and the Beta apps alike bring it. Either channel takes a version
with a pre-release part.

`--image KEY=PATH`, any number of times, names one of the release's install images: the file at PATH, for the player KEY
(`rs2ii`, `r1`, `r3proii`, `ap80max` or `m1plus`). Its entry follows the update files, in the order given, with `arch`
KEY and `kind` `image`:

    {"arch": "r1", "kind": "image", "name": "Oasis-Core-Firmware-Beta-0.9.0-beta.2-r1-install.upt",
     "size": 45262848, "sha256": "…"}

The name is `.upt`, or `.bin` for `m1plus`, with `Beta-` in the beta list as the update files have. An image is not
copied to `--out`: its bytes are published on the public release, where the update service sends an app for them, and
the list's signature over its SHA-256 is the only check it gets. No reader takes an image for a program's update. `make`
refuses a key that is no player's or is given twice, a PATH that is missing or empty, an image whose program has no
update file in this release, one that is the same file as an update file or another image, and, outside `--trial`, any
image for a version that is not three numbers with at most one `-<lowercase letters>.<number>` and one more `.<number>`
(each number four digits at most, the letters ten), since the update service would serve no list naming it.

No list over 65,536 bytes is written, by `make`, `withdraw` or `hold-back`: a player reads none longer. A refused command
leaves the folder given as `--out` as it was.

`build` and `date` are HEAD's commit time in UTC (`git show -s --format=%ct HEAD`), so `build` only goes up. HEAD must
carry the tag `v<version>` of the version its files say, as D315 has it — an untagged HEAD, or one tagged for another
version, is refused, since a feed that claims a version built from some other commit is worse than no feed.

`--earlier FEED` carries the last releases over: the feed given must be signed by this key, this release's `build` must
be above every build in it, and the ten newest releases are kept, newest first.

`--notes FILE` is the release's note, which listeners read in the apps and on the site: a headline, a blank line, then
`- New: …`, `- Improved: …` or `- Fixed: …` lines, as docs/RELEASE-NOTES.md has it. A release without one, or with one of
another form, is refused; `notes FILE` says whether a file is one. A `--trial` feed may have any note or none.

`--trial`, for Part E's first three steps, is the one way to make a feed without a release: it takes an untagged HEAD
and `+development` files, and refuses any key but the development key, whose public half is `src/update_keys.h`'s (the
test points `OASIS_UPDATE_KEYS_H` at a header of its own).

`withdraw` marks one release `"withdrawn": true` and signs the feed again, leaving every other field as it was. An app
offers no withdrawn release.

A program in `HELD_BACK` (the F28, for now) is in no feed: `make` takes its file with the others, as a release's are
given, leaves it out and says so, writes no named copy of it, and drops its files from the releases it carries over.
`hold-back` does the same to a feed already made and signs it again, every other field as it was; a release left with
no file goes. Both feeds are read by anyone, which is why.

`check` says whether a feed is one, and signed by the key given: the `.sig` beside it, then every field, as Windows'
reader judges them; an image must have a player's key and the name `make` gives it. It prints each release's files.

Needs Python 3.10 or newer and the `cryptography` package, as `update_file.py` does.
"""
from pathlib import Path
import argparse, base64, hashlib, json, os, re, shutil, subprocess, sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import update_file  # noqa: E402  (beside this script)

APP = 'com.hifioasis.firmware'
SCHEMA = 1
KEEP = 10
CHANNELS = ('stable', 'beta')
FILE_NAME = re.compile(r'[A-Za-z0-9][A-Za-z0-9._-]{0,199}')  # Windows' own rule for a name a feed may give a file
HEX64 = re.compile(r'[0-9a-f]{64}')
KEYS_H = Path(__file__).resolve().parent.parent / 'src' / 'update_keys.h'
DEVELOPMENT = re.compile(r'\{\s*"development"\s*,\s*\{([^}]*)\}', re.S)
# Programs whose files no feed names, for now (the owner's word of December 11, 2026; docs/BUILD-AND-TEST.md). `make`
# leaves such a file out, and out of the releases it carries over; `hold-back` takes them out of a feed already made.
# A player of such a program is updated from a file put on its card (session.py) until this is empty again.
# Files are taken out by their arch alone, so holding hiby back would leave its players' install images (rs2ii, r1, r3proii,
# ap80max) in the lists; the M1 Plus's image has its program's arch and goes with it.
HELD_BACK = ('f28',)
# The players an install image is for (the player table's `image`), and the program each of them runs.
IMAGE_PROGRAM = {'rs2ii': 'hiby', 'r1': 'hiby', 'r3proii': 'hiby', 'ap80max': 'hiby', 'm1plus': 'm1plus'}
# The versions the update service takes in a list that names an image (oasis-updates); a release of any other has none.
IMAGE_VERSION = re.compile(r'[0-9]{1,4}(\.[0-9]{1,4}){2}(-[a-z]{1,10}\.[0-9]{1,4}(\.[0-9]{1,4})?)?')
LONGEST = 64 * 1024  # the longest list a player reads (FEED_LONGEST, src/update_feed.h)


CHANGE = re.compile(r'- (New|Improved|Fixed): (\S.*)')
KINDS = ('New', 'Improved', 'Fixed')


def note_problems(text):
    """What is wrong with a release's note, in plain words; nothing when it has the form of docs/RELEASE-NOTES.md:
    a headline, a blank line, then one to five lines of `- New: …`, `- Improved: …` or `- Fixed: …`, in that order.
    Listeners read it in the apps and on the site, so reasons, pull-request numbers and Markdown stay out of it."""
    lines = text.replace('\r\n', '\n').strip().split('\n')
    wrong = []
    head = lines[0].strip()
    if not head or CHANGE.fullmatch(head) or head.startswith('-'):
        return ['it has no headline: the first line says what the release brings, in a few words']
    if len(head) > 60:
        wrong.append(f'its headline is {len(head)} characters, over 60')
    if head.endswith('.'):
        wrong.append('its headline ends in a full stop')
    if len(lines) > 1 and lines[1].strip():
        wrong.append('no blank line follows the headline')
    changes = []
    for line in (l.strip() for l in lines[1:]):
        if not line:
            continue
        m = CHANGE.fullmatch(line)
        if not m:
            wrong.append(f'"{line[:40]}" is not a change: each begins "- New: ", "- Improved: " or "- Fixed: "')
            continue
        changes.append(m.group(1))
        if len(m.group(2)) > 240:
            wrong.append(f'a change is {len(m.group(2))} characters, over 240: "{line[:40]}…"')
    if not changes:
        wrong.append('it has no changes')
    if len(changes) > 5:
        wrong.append(f'it has {len(changes)} changes, over five')
    if changes != sorted(changes, key=KINDS.index):
        wrong.append('its changes are out of order: every New, then every Improved, then every Fixed')
    if re.search(r'#\d', text):
        wrong.append('it names a pull request or issue by number')
    if '**' in text or '`' in text:
        wrong.append('it has Markdown in it (** or `)')
    return wrong


def notes(args):
    wrong = note_problems(Path(args.file).read_text(encoding='utf-8'))
    if wrong:
        raise Refused(f'{args.file} is not a release note as docs/RELEASE-NOTES.md has it: ' + '; '.join(wrong))
    print(f'{args.file}: a release note')


class Refused(Exception):
    """Something the feed will not say."""


def git(args, where):
    p = subprocess.run(['git', *args], cwd=str(where), capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise Refused(f'git {" ".join(args)}: {p.stderr.strip() or "it failed"}')
    return p.stdout.strip()


def head_time(where):
    """HEAD's commit time: (build, date) as the feed says them."""
    import datetime
    at = datetime.datetime.fromtimestamp(int(git(['show', '-s', '--format=%ct', 'HEAD'], where)),
                                         datetime.timezone.utc)
    return int(at.strftime('%Y%m%d%H%M')), at.strftime('%Y-%m-%dT%H:%M:%SZ')


def head_tags(where):
    said = git(['tag', '--points-at', 'HEAD'], where)
    return [t for t in said.splitlines() if t]


def development_public():
    """The development key's public half, from src/update_keys.h."""
    path = Path(os.environ.get('OASIS_UPDATE_KEYS_H') or KEYS_H)
    found = DEVELOPMENT.search(path.read_text(encoding='utf-8'))
    if not found:
        raise Refused(f'{path}: no development key in it')
    raw = bytes(int(b, 16) for b in re.findall(r'0x([0-9a-fA-F]{2})', found.group(1)))
    if len(raw) != 32:
        raise Refused(f'{path}: its development key is {len(raw)} bytes, not 32')
    return raw


def sign(data, key):
    return base64.b64encode(key.sign(data)).decode('ascii')


def verify(data, signature, public):
    from cryptography.exceptions import InvalidSignature
    ed25519, _ = update_file._ed25519()
    try:
        ed25519.Ed25519PublicKey.from_public_bytes(public).verify(base64.b64decode(signature.strip(), validate=True),
                                                                  data)
    except (InvalidSignature, ValueError):
        return False
    return True


def feed_bytes(feed):
    return (json.dumps(feed, indent=1, ensure_ascii=False) + '\n').encode('utf-8')


def list_bytes(feed):
    """The bytes of a list about to be written. Raises Refused for one longer than a player reads."""
    data = feed_bytes(feed)
    if len(data) > LONGEST:
        raise Refused(f'this list is {len(data)} bytes, over the {LONGEST} a player reads')
    return data


def read_feed(path, public):
    """A feed and its `.sig` beside it, signed by this key. Raises Refused."""
    path = Path(path)
    data = path.read_bytes()
    sig = Path(str(path) + '.sig')
    if not sig.is_file():
        raise Refused(f'{sig}: the feed has no signature beside it')
    if not verify(data, sig.read_text(encoding='ascii'), public):
        raise Refused(f'{path}: its signature is not good for this key')
    return judge(json.loads(data.decode('utf-8')), path)


def judge(feed, where):
    """Every field, as Windows' reader judges them. Raises Refused."""
    if not isinstance(feed, dict) or feed.get('schema') != SCHEMA:
        raise Refused(f'{where}: not a schema {SCHEMA} feed')
    if not isinstance(feed.get('app'), str) or not isinstance(feed.get('channel'), str):
        raise Refused(f'{where}: no app or no channel')
    if not isinstance(feed.get('releases'), list):
        raise Refused(f'{where}: no releases')
    for r in feed['releases']:
        if not isinstance(r, dict) or not isinstance(r.get('version'), str) or not r['version']:
            raise Refused(f'{where}: a release with no version')
        if not isinstance(r.get('build'), int) or isinstance(r.get('build'), bool) or r['build'] <= 0:
            raise Refused(f'{where}: {r["version"]} has no build')
        if not isinstance(r.get('files'), list) or not r['files']:
            raise Refused(f'{where}: {r["version"]} has no files')
        for f in r['files']:
            if not isinstance(f, dict) or not all(isinstance(f.get(k), str) for k in ('arch', 'kind', 'name', 'sha256')):
                raise Refused(f'{where}: {r["version"]} has a file that cannot be read')
            if not FILE_NAME.fullmatch(f['name']) or '..' in f['name']:
                raise Refused(f'{where}: {f["name"]!r} is not a name a feed may give a file')
            if not HEX64.fullmatch(f['sha256'].lower()):
                raise Refused(f'{where}: {f["name"]} has no SHA-256')
            if not isinstance(f.get('size'), int) or isinstance(f.get('size'), bool) or f['size'] <= 0:
                raise Refused(f'{where}: {f["name"]} has no size')
            if f['kind'] == 'image':
                if f['arch'] not in IMAGE_PROGRAM:
                    raise Refused(f'{where}: {f["name"]} is an image for {f["arch"]!r}, which is no player')
                if f['name'] != image_name(feed['channel'], r['version'], f['arch']):
                    raise Refused(f'{where}: {f["name"]} is not the name of the image of {r["version"]} '
                                  f'for {f["arch"]}')
    return feed


def without_held_back(releases):
    """These releases with no file of a held-back program, every other field as it was: (releases, files taken out,
    versions of the releases that had no other file and so are gone)."""
    kept, taken, gone = [], 0, []
    for r in releases:
        files = [f for f in r['files'] if f.get('arch') not in HELD_BACK]
        taken += len(r['files']) - len(files)
        if files:
            kept.append({**r, 'files': files})
        else:
            gone.append(r['version'])
    return kept, taken, gone


def name_start(channel, version):
    part = 'Oasis-Core-Firmware-' + ('' if channel == 'stable' else 'Beta-')
    return part + re.sub(r'[^A-Za-z0-9._-]', '-', version)


def file_name(channel, version, program):
    return f'{name_start(channel, version)}-{program}.bin'


def image_name(channel, version, key):
    return f'{name_start(channel, version)}-{key}-install.{"bin" if key == "m1plus" else "upt"}'


def image_entries(given, channel, version, updates):
    """The list's entries for the `--image KEY=PATH`s given, in that order; `updates` are this release's update files'
    entries. Raises Refused."""
    entries = []
    seen = {f['sha256']: f'the update file for {f["arch"]}' for f in updates}
    for pair in given:
        key, eq, path = pair.partition('=')
        if not eq:
            raise Refused(f'--image {pair}: not KEY=PATH')
        if key not in IMAGE_PROGRAM:
            raise Refused(f'--image {pair}: {key!r} is no player\'s key ({", ".join(IMAGE_PROGRAM)})')
        if any(f['arch'] == key for f in entries):
            raise Refused(f'--image is given twice for {key}')
        if not Path(path).is_file() or not Path(path).stat().st_size:
            raise Refused(f'--image {pair}: the file is missing or empty')
        if not any(f['arch'] == IMAGE_PROGRAM[key] for f in updates):
            raise Refused(f'--image {pair}: this release has no update file for {IMAGE_PROGRAM[key]}, which {key} runs')
        data = Path(path).read_bytes()
        sha256 = hashlib.sha256(data).hexdigest()
        if sha256 in seen:
            raise Refused(f'--image {pair}: the same file as {seen[sha256]}')
        seen[sha256] = f'the image for {key}'
        entries.append({'arch': key, 'kind': 'image', 'name': image_name(channel, version, key), 'size': len(data),
                        'sha256': sha256})
    return entries


def make(args):
    key = update_file.read_private(args.key)
    public = update_file.public_of(key)
    if args.trial and public != development_public():
        raise Refused('--trial signs with the development key alone, and this is another key')

    said = {}
    for path in args.files:
        lines = update_file.check(path, public)  # whole, and signed by this very key
        program, version = lines['program'], lines['version']
        if program in said:
            raise Refused(f'two files say they are {program}: {said[program][0]} and {path}')
        said[program] = (Path(path), version)
    left_out = sorted(p for p in said if p in HELD_BACK)
    if left_out and len(left_out) == len(said):
        raise Refused(f'{", ".join(left_out)} is held back from the feeds (HELD_BACK), and no other program\'s file '
                      'was given: there is nothing for a feed to say')
    versions = {v for _, v in said.values()}
    if len(versions) != 1:
        raise Refused('the files say more than one version: ' + ', '.join(sorted(versions)))
    version = versions.pop()
    if '+' in version and not args.trial:
        raise Refused(f'{version} is a development build; a release is built from a tagged commit (--trial takes one)')
    if args.image and not args.trial and not IMAGE_VERSION.fullmatch(version):
        raise Refused(f'{version} can name no image: the update service takes a version such as 1.0.0, 0.9.0-beta.21 or '
                      '0.9.0-beta.10.1 in a list with one, and no other')
    where = Path.cwd()
    build, date = head_time(where)
    tags = head_tags(where)
    if not args.trial:
        if not tags:
            raise Refused('HEAD carries no tag: a release is built from the commit tagged v<VERSION> (D315)')
        if f'v{version}' not in tags:
            raise Refused(f'HEAD is tagged {", ".join(tags)}, not v{version}, which its files say they are')

    releases = []
    if args.earlier:
        earlier = read_feed(args.earlier, public)
        if earlier.get('channel') != args.channel:
            raise Refused(f'{args.earlier} is the {earlier.get("channel")} feed, not {args.channel}')
        for r in earlier['releases']:
            if r['build'] >= build:
                raise Refused(f'this build, {build}, is not above {r["version"]}\'s, {r["build"]}, in {args.earlier}')
            if r['version'] == version:
                raise Refused(f'{args.earlier} already has {version}')
        releases, _, _ = without_held_back(earlier['releases'])

    release = {'version': version, 'build': build, 'date': date}
    if args.notes:
        release['notes'] = Path(args.notes).read_text(encoding='utf-8').replace('\r\n', '\n').strip()
        wrong = note_problems(release['notes'])
        if wrong and not args.trial:
            raise Refused(f'{args.notes} is not a release note as docs/RELEASE-NOTES.md has it: ' + '; '.join(wrong))
    elif not args.trial:
        raise Refused('a release needs its note: --notes FILE, written as docs/RELEASE-NOTES.md has it')
    release['files'] = []
    copies = []
    for program in sorted(p for p in said if p not in HELD_BACK):
        path, _ = said[program]
        data = path.read_bytes()
        name = file_name(args.channel, version, program)
        release['files'].append({'arch': program, 'kind': 'firmware', 'name': name, 'size': len(data),
                                 'sha256': hashlib.sha256(data).hexdigest()})
        copies.append((path, name))
    release['files'] += image_entries(args.image, args.channel, version, release['files'])

    releases = sorted([release, *releases], key=lambda r: r['build'], reverse=True)[:KEEP]
    feed = judge({'schema': SCHEMA, 'app': APP, 'channel': args.channel, 'releases': releases}, 'this feed')
    data = list_bytes(feed)
    # Every refusal is above this line: a refused release leaves --out as it was.
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    for path, name in copies:
        if Path(out / name).resolve() != path.resolve():
            shutil.copyfile(path, out / name)
    (out / f'{args.channel}.json').write_bytes(data)
    (out / f'{args.channel}.json.sig').write_text(sign(data, key) + '\n', encoding='ascii')
    print(f'{args.channel}.json: {version}, build {build}, {len(release["files"])} '
          f'file{"" if len(release["files"]) == 1 else "s"}, {len(releases)} '
          f'release{"" if len(releases) == 1 else "s"} kept' + (', trial' if args.trial else '')
          + (f'; {", ".join(left_out)} left out: held back from the feeds' if left_out else ''))


def hold_back(args):
    key = update_file.read_private(args.key)
    feed = read_feed(args.feed, update_file.public_of(key))
    feed['releases'], taken, gone = without_held_back(feed['releases'])
    if not feed['releases']:
        raise Refused(f'{args.feed} names no file but those of {", ".join(HELD_BACK)}: nothing would be left of it')
    name = Path(args.feed).name
    data = list_bytes(judge(feed, name))
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    (out / name).write_bytes(data)
    (out / (name + '.sig')).write_text(sign(data, key) + '\n', encoding='ascii')
    print(f'{name}: {taken} file{"" if taken == 1 else "s"} of {", ".join(HELD_BACK)} taken out, '
          f'{len(gone)} release{"" if len(gone) == 1 else "s"} left with none and gone'
          + (f' ({", ".join(gone)})' if gone else '') + f', {len(feed["releases"])} kept')


def withdraw(args):
    key = update_file.read_private(args.key)
    public = update_file.public_of(key)
    feed = read_feed(args.feed, public)
    found = [r for r in feed['releases'] if r['version'] == args.version]
    if not found:
        raise Refused(f'{args.feed} has no release {args.version}')
    for r in found:
        r['withdrawn'] = True
    name = Path(args.feed).name
    data = list_bytes(feed)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    (out / name).write_bytes(data)
    (out / (name + '.sig')).write_text(sign(data, key) + '\n', encoding='ascii')
    print(f'{name}: {args.version} withdrawn, {len(feed["releases"])} releases kept')


def check(args):
    feed = read_feed(args.feed, update_file.read_public(args.public))
    newest = max((r['build'] for r in feed['releases']), default=0)
    print(f'{args.feed}: a {feed["channel"]} feed of {feed["app"]}, {len(feed["releases"])} releases, '
          f'newest build {newest}, signed')
    for r in feed['releases']:
        print(f'  {r["version"]}, build {r["build"]}' + (', withdrawn' if r.get('withdrawn') else ''))
        for f in r['files']:
            print(f'    {f["name"]}: {f["kind"]}, {f["arch"]}, {f["size"]} bytes')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='action', required=True)
    p = sub.add_parser('make')
    p.add_argument('files', nargs='+')
    p.add_argument('--channel', required=True, choices=CHANNELS)
    p.add_argument('--out', required=True)
    p.add_argument('--key', required=True)
    p.add_argument('--earlier')
    p.add_argument('--notes')
    p.add_argument('--image', action='append', default=[], metavar='KEY=PATH')
    p.add_argument('--trial', action='store_true')
    p = sub.add_parser('withdraw')
    p.add_argument('feed')
    p.add_argument('version')
    p.add_argument('--key', required=True)
    p.add_argument('--out', required=True)
    p = sub.add_parser('hold-back')
    p.add_argument('feed')
    p.add_argument('--key', required=True)
    p.add_argument('--out', required=True)
    p = sub.add_parser('check')
    p.add_argument('feed')
    p.add_argument('--public', required=True)
    p = sub.add_parser('notes')
    p.add_argument('file')
    args = parser.parse_args()
    try:
        {'make': make, 'withdraw': withdraw, 'hold-back': hold_back, 'check': check, 'notes': notes}[args.action](args)
    except (Refused, ValueError, OSError, json.JSONDecodeError) as e:
        sys.exit(f'firmware_feed.py: {e}')


if __name__ == '__main__':
    main()
