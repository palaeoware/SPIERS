#!/usr/bin/env python3
"""
Check that every automatic slot, on_<object>_<signal>(), names an object in one of the program's forms.

usage: check_slot_names.py SRC UI

  SRC   the source folder whose headers declare the slots, for example SPIERSedit/src
  UI    the folder of the program's Qt Designer forms, for example SPIERSedit/ui

QMetaObject::connectSlotsByName() connects on_<object>_<signal>() to the child object of that name; if
the object is renamed or removed, the slot silently stops being called (no compile error, no warning
unless the program prints Qt's "No matching signal" message at start). This lists every such slot whose
object is in no form, and every object named twice in one form. Exit code 1 if anything is listed.

A slot connected explicitly (connect(..., &Class::on_x_clicked)) is shown as a note, not a problem:
it works, but its name suggests an automatic connection; a plain name (bgColourClicked()) is clearer.
An object made in code (setObjectName()) and connected by name is listed as a problem: give the slot a
plain name and connect it with connect() instead, which the compiler checks.

All SPIERS code is released under the GNU General Public License (see spierstools.py).
"""

import argparse
import collections
import glob
import os
import re
import sys

import spierstools

SLOT = re.compile(r'^\s*(?:virtual\s+)?void\s+on_(\w+?)_([a-z]\w*)\s*\(', re.M)
NAME = re.compile(r'<(?:widget|action|layout|spacer|actiongroup)\b[^>]*\bname="(\w+)"')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('src')
    parser.add_argument('ui')
    args = parser.parse_args()

    objects = set()
    problems = 0
    for form in sorted(glob.glob(os.path.join(args.ui, '*.ui'))):
        names = NAME.findall(spierstools.read(form))
        for name, count in collections.Counter(names).items():
            if count > 1:
                print('%s: object %s is named %d times' % (spierstools.shown(form), name, count))
                problems += 1
        objects.update(names)

    explicit = set(re.findall(r'&\w+::on_(\w+)', ''.join(spierstools.read(path) for path in spierstools.source_files([args.src]))))
    slots = 0
    for header in spierstools.source_files([args.src], ('.h',)):
        for match in SLOT.finditer(spierstools.read(header)):
            slots += 1
            # the object name may itself contain underscores: try every split point
            full = match.group(1) + '_' + match.group(2)
            candidates = [full[:i] for i, character in enumerate(full) if character == '_']
            if not any(candidate in objects for candidate in candidates):
                if full in explicit:
                    print('note: %s: on_%s() is connected with connect(), not by name' % (spierstools.shown(header), full))
                    continue
                print('%s: on_%s() names no object in the forms' % (spierstools.shown(header), full))
                problems += 1
    print('%d automatic slots checked, %d form objects, %d problems' % (slots, len(objects), problems))
    sys.exit(1 if problems else 0)


if __name__ == '__main__':
    main()
