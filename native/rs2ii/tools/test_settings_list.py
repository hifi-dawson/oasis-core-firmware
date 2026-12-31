"""What the list of Settings rows must and must not hold: python3 tools/test_settings_list.py OUT.tsv

OUT.tsv is what tools/settings-list.sh writes: a head line "# <VERSION> <commit>", the column names, then a row a line,
tab-separated: player page section end name under first choices."""
import re
import sys
from collections import namedtuple

Row = namedtuple("Row", "player page section end name under first choices")
lines = open(sys.argv[1], encoding="utf-8").read().split("\n")
assert lines[0].startswith("# ") and len(lines[0].split(" ")) == 3, lines[0]
assert lines[1] == "\t".join(Row._fields), lines[1]
raw = [line.split("\t") for line in lines[2:] if line]
rows = [Row(*r) for r in raw if len(r) == len(Row._fields)]


def find(player, page, name):
    return [r for r in rows if r.player == player and r.page == page and r.name == name]


def has(player, page, name):
    return bool(find(player, page, name))


def first(player, page, name):
    found = find(player, page, name)
    assert len(found) == 1, (player, page, name, found)
    return found[0].first


def choices(player, page, name):
    found = find(player, page, name)
    assert len(found) == 1, (player, page, name, found)
    return found[0].choices.split("|")


ALL = ("rs2ii", "r1", "r3proii", "ap80", "m1plus")


def who(page, name):
    return tuple(p for p in ALL if has(p, page, name))


assert who("Buttons", "Fn slider") == ("rs2ii",)
assert who("Settings", "Wi-Fi") == who("Sync", "Wi-Fi sync") == who("Sync", "Pick music") == ALL[1:]
assert who("Play from other apps", "AirPlay") == who("Play from other apps", "DLNA") == ("r1", "r3proii", "ap80")
assert who("Sync", "Wi-Fi transfer") == ALL[1:]
assert who("Display", "Boot logo") == ("rs2ii", "r1", "r3proii")
assert who("Equalizers", "MSEB") == who("USB", "USB DAC") == ALL[:4]
assert who("Buttons", "Previous") == ("rs2ii", "r3proii", "ap80", "m1plus")
assert who("Buttons", "Volume up") == ("r1", "r3proii")
assert who("Darwin", "Harmonic controller") == ("rs2ii",)  # each player with its own converter
assert who("Output and DAC", "Darwin") == ("rs2ii",) and who("Output and DAC", "DAC") == ALL[1:]
assert who("Output and DAC", "DSD output") == ALL
assert who("Card", "Format card") == who("Card", "Check card") == who("Settings", "Backup and restore") == ALL
assert who("Scan and folders", "Same song check") == ALL
# USB transfer is with USB DAC, and on the first page where there is no USB DAC; Sync details where there is no Wi-Fi sync.
assert who("USB", "USB transfer") == ALL[:4] and who("Settings", "USB transfer") == ("m1plus",)
assert who("USB", "Sync details") == ("rs2ii",) and who("Wi-Fi sync", "Sync details") == ALL[1:]
assert first("m1plus", "Display", "Larger controls") == "off" and first("r1", "Display", "Larger controls") == "on"
assert choices("r3proii", "Battery and power", "Battery display") == ["Icon and percent", "Icon", "Percent", "Hidden", "Percent in the icon"]
assert {r.name for r in rows if r.page == "Organize"} >= {"Split at", "Artists not to split", "Split album artists"}
assert all(len(r) == 8 for r in raw) and all("|" not in r.name for r in rows)
assert not [r for r in rows if r.page == "Music settings" or r.name == "Music settings"]  # gone since the pages of D456


def groups(player):  # the first page's, each with its rows, in their order
    out = []
    for r in rows:
        if r.player == player and r.page == "Settings":
            if not out or out[-1][0] != r.section:
                out.append((r.section, []))
            out[-1][1].append(r.name)
    return out


# As settings-map-test.c's pages_are_as_planned() has them, for what is true of each player.
def planned(connections):
    return [
        ("SOUND", ["Output and DAC", "Equalizers", "Volume and replay gain"]),
        ("PLAYBACK", ["Music playback", "Audiobooks and podcasts"]),
        ("LIBRARY", ["Scan and folders", "Organize"]),
        ("APPEARANCE", ["Display", "Now Playing", "Home", "Music page", "Albums and artists"]),
        ("CONTROLS", ["Buttons", "Quick controls"]),
        ("CONNECTIONS", connections),
        ("SYSTEM", ["Battery and power", "Language", "Keyboard", "Date and time", "Backup and restore", "Card",
                    "Software update", "About"]),
    ]


assert groups("rs2ii") == planned(["USB"]), groups("rs2ii")
for player in ("r1", "r3proii", "ap80"):
    assert groups(player) == planned(["Wi-Fi", "Bluetooth", "Sync", "Play from other apps", "USB"]), groups(player)
assert groups("m1plus") == planned(["Wi-Fi", "Bluetooth", "Sync", "USB transfer"]), groups("m1plus")
# The first values the engine or the session keeps, not the model: each as it is where nothing is saved, which is a new
# setup and after Reset all settings. Oasis's src/ at 0.9.0-beta.22, and Sonix's sonix-player/src/system at its pin,
# 947b232. A page's rows of one name (a player's two 24-hour clocks) have one first value.
FIRST = {
    # organize_start.c (D431); what it leaves: library.c:4029, 4051, lib_sonix.c:7342
    ("Settings", "Organize"): "Artists split, and more",
    ("Organize", "Use track artist"): "on", ("Organize", "Split artists"): "on", ("Organize", "Split genres"): "on",
    ("Organize", "Split album artists"): "off", ("Organize", "Join albums"): "off", ("Organize", "Ignore articles"): "on",
    ("Organize", "Sort by pinyin"): "off",  # with the language, English at first (D498)
    # darwin.c:123 to 131
    ("Output and DAC", "Darwin"): "Darwin Default \u00b7 Low gain", ("Darwin", "Filter"): "Darwin Default",
    ("USB DAC", "Filter"): {"rs2ii": "Darwin Default", "r1": "", "r3proii": "", "ap80": ""},  # a converter's is under its name
    ("Darwin", "NOS"): "off", ("Darwin", "Harmonic controller"): "off",
    # lib_sonix.c:7548 to 7569, and play_setting() at 1246
    ("Output and DAC", "DAC"): {
        "r1": "Fast roll-off, low latency \u00b7 Low gain", "r3proii": "Fast roll-off, low latency \u00b7 Low gain",
        "ap80": "Fast roll-off \u00b7 Low gain", "m1plus": "Linear phase fast roll-off low ripple \u00b7 Low gain"},
    ("DAC", "NOS"): "off", ("DAC", "DRE"): "on", ("Output and DAC", "DSD output"): "DoP",
    ("Music playback", "Gapless playback"): "on",  # gapless_default.c (D425)
    ("Music playback", "Crossfade"): "Off", ("Music playback", "Resume where you left off"): "on",
    ("Music playback", "Shuffle albums"): "off", ("Music playback", "Next album in order"): "off",
    ("Volume and replay gain", "Volume at start"): "Last used", ("Volume and replay gain", "Line out"): "off",
    ("Volume and replay gain", "Digital output"): "off",
    ("Buttons", "Headphone remote"): "on",  # remote_default.c (D390)
    # alsa-controls.c:1183, 1186; eq.c:259, 261; replaygain.c:25, 47
    ("Volume and replay gain", "Volume limit"): "Off", ("Volume limit", "Volume limit"): "off",
    ("Volume limit", "3.5 mm jack"): "100%", ("Volume limit", "4.4 mm jack"): "100%", ("Volume limit", "USB-C"): "100%",
    ("Volume and replay gain", "Channel balance"): "Off", ("Channel balance", "Channel balance"): "off",
    ("Channel balance", "Left and right"): "Center",
    ("Volume and replay gain", "Replay gain"): "Off", ("Replay gain", "Replay gain"): "Off", ("Replay gain", "Pre-amp"): "0.0 dB",
    # eq.c:170, 218 to 247, 273 to 281
    ("Settings", "Equalizers"): "Off", ("Equalizers", "Equalizer"): "Off", ("Equalizers", "Parametric EQ"): "Off",
    ("Equalizers", "MSEB"): "Off", ("Equalizer", "Equalizer"): "off", ("Equalizer", "Presets"): "Flat",
    ("Parametric EQ", "Parametric EQ"): "off", ("Parametric EQ", "Pre-gain"): "0.0 dB",
    ("MSEB", "MSEB"): "off", ("MSEB", "Presets"): "Flat", ("MSEB", "Range"): "100",
    ("Band 1", "On"): "off", ("Band 1", "Type"): "Peak", ("Band 1", "Frequency"): "31 Hz", ("Band 1", "Gain"): "0.0 dB",
    ("Band 1", "Q"): "1.00",
    # clock.c:613, 615, 787
    ("Date and time", "Set automatically"): "on", ("Date and time", "24-hour clock"): "on",
    ("Date and time", "Daylight saving"): "off",
    # wifi.c:1493; bluetooth.c:3865, 3866; airplay.c, dlna.c and wifitransfer.c start off and keep nothing
    ("Settings", "Wi-Fi"): "Off", ("Wi-Fi", "Wi-Fi"): "off", ("Settings", "Bluetooth"): "Off", ("Bluetooth", "Bluetooth"): "off",
    ("Bluetooth", "Shared volume"): "on", ("AirPlay", "AirPlay"): "off", ("DLNA", "DLNA"): "off",
    ("Wi-Fi transfer", "Wi-Fi transfer"): "off", ("USB", "USB DAC"): "Off",
    # session.c:3334 to 3354, over the model's
    ("Display", "Screen off after"): "5 minutes", ("Battery and power", "Standby"): "on",
    ("Battery and power", "Stop at about 80%"): "off", ("Battery and power", "Charge at 500 mA"): "off",
    ("Battery and power", "Status light"): "On",
    ("Display", "Boot logo"): "Standard",  # lib_sonix.c:3658
}
for (page, name), value in FIRST.items():
    assert who(page, name), (page, name)
    for p in who(page, name):
        expected = value[p] if isinstance(value, dict) else value
        # which buttons are locked in the dark, the remote's among them, is the model's
        found = {r.first for r in find(p, page, name) if r.section != "LOCKED WITH THE SCREEN OFF"}
        assert found == {expected}, (p, page, name, expected, found)


for page, flat in (("Equalizer", "0 dB"), ("MSEB", "0")):  # each band, eq.c:247 and 281
    assert {r.first for r in rows if r.page == page and r.end == "value" and r.name != "Presets"} == {flat}


def taken(player, page, section):  # the choices taken at rest under a heading: pills, or a ticked list's
    return [r.name for r in rows if (r.player, r.page, r.section) == (player, page, section) and (r.first == "chosen" or r.end == "check")]


def under(player, page, section, name):
    return [r.under for r in find(player, page, name) if r.section == section]


for p in ALL:
    converter = "Darwin" if p == "rs2ii" else "DAC"
    assert taken(p, converter, "GAIN") == ["Low"], taken(p, converter, "GAIN")
    assert taken(p, converter, "DSD GAIN COMPENSATION") == {"rs2ii": ["0 dB"], "m1plus": []}.get(p, ["Off"])
    # what a tag is split at (library.c:3993; genres at ; alone) and the names left whole, organize_start.c's
    assert under(p, "Organize", "ARTISTS", "Split at") == [";  /  &  feat."] and under(p, "Organize", "GENRES", "Split at") == [";"]
    assert under(p, "Organize", "ARTISTS", "Artists not to split") == ["26 artists"]
    assert [r.name for r in rows if r.player == p and r.page == "Split at" and r.first == "on"] == [";", "/", "&", "feat., ft., featuring"]
assert taken("rs2ii", "Digital filter", "FILTER") == ["Darwin Default"]
assert [taken(p, "DAC", "FILTER") for p in ALL[1:]] == [["Fast roll-off, low latency"]] * 2 + [
    ["Fast roll-off"], ["Linear phase fast roll-off low ripple"]]

# The stand-ins' own data (wireless_demo.c, lib_demo.c, ui.c's demo backups) is written as the kind of thing it is.
STAND_INS = ("Sennheiser Momentum 4", "AirPods Pro", "Pixel 9 Pro", "Lakeside 5G", "Corner Cafe", "Studio Mac", "DESK-PC",
             "dunes.jpg", "Evening listening", "Downloads/Weightless.mp3", "Nov 6, 2026, 16:30", "Before the trip",
             "New York", "SBC", "LDAC")
assert not [r for r in rows if {r.page, r.section, r.name} & set(STAND_INS)], [
    r for r in rows if {r.page, r.section, r.name} & set(STAND_INS)][:5]
assert who("<Bluetooth device>", "<codec>") == ALL[1:] and who("Bluetooth", "<Bluetooth device>") == ALL[1:]
assert who("Wi-Fi", "<Wi-Fi network>") == who("Wi-Fi sync", "<computer>") == ALL[1:]
assert who("Backup and restore", "<backup>") == ALL and who("Duplicates", "<file>") == ALL
assert not [r for r in rows if re.search(r"\d", r.section)]  # "4 OF 6" is "<count> OF <count>"
assert len(rows) == len({(r.player, r.page, r.section, r.name) for r in rows})  # each once
print("OASIS_SETTINGS_LIST_TEST_OK rows=%d" % len(rows))
