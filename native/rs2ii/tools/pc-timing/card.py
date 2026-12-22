#!/usr/bin/env python3
"""card.py CARD: a made-up card shaped like the RS2 II's library (11,120 tracks, 851 albums, 300 album artists,
14 playlists), for timing the library's side of the interface on the PC (D308). Every name is made up from a few
words; the audio files are FLAC headers with tags and no sound; each album's folder has a cover.jpg of its own, a
drawn picture of 1000 px; Playlist/ holds 14 .m3u files of 25 to 480 tracks. The same card every time (a fixed seed).
Needs Pillow."""
import os
import random
import struct
import sys

from PIL import Image, ImageDraw

card = sys.argv[1]
rng = random.Random(1126)
WORDS = ("glass river north quiet lantern velvet ember harbor paper signal hollow echo amber violet static winter "
         "copper meadow silver orbit marble cinder willow drift canyon neon tidal ivory saffron cobalt thunder theory "
         "weather mother feather").split()  # the last four have "the" in them, which the check searches for
GENRES = ["Rock", "Jazz", "Blues", "Electronic", "Folk", "Classical", "Soul", "Ambient", "Pop", "Hip-Hop"]


def phrase(n):
    return " ".join(rng.choice(WORDS).capitalize() for _ in range(n))


def comments(tags):
    vendor = b"oasis-pc-timing"
    body = struct.pack("<I", len(vendor)) + vendor + struct.pack("<I", len(tags))
    for k, v in tags:
        e = f"{k}={v}".encode()
        body += struct.pack("<I", len(e)) + e
    return body


def flac(path, tags, seconds):
    rate, channels, bits = 44100, 2, 16
    info = struct.pack(">HH", 4096, 4096) + bytes(6)
    info += ((rate << 44) | ((channels - 1) << 41) | ((bits - 1) << 36) | rate * seconds).to_bytes(8, "big") + bytes(16)
    c = comments(tags)
    with open(path, "wb") as f:
        f.write(b"fLaC")
        f.write(bytes([0]) + len(info).to_bytes(3, "big") + info)
        f.write(bytes([0x80 | 4]) + len(c).to_bytes(3, "big") + c)


artists, seen = [], set()
while len(artists) < 300:
    a = ("The " if rng.random() < 0.2 else "") + phrase(rng.choice((1, 2, 2, 3)))
    if a not in seen:
        seen.add(a)
        artists.append(a)
albums = [(artists[i % 300 if i < 600 else rng.randrange(300)], phrase(rng.choice((1, 2, 3))) + f" {i}",
           rng.randrange(1955, 2026), rng.choice(GENRES)) for i in range(851)]
tracks_of = [13] * 851  # 11,120 over 851: thirteen each, and 57 with one more
for i in range(57):
    tracks_of[i * 14] += 1
paths = []
for i, (artist, album, year, genre) in enumerate(albums):
    folder = os.path.join(card, "Music", artist, f"{year} - {album}")
    os.makedirs(folder, exist_ok=True)
    for t in range(tracks_of[i]):
        title = phrase(rng.choice((1, 2, 3, 4)))
        p = os.path.join(folder, f"{t + 1:02d} - {title}.flac")
        flac(p, [("TITLE", title), ("ARTIST", artist), ("ALBUMARTIST", artist), ("ALBUM", album),
                 ("TRACKNUMBER", str(t + 1)), ("DATE", str(year)), ("GENRE", genre)], rng.randrange(120, 420))
        paths.append(p)
    img = Image.new("RGB", (1000, 1000), tuple(rng.randrange(40, 230) for _ in range(3)))
    d = ImageDraw.Draw(img)
    for _ in range(12):
        x, y = rng.randrange(1000), rng.randrange(1000)
        d.ellipse((x - 160, y - 160, x + 160, y + 160), fill=tuple(rng.randrange(256) for _ in range(3)))
    d.text((60, 900), album, fill=(255, 255, 255))
    if i % 97 in (5, 6):  # a few that aren't square, for Covers keep their shape's check (D449)
        img = img.crop((0, 0, 1000, 562) if i % 97 == 5 else (0, 0, 667, 1000))
    img.save(os.path.join(folder, "cover.jpg"), quality=90)
playlists = os.path.join(card, "Playlist")
os.makedirs(playlists, exist_ok=True)
for k in range(14):
    n = rng.choice((25, 60, 120, 240, 480))
    with open(os.path.join(playlists, f"{phrase(2)} {k}.m3u"), "w") as f:
        f.write("#EXTM3U\n")
        for p in rng.sample(paths, n):
            f.write(os.path.relpath(p, playlists) + "\n")
print("card", card, "tracks", len(paths), "albums", len(albums))
