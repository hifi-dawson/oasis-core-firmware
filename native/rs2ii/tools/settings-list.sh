#!/bin/bash
# Every Settings row each player draws, from the demo build, for the guides' settings tables (docs/BUILD-AND-TEST.md,
# "The settings list on the host"). Built for the host (x86, in WSL) as tools/asan-check.sh builds oasis-asan, in a
# folder of its own; run with --settings-list once for each player; the rows written to OUT.tsv:
#
#   tools/settings-list.sh OUT.tsv [SONIX_PLAYER_DIR] [BUILD_DIR]
#
# OUT.tsv: "# <VERSION> <commit>", the column names, then a row a line, tab-separated: player page section end name
# under first choices. Written only when the whole run passes. The list is held to two things.
#
# Settings' own search (settings_find.c, find_all), which each run says as it stands for its player: a setting it knows
# that is no row of the list, by its page, heading and name, is NOT FOUND, and a switch, drop-down, value or chevron row
# it does not know NOT KNOWN, each with the players it is so for. A setting that is only the heading over its choices is
# excused, but NO CHOICES for a player whose list has none of them there. A setting in settings_find.c, or a page in
# settings_map.c, that no player's search has, by its key, is NEVER KNOWN.
#
# And the source, for the pages that make their own rows (settings_map.c's are drawn in settings_pages.inc from their
# keys, which the search has): a grow(, dropdown( or dropdown_said( call whose title is a literal T("..."), or one with a
# string macro's words in it (FLOW_LABEL's), in a function some player's run drew from, that no player's run drew is
# NEVER DRAWN. A title chosen by a condition among such words is said as CONDITIONAL, each word in the list or NOT IN
# THE LIST; a call whose title is none of these (a name from a table or the library) as UNREAD. Neither of these two
# fails the run.
#
# Each of the others does, unless tools/settings-list-unseen.txt excuses it (NO CHOICES has no excuse), as does an excuse
# no longer needed. So does a page in settings_list.inc's table that no player reaches, NEVER REACHED; and a player's own
# run, on a row that leads to a page not in that table or does something the list does not know.
#
# The first values are a new setup's: settings_list.inc sets what the demo's library and clock have otherwise, Organize by
# the release's own organize_start.c, with settings-list-start.c in Sonix's place.
set -u
OUT_TSV=${1:?Use: tools/settings-list.sh OUT.tsv [SONIX_PLAYER_DIR] [BUILD_DIR]}
HERE=$(cd "$(dirname "$0")/.." && pwd)
SONIX=${2:-/root/oasis-build/sonix/sonix-player}
OUT=${3:-/root/oasis-build/settings-list}
PLAYERS="rs2ii r1 r3proii ap80 m1plus"
mkdir -p "$OUT/obj" "$OUT/run"
CFLAGS="-O1 -g -fsanitize=address -fno-omit-frame-pointer -D_FILE_OFFSET_BITS=64 -DLV_CONF_INCLUDE_SIMPLE=1
 -DRS2II_DISPLAY_LEASE_LIBRARY=1 -I$SONIX -I$SONIX/lvgl -I$SONIX/lvgl/src $(pkg-config --cflags freetype2)"
if [ ! -f "$OUT/liblvgl.a" ]; then
  find -L "$SONIX/lvgl/src" -name '*.c' | while read -r src; do
    echo "gcc $(echo $CFLAGS) -c $src -o $OUT/obj/$(echo "$src" | md5sum | cut -c1-16).o"
  done | xargs -P "$(nproc)" -I{} sh -c '{}'
  ar rcs "$OUT/liblvgl.a" "$OUT"/obj/*.o
fi
gcc $CFLAGS -o "$OUT/oasis-list" "$HERE"/src/main.c "$HERE"/src/ui.c "$HERE"/src/model.c "$HERE"/src/menu_art.c "$HERE"/src/lib_demo.c "$HERE"/src/pinyin.c "$HERE"/src/flow.c "$HERE"/src/prefs.c "$HERE"/src/files.c "$HERE"/src/card_layout.c "$HERE"/src/clock_zone.c \
  "$HERE"/src/display_lease.c "$HERE"/src/device.c "$HERE"/src/touch_pressure.c "$HERE"/src/wireless_demo.c "$HERE"/src/wifi_rest.c "$HERE"/src/loudness.c "$HERE"/src/lib_tools.c "$HERE"/src/same_song.c "$HERE"/src/picks.c "$HERE"/src/last_sync.c "$HERE"/src/ws_json.c "$HERE"/src/settings_map.c "$HERE"/src/settings_words.c "$HERE"/src/settings_find.c "$HERE"/src/organize_start.c "$SONIX"/src/system/input/kana.c -I"$HERE/src" "$HERE"/tools/settings-list-start.c "$OUT/liblvgl.a" $(pkg-config --libs freetype2) -lpthread -lm || exit 1
cp -r "$HERE/package/fonts" "$HERE/package/art" "$OUT/run/"

# The head line: the version, and the commit, read through the worktree's own git folder where git cannot open a tree
# that Windows made (its .git names that folder with a drive letter).
TOP=$(cd "$HERE/../.." && pwd)
COMMIT=$(git -c safe.directory='*' -C "$TOP" rev-parse --short HEAD 2> /dev/null)
if [ -z "$COMMIT" ] && [ -f "$TOP/.git" ]; then
  GITDIR=$(sed -n 's/^gitdir: //p' "$TOP/.git" | sed -E 's#^([A-Za-z]):#/mnt/\L\1#')
  COMMIT=$(git -c safe.directory='*' --git-dir="$GITDIR" rev-parse --short HEAD 2> /dev/null)
fi
[ -n "$COMMIT" ] || { echo "settings-list: no commit for the head line"; exit 1; }

rc=0
{
  echo "# $(cat "$TOP/VERSION") $COMMIT"
  printf 'player\tpage\tsection\tend\tname\tunder\tfirst\tchoices\n'
} > "$OUT/rows.tsv"
for player in $PLAYERS; do
  (cd "$OUT/run" && ASAN_OPTIONS=detect_leaks=0 timeout 300 "$OUT/oasis-list" --settings-list "$player" "$OUT/rows-$player.tsv" \
    > "$OUT/run-$player.log" 2> "$OUT/seen-$player.log")
  run=$?
  grep -A30 "ERROR: AddressSanitizer" "$OUT/seen-$player.log" | head -40
  grep -h "^OASIS_SETTINGS_LIST" "$OUT/run-$player.log" "$OUT/seen-$player.log"
  if [ $run -ne 0 ]; then
    echo "settings-list: $player's run ended $run"
    rc=1
  fi
  cat "$OUT/rows-$player.tsv" >> "$OUT/rows.tsv"
done
[ $rc -eq 0 ] || exit 1

# The list against the search, then the rows never drawn: every call's title read (a literal T("..."), one with a macro's
# words in it, or a choice of those by a condition), in a function that some run drew from, against what every run drew.
python3 - "$HERE/src" "$HERE/tools/settings-list-unseen.txt" "$OUT" $PLAYERS << 'EOF' || rc=1
import os, re, sys
src, excuses_file, out, players = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
seen, known = set(), {p: {} for p in players}  # known: (page, heading, name), in the search's order, each with its key
unreached = {p: {} for p in players}  # the page table's entries this player has no row to: the entry, its page
for p in players:
    for line in open(os.path.join(out, "seen-%s.log" % p), encoding="utf-8", errors="replace"):
        line = line.rstrip("\n")
        m = re.match(r"SEEN (.*):(\d+)$", line)
        if m:
            seen.add((os.path.basename(m.group(1)), int(m.group(2))))
        elif line.startswith("KNOWN\t"):
            page, section, name, key = line.split("\t")[1:]
            known[p].setdefault((page, section, name), set()).add(key)
        elif line.startswith("UNREACHED\t"):
            entry, page = line.split("\t")[1:]
            unreached[p][entry] = page
names, listed = set(), {p: {} for p in players}  # listed: (page, heading, name), each with what ends the row
for line in open(os.path.join(out, "rows.tsv"), encoding="utf-8").read().split("\n")[2:]:
    if line:
        player, page, section, end, name = line.split("\t")[:5]
        names.add(name)
        listed[player][(page, section, name)] = end
KINDS = ("NOT FOUND", "NOT KNOWN", "NEVER KNOWN", "NEVER DRAWN")
excuses, failed = {}, False  # (kind, page, file or function, name): whether it was needed
for line in open(excuses_file, encoding="utf-8"):
    if not line.strip() or line.startswith("#"):
        continue
    parts = [part.strip() for part in line.split("|")]
    if len(parts) != 4 or not all(parts) or parts[0] not in KINDS:
        print("settings-list-unseen.txt: not <what is said> | <where> | <name> | <why>: %s" % line.rstrip())
        sys.exit(1)
    for name in parts[2].split("; "):
        excuses[(parts[0], parts[1], name)] = False


def excused(kind, where, name):
    if (kind, where, name) not in excuses:
        return False
    excuses[(kind, where, name)] = True
    return True


def among(row, others):  # there by page and name, under the same heading where both have one
    return any(row[0] == o[0] and row[2] == o[2] and (not row[1] or not o[1] or row[1] == o[1]) for o in others)


def choices(p, row):  # whether the player's list has a choice under this heading; "" where its page draws no heading
    return any(o[0] == row[0] and o[1] in (row[1], "") and end in ("text", "check", "grip", "two") for o, end in listed[p].items())


def compare(kind, ours, others):  # what one side has and the other has not; never excused where another player's has it
    global failed
    missing = {}
    for p in players:
        for row in ours[p]:
            if not among(row, others[p]):
                missing.setdefault(row, []).append(p)
    for row, who in missing.items():
        elsewhere = any(among(row, others[p]) for p in players)
        if elsewhere or not excused(kind, row[0], row[2]):
            print("%s %s: %s" % (kind, " \u203a ".join(part for part in row if part), " ".join(who)))
            failed = True
        elif kind == "NOT FOUND" and not all(choices(p, row) for p in who):
            print("NO CHOICES %s: %s" % (" \u203a ".join(part for part in row if part), " ".join(p for p in who if not choices(p, row))))
            failed = True


compare("NOT FOUND", known, listed)
asked = {p: [row for row, end in listed[p].items() if end in ("switch", "drop", "value", "chevron")] for p in players}
compare("NOT KNOWN", asked, known)
STRING = r'"(?:[^"\\]|\\.)*"'
defines = {}  # a macro that is a string, FLOW_LABEL's "Sleeves"
for name in os.listdir(src):
    if name.endswith((".c", ".h", ".inc")):
        text = open(os.path.join(src, name), encoding="utf-8").read()
        for m in re.finditer(r"^#define\s+(\w+)\s+((?:%s\s*)+)$" % STRING, text, re.M):
            defines[m.group(1)] = "".join(s[1:-1] for s in re.findall(STRING, m.group(2)))


def unescape(s):
    return re.sub(r"\\(.)", r"\1", s)


def skip_string(text, j):  # past the literal starting at j
    k = j + 1
    while text[k] != text[j]:
        k += 2 if text[k] == "\\" else 1
    return k + 1


def call_args(text, j):  # the arguments of the call whose "(" is at j, split at its own commas
    args, start, depth, j = [], j + 1, 0, j + 1
    while True:
        c = text[j]
        if c in "\"'":
            j = skip_string(text, j)
            continue
        if text.startswith("/*", j):
            j = text.index("*/", j) + 2
            continue
        if c in "([{":
            depth += 1
        elif c in ")]}":
            if not depth:
                args.append(text[start:j])
                return args
            depth -= 1
        elif c == "," and not depth:
            args.append(text[start:j])
            start = j + 1
        j += 1


def top_level(e, chars):  # where each of chars falls outside brackets and strings
    places, depth, j = [], 0, 0
    while j < len(e):
        c = e[j]
        if c in "\"'":
            j = skip_string(e, j)
            continue
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif c in chars and not depth:
            places.append((j, c))
        j += 1
    return places


def words(e):  # the words a title can be, and whether by a condition; None where it cannot be read
    e = e.strip()
    marks = top_level(e, "?:")
    if marks and marks[0][1] == "?":
        nested = 0
        for at, c in marks[1:]:
            nested += 1 if c == "?" else -1
            if nested < 0:
                a, b = words(e[marks[0][0] + 1:at]), words(e[at + 1:])
                return (a[0] + b[0], True) if a and b else None
        return None
    if re.fullmatch(STRING, e):  # a name never translated, as Language's "English"
        return ([unescape(e[1:-1])], False)
    m = re.fullmatch(r"T\((.*)\)", e, re.S)
    if not m:
        return None
    parts = re.findall(r"%s|\w+|\S" % STRING, m.group(1))
    if not parts or not all(p.startswith('"') or p in defines for p in parts):
        return None
    return ([unescape("".join(p[1:-1] if p.startswith('"') else defines[p] for p in parts))], False)


HEAD = re.compile(r"^(?:static\s+|inline\s+)*[A-Za-z_][\w\s\*]*?\b(\w+)\s*\(")
WRAPPERS = {"grow", "dropdown", "dropdown_said", "grow_at", "dropdown_at"}  # the functions themselves, and what they hand on
for entry, page in unreached[players[0]].items():
    if all(entry in unreached[p] for p in players):
        print("NEVER REACHED entry %s of SL_PAGES, %s" % (entry, page))
        failed = True

found = {key for p in players for keys in known[p].values() for key in keys}
for file, until, title in (("settings_map.c", "set_page_title(", r'W\(%s\)' % STRING),
                           ("settings_find.c", "set_also(", r'(?:W\(%s\)|%s)' % (STRING, STRING))):
    text = open(os.path.join(src, file), encoding="utf-8").read()
    for m in re.finditer(r'"([a-z0-9-]+)",\s*(%s)' % title, text[:text.index(until)]):
        key, name = m.group(1), unescape(re.search(STRING, m.group(2)).group(0)[1:-1])
        if key not in found and not excused("NEVER KNOWN", file, key):
            print("NEVER KNOWN %s:%d %s, %s" % (file, text.count("\n", 0, m.start()) + 1, key, name))
            failed = True

calls, reached = [], set()  # (file, line, function, words or None, the title as written)
for name in sorted(os.listdir(src)):
    if name == "settings_pages.inc" or (name != "ui.c" and not name.endswith(".inc")):
        continue
    text = open(os.path.join(src, name), encoding="utf-8").read()
    starts = [0] + [m.end() for m in re.finditer(r"\n", text)]
    function, functions = None, []
    for line in text.split("\n"):
        head = HEAD.match(line)
        if head and not line.rstrip().endswith(";"):
            function = head.group(1)
        elif line.startswith("}"):
            function = None
        functions.append(function)
    for m in re.finditer(r"\b(?:grow|dropdown|dropdown_said)\s*\(", text):
        number = text.count("\n", 0, m.start()) + 1
        line = text[starts[number - 1]:text.find("\n", m.start())]
        function = functions[number - 1]
        if line.lstrip().startswith(("#", "static", "/*", "*")) or not function or function in WRAPPERS:
            continue
        args = call_args(text, m.end() - 1)
        title = args[2].strip() if len(args) > 2 else ""
        calls.append((name, number, function, words(title), " ".join(title.split())))
        if (name, number) in seen:
            reached.add(function)
for name, number, function, read, written in calls:
    if read is None:  # a name from a list or the library, or words it cannot follow: said, not checked
        print("UNREAD %s:%d %s() %s" % (name, number, function, written))
        continue
    if function not in reached:
        continue
    if read[1]:  # each of a condition's words, somewhere in the list
        for word in read[0]:
            print("CONDITIONAL %s:%d %s: %s" % (name, number, word, "in the list" if word in names else "NOT IN THE LIST"))
        continue
    title = read[0][0]
    if (name, number) in seen or excused("NEVER DRAWN", function, title):
        continue
    print("NEVER DRAWN %s:%d %s" % (name, number, title))
    failed = True
for excuse, used in excuses.items():
    if not used:
        print("EXCUSE NOT NEEDED %s" % " | ".join(excuse))
        failed = True
sys.exit(1 if failed else 0)
EOF
[ $rc -eq 0 ] || exit 1
cp "$OUT/rows.tsv" "$OUT_TSV" || exit 1
echo "OASIS_SETTINGS_LIST_OK players=$(echo $PLAYERS | wc -w) rows=$(($(wc -l < "$OUT_TSV") - 2))"
