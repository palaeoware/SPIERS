#!/usr/bin/env python3
"""
Remove commented-out code. Report only unless --apply is given.

usage: remove_commented_code.py PATH... [--apply] [--show]

A // comment line whose text ends with ';' and has no four plain words in a row (a sentence that ends
with ';') is taken as code and removed, and with it neighbouring
commented braces and if/for/while/else heads. A /* ... */ block (not a /** Doxygen block) holding a ';'
goes too. Comments in words ("// load the slice first") stay. --show prints each line it would remove,
so a dry run can be checked line by line; check the diff after --apply as well: a comment that explains
with a code example ends in ';' too.

All SPIERS code is released under the GNU General Public License (see spierstools.py).
"""

import argparse
import re

import spierstools

COMMENT = re.compile(r'^\s*//(?!/)\s*(.*?)\s*$')
CODE = re.compile(r';\s*(//.*)?$')
PROSE = re.compile(r'\b[A-Za-z]+ [A-Za-z]+ [A-Za-z]+ [A-Za-z]+\b')  # four plain words in a row: a sentence
BRACE = re.compile(r'^[{}]\s*;?$')
HEAD = re.compile(r'^(if|for|while|else)\b.*\)\s*$|^else$')


def clean(text):
    lines = text.split('\n')
    remove = set()
    for index, line in enumerate(lines):
        match = COMMENT.match(line)
        if match and match.group(1) and CODE.search(match.group(1)) and not PROSE.search(match.group(1)):
            remove.add(index)
    changed = True
    while changed:
        changed = False
        for index, line in enumerate(lines):
            if index in remove:
                continue
            match = COMMENT.match(line)
            if match and (BRACE.match(match.group(1)) or HEAD.match(match.group(1))) \
                    and ((index - 1) in remove or (index + 1) in remove):
                remove.add(index)
                changed = True
    removed = [lines[index] for index in sorted(remove)]
    text = '\n'.join(line for index, line in enumerate(lines) if index not in remove)

    def block(match):
        if ';' in match.group(1) and not match.group(1).lstrip().startswith('*'):
            removed.append(match.group(0).strip())
            return ''
        return match.group(0)

    text = re.sub(r'[ \t]*(?<!/)/\*(?![*!])(.*?)\*/[ \t]*\n?', block, text, flags=re.S)
    return text, removed


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('paths', nargs='+')
    parser.add_argument('--apply', action='store_true', help='write the changes (default: report only)')
    parser.add_argument('--show', action='store_true', help='print every line that would be removed')
    args = parser.parse_args()
    changes = []
    for path in spierstools.source_files(args.paths):
        new_text, removed = clean(spierstools.read(path))
        if removed:
            changes.append((path, len(removed)))
            if args.show:
                for line in removed:
                    print('   %s: %s' % (path, line.strip()[:160]))
            if args.apply:
                spierstools.write(path, new_text)
    spierstools.report(changes, args.apply, 'commented-out lines or blocks')


if __name__ == '__main__':
    main()
