#!/usr/bin/env python3
"""
Rename free functions, classes, globals, enum values or any other names, by a map, in C++ sources and
Markdown documents. Report only unless --apply is given.

usage: rename_identifiers.py MAP PATH... [--apply] [--slot-strings]

  MAP    one rename per line: "Old new", optionally followed by the word "member" ('#' starts a comment)
  PATH   files or folders (.cpp, .h and .md files under them are used)

In code, every whole-word use is renamed, except after '.', '->' or '::' (another class's member of the
same name), unless the line says "member": then those are renamed too. String literals are left alone,
except with --slot-strings a string that names a slot in a call such as invokeWindowSlot("Old") or
QMetaObject::invokeMethod(object, "Old"). In comments and Markdown only 'Old(' (a call or reference)
and `Old` in backticks are renamed, so ordinary words are safe.

This is a text tool, not a C++ parser: build and run the tests afterwards; the compiler finds what it
missed. To rename members of one class only, use rename_members.py.

All SPIERS code is released under the GNU General Public License (see spierstools.py).
"""

import argparse
import re

import spierstools

SLOT_CALL = re.compile(r'(invokeWindowSlot\(|invokeSlot\(|\binvoke\(|\bpress\(|\btimed\(|invokeMethod\([^,;]*,\s*)$')


def rename_code(code, pairs):
    count = 0
    for old, new, member in pairs:
        pattern = r'\b' + old + r'\b' if member else r'(?<![\w.>:])' + old + r'\b'
        code, hits = re.subn(pattern, new, code)
        count += hits
    return code, count


def rename_prose(text, pairs):
    count = 0
    for old, new, member in pairs:
        text, hits = re.subn(r'(?<![\w.>:])' + old + r'\(', new + '(', text)
        count += hits
        text, hits = re.subn(r'`' + old + r'`', '`' + new + '`', text)
        count += hits
        if member:
            text, hits = re.subn(r'(?<=::|->)' + old + r'\(', new + '(', text)
            count += hits
    return text, count


def rename_cpp(text, pairs, slot_strings):
    pieces = []
    recent = ''  # the last 80 characters before the current piece
    count = 0
    for kind, piece in spierstools.split_cpp(text):
        if kind == 'code':
            piece, hits = rename_code(piece, pairs)
        elif kind == 'comment':
            piece, hits = rename_prose(piece, pairs)
        else:
            hits = 0
            if slot_strings and SLOT_CALL.search(recent):
                for old, new, _ in pairs:
                    if piece == '"' + old + '"':
                        piece = '"' + new + '"'
                        hits = 1
        pieces.append(piece)
        recent = (recent + piece)[-80:]
        count += hits
    return ''.join(pieces), count


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('map')
    parser.add_argument('paths', nargs='+')
    parser.add_argument('--apply', action='store_true', help='write the changes (default: report only)')
    parser.add_argument('--slot-strings', action='store_true', help='also rename slot names in invoke calls')
    args = parser.parse_args()

    pairs = [(fields[0], fields[1], 'member' in fields[2:]) for fields in spierstools.load_map(args.map, 2)]
    changes = []
    for path in spierstools.source_files(args.paths, ('.cpp', '.h', '.md')):
        text = spierstools.read(path)
        if path.endswith('.md'):
            new_text, count = rename_prose(text, pairs)
        else:
            new_text, count = rename_cpp(text, pairs, args.slot_strings)
        if count:
            changes.append((path, count))
            if args.apply:
                spierstools.write(path, new_text)
    spierstools.report(changes, args.apply, 'renames')


if __name__ == '__main__':
    main()
