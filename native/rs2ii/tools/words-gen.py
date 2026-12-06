#!/usr/bin/env python3
"""The interface's words in each language (D119): lang/strings.txt holds the English, a line each,
and lang/<code>.txt its lines as NUMBER=text; one not given stays English. Writes
src/words_tables.inc, sorted for the look-up in ui.c, after checking each line's %-formats match."""
import re
import sys
from pathlib import Path

here = Path(__file__).resolve().parent.parent
LANGUAGES = [('zh', '中文'), ('cs', 'Čeština'), ('de', 'Deutsch'), ('es', 'Español'), ('fr', 'Français'), ('it', 'Italiano'),
             ('ja', '日本語'), ('nl', 'Nederlands'), ('pl', 'Polski'), ('pt', 'Português (Brasil)'), ('ru', 'Русский')]
english = (here / 'lang/strings.txt').read_text(encoding='utf-8').split('\n')
if english and not english[-1]:
    english.pop()
FORMAT = re.compile(r'%[-+0-9.]*[a-zA-Z%]')
def kinds(text):
    """The arguments a line takes, in order: %.0s takes one and shows nothing, for the English plural's s."""
    return [m[-1] for m in FORMAT.findall(text)]
def c_string(text):
    return '"' + text + '"'  # the lines are as C writes them: \\n and \\" stand for themselves
def plain(text):
    return text.replace('\\n', '\n').replace('\\"', '"').replace('\\\\', '\\')
out = ['/* Made by tools/words-gen.py from lang/: do not edit. */',
       'typedef struct {\n    const char *code, *name;\n    const char *const *pairs;\n    int count;\n} WordLanguage;']
table = []
bad = 0
for code, name in LANGUAGES:
    path = here / 'lang' / f'{code}.txt'
    lines = {}
    for line in path.read_text(encoding='utf-8').split('\n') if path.exists() else []:
        number, eq, said = line.partition('=')
        if eq and number.isdigit():
            lines[int(number) - 1] = said.rstrip('\r')  # a space at either end can be meant
    pairs = []
    for i, en in enumerate(english):
        said = lines.get(i, '')
        if not said or said == en:
            continue
        if kinds(said) != kinds(en):
            print(f'{code}.txt line {i + 1}: formats differ: {en!r} / {said!r}')
            bad += 1
            continue
        pairs.append((en, said))
    pairs.sort(key=lambda p: plain(p[0]).encode('utf-8'))
    out.append(f'static const char *const WORDS_{code}[] = {{')
    out += [f'    {c_string(a)}, {c_string(b)},' for a, b in pairs]
    out.append('    NULL};' if not pairs else '};')
    table.append(f'    {{"{code}", "{name}", WORDS_{code}, {len(pairs)}}},')
    print(code, len(pairs), 'of', len(english))
out.append('static const WordLanguage WORD_LANGUAGES[] = {\n' + '\n'.join(table) + '\n};')
out.append('#define WORD_LANGUAGE_COUNT (int)(sizeof(WORD_LANGUAGES) / sizeof(WORD_LANGUAGES[0]))')
(here / 'src/words_tables.inc').write_text('\n'.join(out) + '\n', encoding='utf-8')
sys.exit(1 if bad else 0)
