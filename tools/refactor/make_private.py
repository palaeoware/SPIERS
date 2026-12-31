#!/usr/bin/env python3
"""
Move public members of classes into their private section, with their doc comments. Report only unless
--apply is given.

usage: make_private.py LIST --src SRC [--apply]

  LIST   one member per line: "header Class member" (header relative to SRC)
  SRC    the source folder, for example SPIERSedit/src

A member declared under "public slots:" goes to "private slots:", any other to "private:", both added
at the end of the class. Its /** ... **/ block or /// lines directly above it move with it, and an
inline body moves whole.

Which members to list: a member is a candidate when nothing outside its class uses it. Search for its
name outside the class's own .h and .cpp; also look inside the class's .cpp for uses from other code
there (a free function, a helper class in an anonymous namespace), which must keep it public. Then
build: the compiler reports every use from outside ("cannot access private member"). Members named in
a form's signal and slot connections or found by name (invokeMethod, connectSlotsByName) are used from
outside although no code names them.

All SPIERS code is released under the GNU General Public License (see spierstools.py).
"""

import argparse
import os
import re
import sys

import spierstools


def find_member(lines, start, end, name):
    """Index of the member's declaration and the access label it is under."""
    access = None
    for index in range(start, end):
        label = re.match(r'\s*(public|protected|private)(\s+slots)?\s*:', lines[index])
        if label:
            access = label.group(1) + (' slots' if label.group(2) else '')
            continue
        stripped = lines[index].strip()
        if stripped.startswith(('//', '*', '/*')) or stripped.startswith('return '):
            continue
        if re.search(r'[\s\*&>~]' + name + r'\s*(\(|(\[[^\]]*\])?\s*(=[^;]*)?;)', lines[index]):
            return index, access
    return None, access


def member_extent(lines, found):
    """First and last line of the member with its doc comment and body."""
    first = found
    if first > 0 and lines[first - 1].strip().endswith('**/'):
        while not lines[first - 1].strip().startswith('/**'):
            first -= 1
        first -= 1
    else:
        while first > 0 and lines[first - 1].strip().startswith('///'):
            first -= 1
    last = found
    while ';' not in lines[last] and '{' not in lines[last]:
        last += 1
    if '{' in lines[last]:
        depth = 0
        while True:
            depth += lines[last].count('{') - lines[last].count('}')
            if depth == 0:
                break
            last += 1
    return first, last


def privatise(text, class_name, names):
    lines = text.split('\n')
    start = next((i for i, line in enumerate(lines) if re.match(r'^(class|struct)\s+' + class_name + r'\b[^;]*$', line)), None)
    if start is None:
        sys.exit('no class %s' % class_name)
    end = next(i for i in range(start, len(lines)) if lines[i].startswith('};'))
    moved = {'private slots:': [], 'private:': []}
    remove = set()
    for name in names:
        found, access = find_member(lines, start, end, name)
        if found is None:
            sys.exit('%s::%s not found' % (class_name, name))
        if access not in ('public', 'public slots'):
            sys.exit('%s::%s is %s already' % (class_name, name, access or 'private (class default)'))
        first, last = member_extent(lines, found)
        moved['private slots:' if access == 'public slots' else 'private:'] += lines[first:last + 1]
        remove.update(range(first, last + 1))
    kept = [line for i, line in enumerate(lines) if i not in remove]
    end = next(i for i in range(start, len(kept)) if kept[i].startswith('};'))
    insert = []
    for label in ('private slots:', 'private:'):
        if moved[label]:
            insert += ['', label] + moved[label]
    kept[end:end] = insert
    return '\n'.join(kept)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('list')
    parser.add_argument('--src', required=True)
    parser.add_argument('--apply', action='store_true', help='write the changes (default: report only)')
    args = parser.parse_args()

    by_class = {}
    for header, class_name, name in spierstools.load_map(args.list, 3):
        by_class.setdefault((header, class_name), []).append(name)
    changes = []
    for (header, class_name), names in by_class.items():
        path = os.path.join(args.src, header)
        new_text = privatise(spierstools.read(path), class_name, names)
        changes.append((path, len(names)))
        if args.apply:
            spierstools.write(path, new_text)
    spierstools.report(changes, args.apply, 'members made private')


if __name__ == '__main__':
    main()
