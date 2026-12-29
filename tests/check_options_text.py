#!/usr/bin/env python3
"""Checks the OPTIONS menu's text table (src/game/OptionsText.h): unique
snake_case keys, every line GameOptions.cpp draws has one, and the launcher's
French and German (when the launcher is beside this repository, or at
RE1_LAUNCHER_DIR) use no key the game does not know.

    python tests/check_options_text.py
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LAUNCHER = os.environ.get('RE1_LAUNCHER_DIR',
                          os.path.join(os.path.dirname(ROOT), 'resident-evil-decomp-launcher'))

# Drawn, but the same in every language: key caps, pad directions, the names of
# the languages, and the pieces of a composed line.
SAME = {'ENTER', 'SPACE', 'CTRL', 'SHIFT', 'ESC', 'BSLASH', 'NUM.', 'NUM%d', 'LT', 'RT',
        'LS-U', 'LS-D', 'LS-L', 'LS-R', 'DP-U', 'DP-D', 'DP-L', 'DP-R',
        'ENGLISH', 'JAPANESE', 'ADVANCED*', '%s + WESTERN', 'DC'}


def read(*path):
    with open(os.path.join(*path), encoding='utf-8-sig') as f:
        return f.read()


def main():
    rows = re.findall(r'^    \{ "([^"]*)", "([^"]*)" \},', read(ROOT, 'src/game/OptionsText.h'), re.M)
    keys = [k for k, _ in rows]
    texts = [t for _, t in rows]
    bad = ['key %s is not lower_case_with_underscores' % k for k in keys
           if not re.fullmatch(r'[a-z0-9]+(_[a-z0-9]+)*', k)]
    bad += ['key %s twice' % k for k in sorted(set(keys)) if keys.count(k) > 1]
    bad += ['line "%s" twice' % t for t in sorted(set(texts)) if texts.count(t) > 1]

    code = re.sub(r'//.*|#include.*', '', read(ROOT, 'src/game/GameOptions.cpp'))
    drawn = {s for s in re.findall(r'"((?:[^"\\\n]|\\.)*)"', code)
             if re.search(r'[A-Z]{2}', s) and not re.search(r'\.\w{3}$', s)}
    bad += ['"%s" has no key in OptionsText.h' % s for s in sorted(drawn - set(texts) - SAME)]

    path = os.path.join(LAUNCHER, 'src/core/LanguageText.cpp')
    if os.path.exists(path):
        for name, body in re.findall(r'const char (k\w+Options)\[\] = R"json\((.*?)\)json"',
                                     read(path), re.S):
            bad += ['%s: unknown key %s' % (name, k)
                    for k in json.loads(body)['menu'] if k not in keys]
    for b in bad:
        print(b)
    print('%d menu lines, %d problem(s)' % (len(rows), len(bad)))
    return 1 if bad or not rows else 0


if __name__ == '__main__':
    sys.exit(main())
