#!/usr/bin/env python3
"""
Merge the naming fixes clang-tidy saved (run_clang_tidy.sh), list them, or apply one folder's. Apply is
a dry run unless --apply is given.

usage: merge_fixes.py list  FIXES_DIR --src SRC
       merge_fixes.py apply FIXES_DIR --src SRC --folder FOLDER [--overrides FILE] [--apply]

  FIXES_DIR  the YAML files run_clang_tidy.sh wrote
  SRC        the source folder, for example SPIERSedit/src
  FOLDER     a folder below SRC, for example io or gui/mainwindow: the renames whose warning is in a file
             under it are applied, with every replacement they need (also in headers elsewhere)
  FILE       lines "old new" that replace clang-tidy's choice: a clearer name (GSflag sourceIsGrey) or the
             old name itself to keep it (THRESHOLD THRESHOLD, a constant that is not a local)

list prints each folder's renames as old->new, with how many places, to read before applying. clang-tidy
only changes the case (GSflag -> gSflag): give unclear names a real one in the overrides file.
clang-tidy does not see a new name clashing with another in a nested scope or a member: build with
SPIERSedit/tests/scripts/build.sh --hiding-warnings after applying, and rename what it reports.

All SPIERS code is released under the GNU General Public License (see ../spierstools.py).
"""

import argparse
import collections
import glob
import os
import re
import sys


def unquote(value):
    value = value.strip()
    if value.startswith("'"):
        return value[1:-1].replace("''", "'")
    if value.startswith('"'):
        return value[1:-1].encode().decode('unicode_escape')
    return value


def norm(path):
    return os.path.normcase(os.path.normpath(path)).replace('\\', '/')


def load(fixes_dir):
    """{(file, offset): {'name', 'replacements'}} from every YAML file, duplicates merged."""
    diagnostics = {}
    for path in glob.glob(os.path.join(fixes_dir, '*.yaml')):
        with open(path, encoding='utf-8') as handle:
            text = handle.read()
        for block in re.split(r'\n  - DiagnosticName:', text)[1:]:
            if not block.strip().startswith('readability-identifier-naming'):
                continue
            message = unquote(re.search(r'Message:\s+(.*)', block).group(1))
            name = re.search(r"'(\w+)'", message).group(1)
            file = norm(unquote(re.search(r'\n      FilePath:\s+(.*)', block).group(1)))
            offset = int(re.search(r'\n      FileOffset:\s+(\d+)', block).group(1))
            entry = diagnostics.setdefault((file, offset), {'name': name, 'replacements': set()})
            for replacement in re.finditer(r'- FilePath:\s+(.*)\n\s+Offset:\s+(\d+)\n\s+Length:\s+(\d+)\n\s+ReplacementText:\s+(.*)', block):
                entry['replacements'].add((norm(unquote(replacement.group(1))), int(replacement.group(2)),
                                           int(replacement.group(3)), unquote(replacement.group(4))))
    return diagnostics


def relative(file, src):
    return file[len(src) + 1:] if file.startswith(src + '/') else file


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('command', choices=['list', 'apply'])
    parser.add_argument('fixes_dir')
    parser.add_argument('--src', required=True)
    parser.add_argument('--folder')
    parser.add_argument('--overrides')
    parser.add_argument('--apply', action='store_true', help='write the changes (default: report only)')
    args = parser.parse_args()

    src = norm(os.path.abspath(args.src))
    diagnostics = load(args.fixes_dir)

    if args.command == 'list':
        by_folder = collections.defaultdict(collections.Counter)
        for (file, _), entry in diagnostics.items():
            new = next(iter(entry['replacements']))[3] if entry['replacements'] else '?'
            by_folder[os.path.dirname(relative(file, src))][(entry['name'], new)] += 1
        for folder in sorted(by_folder):
            print('== %s (%d names)' % (folder or '.', len(by_folder[folder])))
            print('   ' + '  '.join('%s->%s (%d)' % (old, new, count) for (old, new), count in sorted(by_folder[folder].items())))
        return

    if not args.folder:
        sys.exit('apply needs --folder')
    folder = args.folder.strip('/\\').replace('\\', '/').lower()
    overrides = {}
    if args.overrides:
        with open(args.overrides, encoding='utf-8') as handle:
            for line in handle:
                fields = line.split('#', 1)[0].split()
                if len(fields) >= 2:
                    overrides[fields[0]] = fields[1]
    per_file = collections.defaultdict(set)
    for (file, _), entry in diagnostics.items():
        if not relative(file, src).lower().startswith(folder + '/'):
            continue
        for replacement_file, offset, length, text in entry['replacements']:
            per_file[replacement_file].add((offset, length, overrides.get(entry['name'], text), entry['name']))
    total = 0
    for file, replacements in sorted(per_file.items()):
        with open(file, 'rb') as handle:
            data = handle.read()
        for offset, length, text, old in sorted(replacements, reverse=True):
            if data[offset:offset + length].decode() != old:
                sys.exit('%s changed since clang-tidy ran (expected %s at %d): run it again' % (file, old, offset))
            data = data[:offset] + text.encode() + data[offset + length:]
        if args.apply:
            with open(file, 'wb') as handle:
                handle.write(data)
        print('%s%s: %d replacements' % ('' if args.apply else '[dry run] ', relative(file, src), len(replacements)))
        total += len(replacements)
    print('%s%d replacements in %d files' % ('' if args.apply else '[dry run] ', total, len(per_file)))


if __name__ == '__main__':
    main()
