#!/usr/bin/env python3
"""covers-test.py BIN NATIVE WORK [SCENARIO...]: every page's covers against what the card has now (D468), in WSL as root.

BIN is Oasis on Sonix's backend built for the PC (timing.sh build), NATIVE a native/rs2ii tree and WORK a folder of the
check's own, emptied first. A small card is made up, each cover on it one flat colour, and scanned once; each scenario
then changes a copy of it as a person would (a folder renamed, another picture embedded, a cover.jpg put beside the
songs, replaced or taken away) and runs sessions of BIN on it (the backend check with OASIS_CHECK_COVERS), which say what
colour each row of Files, each album of the lists, Now Playing's size and Sleeves' packed covers have. The scenarios run
at once, each with its card at /mnt/sd_0 in a mount namespace of its own; no audio output is opened. Needs Pillow."""
import concurrent.futures
import io
import os
import re
import shutil
import sqlite3
import struct
import subprocess
import sys
import time
import zlib

from PIL import Image

BIN, NATIVE, WORK = (os.path.abspath(p) for p in sys.argv[1:4])
COLOURS = {"red": (255, 0, 0), "green": (0, 255, 0), "blue": (0, 0, 255), "yellow": (255, 255, 0), "cyan": (0, 255, 255),
           "magenta": (255, 0, 255), "white": (255, 255, 255), "grey": (128, 128, 128)}


# ---- The card. FLACs are headers with tags and no sound; the WAVs carry an ID3v2.3 tag in an "id3 " chunk. ----
def jpg(colour, size=500):
    b = io.BytesIO()
    Image.new("RGB", (size, size), COLOURS[colour]).save(b, "JPEG", quality=92)
    return b.getvalue()


def png16(colour, size=4000):
    """A PNG of 16 bits a channel, 122 MB opened whole: more than a decode may have, on the PC as on a player (D473)."""
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    z = zlib.compressobj(1)
    row = b"\0" + struct.pack(">HHH", *(v * 257 for v in COLOURS[colour])) * size
    data = b"".join(z.compress(row) for _ in range(size)) + z.flush()
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 16, 2, 0, 0, 0)) + chunk(b"IDAT", data)
            + chunk(b"IEND", b""))


def put(path, data):
    """One written again is of a later second than it was: the pictures of two colours are as long as each other, and a file
    of the same second and length is the same file to the player."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    had = int(os.stat(path).st_mtime) if os.path.exists(path) else 0
    with open(path, "wb") as f:
        f.write(data)
    if had >= int(os.stat(path).st_mtime):
        os.utime(path, (had + 2, had + 2))


def flac(path, tags, art=None):
    info = struct.pack(">HH", 4096, 4096) + bytes(6)
    info += ((44100 << 44) | (1 << 41) | (15 << 36) | 44100 * 200).to_bytes(8, "big") + bytes(16)
    c = struct.pack("<I", 5) + b"oasis" + struct.pack("<I", len(tags))
    for k, v in tags.items():
        e = f"{k}={v}".encode()
        c += struct.pack("<I", len(e)) + e
    blocks = [(0, info), (4, c)]
    if art:
        p, mime = (art, b"image/png") if isinstance(art, bytes) else (jpg(art), b"image/jpeg")
        blocks.append((6, struct.pack(">II", 3, len(mime)) + mime + struct.pack(">IIIIII", 0, 500, 500, 24, 0, len(p)) + p))
    put(path, b"fLaC" + b"".join(bytes([k | (0x80 if i == len(blocks) - 1 else 0)]) + len(b).to_bytes(3, "big") + b
                                 for i, (k, b) in enumerate(blocks)))


def wav(path, tags=None, art=None):
    if not tags:
        data = bytes(44100 * 4)
        put(path, b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 2, 44100, 44100 * 4, 4, 16)
            + b"data" + struct.pack("<I", len(data)) + data)
        return
    frames = b""
    for k, v in tags.items():
        body = b"\x01" + v.encode("utf-16")
        frames += k.encode() + struct.pack(">I", len(body)) + b"\0\0" + body
    body = b"\0image/jpeg\0\x03\0" + jpg(art)
    frames += b"APIC" + struct.pack(">I", len(body)) + b"\0\0" + body
    n = len(frames)
    t = b"ID3\x03\0\0" + bytes([(n >> 21) & 127, (n >> 14) & 127, (n >> 7) & 127, n & 127]) + frames
    data = bytes(44100 * 4)
    chunks = b"fmt " + struct.pack("<IHHIIHH", 16, 1, 2, 44100, 44100 * 4, 4, 16) + b"data" + struct.pack("<I", len(data)) + data
    chunks += b"id3 " + struct.pack("<I", len(t)) + t + (b"\0" if len(t) & 1 else b"")
    put(path, b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks)


def dsf(path):
    """One block of silence for each of two channels, and no tags."""
    data = bytes([0x69]) * 8192
    fmt = b"fmt " + struct.pack("<QIIIIIIQII", 52, 1, 0, 2, 2, 2822400, 1, 4096 * 8, 4096, 0)
    put(path, b"DSD " + struct.pack("<QQQ", 28, 28 + 52 + 12 + len(data), 0) + fmt + b"data" + struct.pack("<Q", 12 + len(data)) + data)


def album(card, name, art=None, picture=None, songs=((1, "01 song"), (2, "02 song"), (3, "03 song")), artist=None, year=2000):
    """art: embedded in each song, a colour or a file's bytes; picture: a cover.jpg beside them; songs: (track number or None, file name)."""
    for n, stem in songs:
        tags = {"TITLE": stem, "ARTIST": artist or name + " Artist", "ALBUMARTIST": artist or name + " Artist", "ALBUM": name,
                "DATE": str(year)}
        if n:
            tags["TRACKNUMBER"] = str(n)
        flac(f"{card}/Music/{name}/{stem}.flac", tags, art)
    if picture:
        put(f"{card}/Music/{name}/cover.jpg", jpg(picture))


BROKEN = b"\xff\xd8\xff\xe0" + b"no picture " * 40  # looks like a JPEG, and will not decode
BY_TITLE = ((3, "Aria"), (1, "Bolero"), (2, "Canon"))  # Files' first song is not the album's first track
FOLDERS = {"Alpha": "red", "Bravo": "green", "梁祝": "cyan", "Charlie": "icon", "Delta": "yellow", "Echo": "magenta",
           "Foxtrot Early": "magenta", "Foxtrot": "magenta", "Kilo": "white", "Mike": "red", "November": "green", "Oscar": "icon"}


def make(card):
    album(card, "Alpha", "red")
    album(card, "Bravo", "green")
    for n in (1, 2):
        wav(f"{card}/Music/梁祝/{n:02d} 曲.wav", {"TIT2": f"曲 {n}", "TPE1": "吕思清", "TALB": "梁祝", "TRCK": str(n)}, "cyan")
    album(card, "Charlie")
    album(card, "Delta", None, "yellow")
    album(card, "Echo", "magenta", songs=BY_TITLE)
    album(card, "Foxtrot Early", "magenta", artist="Foxtrot Artist", year=1980)  # its artist's oldest, which the
    album(card, "Foxtrot", "magenta", songs=BY_TITLE, artist="Foxtrot Artist")  # album counts name, and this one not
    album(card, "Kilo Early", "white", artist="Kilo Artist", year=1980)
    album(card, "Kilo", None, "white", ((None, "Zulu"), (None, "Yankee"), (None, "Xray")), "Kilo Artist")  # no numbers
    album(card, "Mike", "red", "blue")  # a picture in the songs, which comes before the one beside them
    album(card, "November", None, "green")
    album(card, "Oscar")
    put(f"{card}/Music/Oscar/cover.jpg", BROKEN)
    for i in range(60):
        album(card, f"Z filler {i:02d}", "grey", songs=((1, "01 song"),))


# ---- Sessions ----
class Failed(Exception):
    pass


class Card:
    def __init__(self, name, base=None):
        self.name, self.path, self.log = name, f"{WORK}/cards/{name}", ""
        if base:
            shutil.copytree(base.path, self.path)
        self.music = self.path + "/Music"

    def session(self, steps, edit="true"):
        """BIN on the card, its steps one after another; what each step said: a list of (step, [lines])."""
        run = f"{WORK}/run/{self.name}"
        shutil.rmtree(run, ignore_errors=True)
        for part in ("fonts", "art"):
            shutil.copytree(f"{NATIVE}/package/{part}", f"{run}/{part}")
        env = dict(os.environ, OASIS_CHECK_COVERS=steps, OASIS_CHECK_COVERS_EDIT=edit, ASAN_OPTIONS="detect_leaks=0")
        r = subprocess.run(["unshare", "-m", "--propagation", "private", "bash", "-c",
                            'mount -t tmpfs tmpfs /mnt && mkdir /mnt/sd_0 && mount --bind "$1" /mnt/sd_0 && cd "$2" && '
                            'exec timeout 100 "$3" --backend-check', "covers", self.path, run, BIN],
                           env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        out = r.stdout.decode("utf-8", "replace")
        self.log += f"==== {steps}   {edit}\n{out}\n"
        if r.returncode:
            raise Failed(f"the session \"{steps}\" ended with {r.returncode}")
        for wrong in ("refused", "edit failed", "no such step"):
            if f"OASIS_COVERS {wrong}" in out or re.search(f"OASIS_COVERS \\w+ {wrong}", out):
                raise Failed(f"{wrong}: {steps}")
        said = []
        for line in out.splitlines():
            m = re.match(r"OASIS_COVERS (.*)", line)
            if m and m[1].startswith("step|"):
                said.append((m[1][5:], []))
            elif said and (m or line.startswith("OASIS_ART")):
                said[-1][1].append(m[1] if m else line)
        return said


def files(said, at=-1):
    """What the last "files" step (or the one `at`) had: the folder's row and its songs' by folder."""
    lines = [lines for step, lines in said if step == "files"][at]
    return {f[1]: [f[2]] + f[3].split() for f in (line.split("|") for line in lines if line.startswith("files|"))}


def named(said, kind, step=None):
    lines = [lines for name, lines in said if name == (step or kind)][-1]
    return {f[1]: f[2:] for f in (line.split("|") for line in lines if line.startswith(kind + "|"))}


def want(what, got, expected):
    wrong = [f"{what}: {k} has {got.get(k)}, not {v}" for k, v in expected.items() if got.get(k) != v]
    if wrong:
        raise Failed("; ".join(wrong))


def rows(**changed):
    """Every folder's rows as Files should have them, with what the scenario changed: name=colour, None for gone."""
    folders = {**FOLDERS, **{k.replace("_", " "): v for k, v in changed.items()}}
    return {k: [v] * (3 if k in ("梁祝", "《梁祝》") else 4) for k, v in folders.items() if v}


def made(said, what="made"):
    """Covers made in each pass of the session; "todo": albums it had to make covers of, or try to."""
    return [int(m[1]) for _, lines in said for m in (re.search(rf"OASIS_ART .*{what}=(\d+)", x) for x in lines) if m]


# ---- What people do ----
def renamed(c):
    os.rename(f"{c.music}/Alpha", f"{c.music}/Alpha renamed")
    os.rename(f"{c.music}/梁祝", f"{c.music}/《梁祝》")
    album(c.path, "Bravo", "blue")


RENAMED = rows(**{"Alpha": None, "Alpha renamed": "red", "梁祝": None, "《梁祝》": "cyan", "Bravo": "blue"})


def rename_changes(c):
    renamed(c)
    want("Files", files(c.session("wait,scan-changes,wait,files")), RENAMED)
    want("Files, a session later", files(c.session("wait,files")), RENAMED)


def rename_card(c):
    renamed(c)
    want("Files", files(c.session("wait,scan-card,wait,files")), RENAMED)


def rename_in_files(c):
    """Moved by Files itself, whose scan is a quiet one."""
    said = c.session("wait,edit,scan-quiet,wait,files", 'mv "/mnt/sd_0/Music/Alpha" "/mnt/sd_0/Music/Alpha renamed"')
    want("Files", files(said), rows(**{"Alpha": None, "Alpha renamed": "red"}))
    if made(said)[-1:] != [1]:
        raise Failed(f"covers made {made(said)}, not the one album's that moved")


def synced(c):
    """What a sync from a computer brings, its scan a quiet one: a picture beside the songs, and songs tagged anew."""
    c.session("wait,list,sleeves")
    album(c.path + "/new", "Bravo", "blue")
    said = c.session("wait,edit,scan-quiet,wait,files,edit,scan-quiet,wait,files,list,sleeves",
                     f'cd /mnt/sd_0; if [ -e Music/Delta/blue ]; then cp new/Music/Bravo/* Music/Bravo/; '
                     f'else touch Music/Delta/blue; cp {WORK}/blue.jpg Music/Delta/cover.jpg; fi')
    want("Files, the picture alone", files(said, 0), rows(Delta="blue"))
    want("Files", files(said), rows(Delta="blue", Bravo="blue"))
    want("the lists", named(said, "list"), {"Bravo": ["blue"] * 2, "Delta": ["blue"] * 2})
    want("Sleeves", named(said, "sleeves"), {"Bravo": ["blue"], "Delta": ["blue"]})


def pictures(c):
    put(f"{c.music}/Charlie/cover.jpg", jpg("magenta"))
    put(f"{c.music}/Delta/cover.jpg", jpg("blue"))
    put(f"{c.music}/Mike/cover.jpg", jpg("green"))  # never shown: the songs have their own
    os.unlink(f"{c.music}/November/cover.jpg")


PICTURES = {"Charlie": "magenta", "Delta": "blue", "Mike": "red", "November": "icon"}


def pictures_seen(c, said):
    want("Files", files(said), rows(**PICTURES))
    want("the lists and Now Playing", named(said, "list"),
         {"Charlie": ["magenta"] * 2, "Delta": ["blue"] * 2, "Mike": ["red"] * 2, "November": ["none"] * 2, "Alpha": ["red"] * 2})


def pictures_changes(c):
    c.session("wait,list,sleeves")
    pictures(c)
    said = c.session("wait,scan-changes,wait,files,list,sleeves")
    pictures_seen(c, said)
    want("Sleeves", named(said, "sleeves"), {"Charlie": ["magenta"], "Delta": ["blue"], "Mike": ["red"], "November": None})


def pictures_card(c):
    c.session("wait,list")
    pictures(c)
    pictures_seen(c, c.session("wait,scan-card,wait,files,list"))


def pictures_in_session(c):
    """Changed under a session that has shown the covers already, Files' rows and Sleeves among them."""
    edit = f'cp {WORK}/magenta.jpg /mnt/sd_0/Music/Charlie/cover.jpg; cp {WORK}/blue.jpg /mnt/sd_0/Music/Delta/cover.jpg; ' \
           'rm /mnt/sd_0/Music/November/cover.jpg'
    said = c.session("wait,files,list,sleeves,hold,edit,scan-changes,wait,drop,files,list,sleeves", edit)
    pictures_seen(c, said)
    want("Sleeves", named(said, "sleeves"), {"Charlie": ["magenta"], "Delta": ["blue"], "Mike": ["red"], "November": None})


def renamed_in_session(c):
    """The same rows held on the screen while the folder is renamed and scanned, one of them without a cover until then."""
    said = c.session("wait,hold,edit,scan-changes,wait,files,drop,files",
                     'cd /mnt/sd_0/Music && mv Alpha "Alpha renamed" && mv Charlie "Charlie renamed" && '
                     f'cp {WORK}/magenta.jpg "Charlie renamed/cover.jpg"')
    want("Files, the rows held", {k: v for k, v in files(said, -2).items() if k != "Charlie renamed"},
         rows(**{"Alpha": None, "Alpha renamed": "red", "Charlie": None}))
    want("Files", files(said), rows(**{"Alpha": None, "Alpha renamed": "red", "Charlie": None, "Charlie renamed": "magenta"}))


def on_the_screen(c):
    """The Albums page open, and an album playing, while covers change: a picture alone, then with the library changed too."""
    c.session("wait,list")
    edit = f'cd /mnt/sd_0/Music; if [ -e Delta/blue ]; then cp {WORK}/magenta.jpg Delta/cover.jpg; cp -r Alpha Again; ' \
           f'else touch Delta/blue; cp {WORK}/blue.jpg Delta/cover.jpg; fi'
    said = c.session("wait,page,edit,scan-changes,wait,still", edit)
    want("at first", named(said, "page"), {"Delta": ["yellow"], "Alpha": ["red"], "Charlie": ["letter"]})
    want("the picture alone", named(said, "page", "still"), {"Delta": ["blue"], "Alpha": ["red"], "Charlie": ["letter"]})
    said = c.session("wait,page,edit,scan-changes,wait,still", edit)
    want("with the library", named(said, "page", "still"), {"Delta": ["magenta"], "Alpha": ["red"], "Charlie": ["letter"]})


def pinned(c):
    """An album met before a scan and no list drawn since, as one pinned on Home is; its folder renamed."""
    said = c.session("wait,mark-Foxtrot,edit,scan-changes,wait,marked", 'mv /mnt/sd_0/Music/Foxtrot "/mnt/sd_0/Music/Foxtrot renamed"')
    want("the pin", {"Foxtrot": said[-1][1]}, {"Foxtrot": ["marked|magenta"]})


def moved_then_changed(c):
    """A folder renamed in Files, whose covers in hand stay, and another picture put there later in the session."""
    edit = f'cd /mnt/sd_0/Music; if [ -e Delta ]; then mv Delta "Delta renamed"; else cp {WORK}/blue.jpg "Delta renamed/cover.jpg"; fi'
    said = c.session("wait,mark-Delta,marked,edit,scan-quiet,wait,marked,edit,scan-changes,wait,marked", edit)
    want("the list's cover", dict(enumerate(lines for step, lines in said if step == "marked")),
         {0: ["marked|yellow"], 1: ["marked|yellow"], 2: ["marked|blue"]})


def no_numbers(c):
    """Songs with no numbers: a page that asks before the pass is over goes by the first by name, which is another than the
    album's first once a song with an earlier name has come later."""
    flac(f"{c.music}/Kilo/Adagio.flac", {"TITLE": "Adagio", "ARTIST": "Kilo Artist", "ALBUMARTIST": "Kilo Artist", "ALBUM": "Kilo",
                                         "DATE": "2000"})

    c.session("wait,scan-changes,wait")
    songs = [f"song-Kilo/{stem}.flac" for stem in ("Zulu", "Adagio")]
    for song in songs:
        c.session(song + ",wait")
    put(f"{c.music}/Kilo/cover.jpg", jpg("blue"))
    c.session("wait,scan-changes,wait")
    for song in songs:
        want("a start", {"Kilo": c.session(song)[0][1]}, {"Kilo": [f"song|{song[5:]}|blue"]})


def not_noticed(c):
    """Notice retagged files off, and every album with a cover: another picture in the songs, with the library the same."""
    for name in ("Charlie", "Oscar"):
        put(f"{c.music}/{name}/cover.jpg", jpg("cyan"))
    c.session("wait,scan-changes,wait,sleeves")
    album(c.path + "/new", "Bravo", "blue")
    said = c.session("no-retag,wait,sleeves,edit,scan-changes,wait,sleeves,list", "cp /mnt/sd_0/new/Music/Bravo/* /mnt/sd_0/Music/Bravo/")
    want("the lists", named(said, "list"), {"Bravo": ["blue"] * 2})
    want("Sleeves", named(said, "sleeves"), {"Bravo": ["blue"], "Alpha": ["red"]})


def retagged(c):
    """Songs tagged anew with the picture they had: made again under the file's new time, and no other picture for it."""
    album(c.path, "Alpha", "red", year=2001)
    said = c.session("wait,scan-changes,wait,files")
    want("Files", files(said), rows())
    if made(said) != [0, 1] or any(made(said, "others")):
        raise Failed(f"covers made {made(said)}, other pictures {made(said, 'others')}")


def cue_sheet(c):
    """An album in one file with a cue sheet: another picture put in the file."""
    folder = f"{c.music}/Quebec"
    flac(f"{folder}/disc.flac", {"TITLE": "disc", "ARTIST": "Quebec Artist", "ALBUM": "Quebec"}, "green")
    put(f"{folder}/disc.cue", b'PERFORMER "Quebec Artist"\r\nTITLE "Quebec"\r\nFILE "disc.flac" WAVE\r\n' + b"".join(
        b'  TRACK %02d AUDIO\r\n    TITLE "Part %d"\r\n    INDEX 01 %02d:00:00\r\n' % (n, n, n - 1) for n in (1, 2)))
    want("at first", named(c.session("wait,scan-changes,wait,list"), "list"), {"Quebec": ["green"] * 2})
    flac(f"{folder}/disc.flac", {"TITLE": "disc", "ARTIST": "Quebec Artist", "ALBUM": "Quebec"}, "blue")
    want("the lists", named(c.session("wait,scan-changes,wait,list"), "list"), {"Quebec": ["blue"] * 2})


def no_room(c, noted=True):
    """A card that takes some of an album's covers and not the last of them: made whole once there is room."""
    put(f"{c.music}/Delta/cover.jpg", jpg("blue"))

    def cache(sql):
        db = sqlite3.connect(f"{c.path}/.oasis/.local/thumbnails")
        db.execute(sql)
        db.commit()
        db.close()
    if not noted:
        cache("DROP TABLE oasis_pictures")
        os.unlink(f"{c.path}/.oasis/art.txt")
    cache("CREATE TRIGGER room BEFORE INSERT ON thumbs WHEN NEW.w = 256 BEGIN SELECT RAISE(ABORT, 'no room'); END")
    c.session("wait,scan-changes,wait")
    cache("DROP TRIGGER room")
    said = c.session("wait,scan-changes,wait,song256-Delta/01 song.flac,list,sleeves")
    want("at 256", {"Delta": said[3][1]}, {"Delta": ["song|Delta/01 song.flac|blue"]})
    want("the lists", named(said, "list"), {"Delta": ["blue"] * 2})
    want("Sleeves", named(said, "sleeves"), {"Delta": ["blue"]})


def no_room_updated(c):
    """The same at the first start after an update, with nothing noted yet."""
    no_room(c, False)


# Songs with no Album tag (D469): the first two are a tester's own (hifi-dawson/oasis-core-firmware#25). A title that begins
# with a 0 is on the first screen of Songs.
MOZART = [f"00 {name}" for name in ("Allegro", "Largo", "Presto")]


def untagged_songs(c):
    for name in MOZART:
        dsf(f"{c.music}/Mozart/{name}.dsf")
    put(f"{c.music}/Mozart/cover.jpg", jpg("blue"))
    wav(f"{c.music}/小提琴/梁祝.wav")
    put(f"{c.music}/小提琴/梁祝.jpg", jpg("green"))
    for name, colour in (("Dos", "yellow"), ("Uno", "red")):  # their own pictures, which come before the one beside them
        flac(f"{c.music}/Singles/00 {name}.flac", {"TITLE": f"00 {name}", "ARTIST": "Someone"}, colour)
    put(f"{c.music}/Singles/cover.jpg", jpg("magenta"))
    flac(f"{c.music}/Bare/00 Nada.flac", {})


def playing(said, song):
    lines = [lines for step, lines in said if step == f"now-{song}"][-1]
    return [line for line in lines if line.startswith(("now|", "page|"))]


def untagged(c):
    """Each song's own picture on its row of Files, in Songs and on Now Playing; a folder of several is no album."""
    untagged_songs(c)
    c.session("wait,scan-changes,wait")
    songs = ["Mozart/00 Largo.dsf", "小提琴/梁祝.wav", "Singles/00 Uno.flac", "Bare/00 Nada.flac", "Alpha/02 song.flac"]
    said = c.session("wait,files,songs," + ",".join(f"now-{s}" for s in songs))
    want("Files", files(said), {**rows(), "Mozart": ["no-album"] + ["blue"] * 3, "小提琴": ["green"] * 2,
                                "Singles": ["no-album", "yellow", "red"], "Bare": ["icon"] * 2})
    want("Songs", named(said, "page", "songs"), {**{name: ["blue"] for name in MOZART}, "00 Dos": ["yellow"], "00 Uno": ["red"],
                                                 "00 Nada": ["letter"]})
    want("Now Playing", {s: playing(said, s) for s in songs},
         {songs[0]: ["now|00 Largo|no-album", "page|00 Largo|blue"], songs[1]: ["now|梁祝|no-album", "page|梁祝|green"],
          songs[2]: ["now|00 Uno|no-album", "page|00 Uno|red"], songs[3]: ["now|00 Nada|no-album", "page|00 Nada|letter"],
          songs[4]: ["now|02 song|album", "page|Alpha|red"]})
    said = c.session("wait,scan-changes,wait")
    if any(made(said, "todo")):
        raise Failed("covers to make with nothing changed")
    albums, looked, folders = (made(said, key)[-1] for key in ("albums", "looked", "folders"))
    want("the last look", {"songs": looked - albums, "their folders read": folders - albums}, {"songs": 7, "their folders read": 4})


def untagged_changed(c):
    """One of them playing while the pictures change, one is taken away and one song is given an album; every size of them."""
    untagged_songs(c)
    for name in ("Ein", "Eins", "Zwei"):  # a picture named after a song is before the folder's, and is that song's alone
        wav(f"{c.music}/Mixed/00 {name}.wav")
    put(f"{c.music}/Mixed/00 Eins.jpg", jpg("yellow"))
    put(f"{c.music}/Mixed/cover.jpg", jpg("cyan"))
    c.session("wait,scan-changes,wait")
    large = [f"song256-{s}" for s in ("Mozart/00 Allegro.dsf", "小提琴/梁祝.wav")]
    c.session("wait," + ",".join(large))
    flac(f"{c.path}/new.flac", {"TITLE": "00 Uno", "ARTIST": "Someone", "ALBUM": "Uno"}, "cyan")
    said = c.session("wait,now-Mozart/00 Largo.dsf,edit,scan-changes,wait,still,files,songs," + ",".join(large),
                     f'cd /mnt/sd_0; cp {WORK}/magenta.jpg Music/Mozart/cover.jpg; rm Music/小提琴/梁祝.jpg; mv new.flac "Music/Singles/00 Uno.flac"; '
                     f'mv "Music/Mixed/00 Eins.jpg" "Music/Mixed/00 Zwei.jpg"')
    want("at first", {"": playing(said, "Mozart/00 Largo.dsf")}, {"": ["now|00 Largo|no-album", "page|00 Largo|blue"]})
    want("Now Playing", named(said, "page", "still"), {"00 Largo": ["magenta"]})
    want("Files", files(said), {**rows(), "Mozart": ["no-album"] + ["magenta"] * 3, "小提琴": ["icon"] * 2,
                                "Singles": ["no-album", "yellow", "cyan"], "Mixed": ["no-album", "cyan", "cyan", "yellow"]})
    want("to make", {"": made(said, "todo")[-1]}, {"": 3 + 1 + 1 + 2 + 1})  # the last is Oscar's, tried again in another library
    want("Songs", named(said, "page", "songs"), {**{name: ["magenta"] for name in MOZART}, "00 Dos": ["yellow"], "Uno": ["cyan"],
                                                 "00 Ein": ["cyan"], "00 Eins": ["cyan"], "00 Zwei": ["yellow"]})
    want("a larger size", {step: lines[-1:] for step, lines in said if step in large},
         {large[0]: ["song|Mozart/00 Allegro.dsf|magenta"], large[1]: ["song|小提琴/梁祝.wav|none"]})


def files_first(c):
    """Files the first page of a session, and after a scan that changed something."""
    said = c.session("files,wait,files,edit,scan-changes,wait,files", f"cp '{c.music and '/mnt/sd_0/Music/Echo/Aria.flac'}' "
                     "'/mnt/sd_0/Music/Echo/Aria again.flac'")
    want("Files at once", {k: v for k, v in files(said, 0).items() if k != "Kilo"}, {k: v for k, v in rows().items() if k != "Kilo"})
    want("Files after the pass", files(said, 1), rows())
    want("Files after a scan", files(said, 2), {**rows(), "Echo": ["magenta"] * 5})


def queue_first(c):
    """The mini player's cover at a start, asked for by a song that is not its album's first."""
    song = "song-Delta/03 song.flac"
    want("the mini player", {"Delta": c.session(song + ",wait")[0][1]}, {"Delta": ["song|Delta/03 song.flac|yellow"]})
    put(f"{c.music}/Delta/cover.jpg", jpg("blue"))
    c.session(song + ",scan-changes,wait")
    want("the mini player", {"Delta": c.session(song + ",wait")[0][1]}, {"Delta": ["song|Delta/03 song.flac|blue"]})


def one_size(c):
    """A cover a page has asked for by itself before the pass came to it: the cache has the one size of it then."""
    album(c.path, "Bravo", "blue")
    said = c.session("song256-Bravo/01 song.flac,scan-changes,wait,files")
    want("the page", {"Bravo": said[0][1][-1:]}, {"Bravo": ["song|Bravo/01 song.flac|blue"]})
    want("Files", files(said), rows(Bravo="blue"))


def updated(c):
    """The first start after an update: covers made by a build that noted no pictures, some of them old."""
    pictures(c)
    db = sqlite3.connect(f"{c.path}/.oasis/.local/thumbnails")
    db.execute("DROP TABLE IF EXISTS oasis_pictures")
    db.commit()
    db.close()
    with open(f"{c.path}/.oasis/art.txt", "w") as f:
        f.write(f"{len(FOLDERS) + 1 + 60} {c.tracks} 256\n")
    pictures_seen(c, c.session("wait,files,list"))
    again = made(c.session("wait,scan-changes,wait"), "todo")
    if any(again):
        raise Failed(f"covers to be made again: {again}")


def unchanged(c):
    """Nothing changed: nothing to make, whatever scan, not even the picture that will not decode; and nothing so much as
    looked at in a start with no scan."""
    todo = [made(c.session(steps), "todo") for steps in ("wait,scan-changes,wait", "wait,scan-card,wait", "wait")]
    if any(map(any, todo)):
        raise Failed(f"covers to be made: {todo}")
    looked = made(c.session("wait"), "looked")
    if looked != [0]:
        raise Failed(f"albums looked at: {looked}")


def picture_mended(c):
    """A picture that would not decode, put right."""
    put(f"{c.music}/Oscar/cover.jpg", jpg("blue"))
    want("Files", files(c.session("wait,scan-changes,wait,files")), rows(Oscar="blue"))


def picture_broken(c):
    """A cover replaced by a picture that will not decode, and then by one that does."""
    put(f"{c.music}/Delta/cover.jpg", BROKEN)
    c.session("wait,scan-changes,wait")
    album(c.path, "Papa", "red")  # the library changed since: tried again, and still not to be had
    c.session("wait,scan-changes,wait")
    if any(made(c.session("wait,scan-changes,wait"), "todo")):
        raise Failed("tried at every start")
    put(f"{c.music}/Delta/cover.jpg", jpg("blue"))
    want("Files", files(c.session("wait,scan-changes,wait,files")), rows(Delta="blue", Papa="red"))


def big_png(c):
    """PNGs of 16 bits a channel, too big to be opened whole (D473): in the songs, and beside them."""
    album(c.path, "Quebec", png16("blue"))
    album(c.path, "Romeo")
    put(f"{c.music}/Romeo/cover.png", png16("yellow"))
    said = c.session("wait,scan-changes,wait,files,list,sleeves")
    want("Files", files(said), rows(Quebec="blue", Romeo="yellow"))
    want("the lists and Now Playing", named(said, "list"), {"Quebec": ["blue"] * 2, "Romeo": ["yellow"] * 2, "Alpha": ["red"] * 2})
    want("Sleeves", named(said, "sleeves"), {"Quebec": ["blue"], "Romeo": ["yellow"]})
    if any(made(c.session("wait,scan-changes,wait"), "todo")):
        raise Failed("to be made again with nothing changed")


def cut_short(c):
    """A session that ended before its pass did: the next start goes on, with no scan."""
    pictures(c)
    os.unlink(f"{c.path}/.oasis/art.txt")
    pictures_seen(c, c.session("wait,files,list"))


def away(c):
    """An album's folder out of reach, as on a card that is out: its cover is as it was once it is back, none made anew."""
    os.rename(f"{c.music}/Delta", f"{c.path}/Delta away")
    os.unlink(f"{c.path}/.oasis/art.txt")
    c.session("wait")
    os.rename(f"{c.path}/Delta away", f"{c.music}/Delta")
    os.unlink(f"{c.path}/.oasis/art.txt")
    said = c.session("wait,files")
    want("Files", files(said), rows())
    if any(made(said)):
        raise Failed(f"covers made: {made(said)}")


def cleared(c):
    """Clear and scan the card, with everything changed (it healed all of it before too)."""
    renamed(c)
    pictures(c)
    want("Files", files(c.session("wait,clear,scan-card,wait,files")), {**RENAMED, **{k: [v] * 4 for k, v in PICTURES.items()}})


def first_scan(c):
    """The card's first scan and its pass: the card every scenario begins with."""
    want("Files", files(c.session("scan-card,wait,files")), rows())


SCENARIOS = [untagged, untagged_changed, rename_changes, rename_card, rename_in_files, synced, renamed_in_session, pictures_changes, pictures_card, pictures_in_session,
             on_the_screen, pinned, moved_then_changed, no_numbers, not_noticed, retagged, cue_sheet, no_room, no_room_updated,
             files_first, queue_first, one_size, updated, unchanged, picture_mended, picture_broken, big_png, cut_short, away, cleared]


def one(scenario, base):
    c = base if scenario is first_scan else Card(scenario.__name__, base)
    c.tracks = base.tracks
    t0 = time.time()
    try:
        scenario(c)
        why = None
    except Failed as e:
        why = str(e)
    with open(f"{WORK}/logs/{c.name}.log", "w", encoding="utf-8") as f:
        f.write(c.log)
    return c.name, why, time.time() - t0


def main():
    shutil.rmtree(WORK, ignore_errors=True)
    for part in ("cards", "run", "logs"):
        os.makedirs(f"{WORK}/{part}")
    for colour in ("magenta", "blue"):
        put(f"{WORK}/{colour}.jpg", jpg(colour))
    base = Card("first_scan")
    make(base.path)
    base.tracks = sum(f.endswith((".flac", ".wav")) for _, _, names in os.walk(base.music) for f in names)
    failed = 0

    def told(name, why, took):
        nonlocal failed
        print(f"OASIS_COVERS_TEST {'FAIL' if why else 'ok  '} {name} ({took:.1f} s){': ' + why if why else ''}", flush=True)
        failed += bool(why)

    told(*one(first_scan, base))
    todo = [s for s in SCENARIOS if s.__name__ in sys.argv[4:] or not sys.argv[4:]]
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for result in pool.map(lambda s: one(s, base), todo):
            told(*result)
    print(f"OASIS_COVERS_TEST_OK {int(not failed)} scenarios={len(todo) + 1} failed={failed}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
