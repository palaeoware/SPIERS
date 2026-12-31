#!/usr/bin/env python3
"""
Rename member functions or data members of classes, letting the compiler find every use.

usage: rename_members.py methods MAP --src SRC --build-dir DIR [--build "COMMAND"] [--jobs N]
       rename_members.py fields  MAP --src SRC --build-dir DIR [--build "COMMAND"] [--jobs N]

  methods  MAP lines "Old new": the method is renamed in every class (or struct) of the headers under
           SRC that declares it, and in the definitions Class::Old( of every source file under SRC.
  fields   MAP lines "header Class Old new" (header relative to SRC): the data member's declaration is
           renamed in that class only.
  SRC      the source folder, for example SPIERSedit/src
  DIR      a configured build folder whose build compiles everything that uses the code (for SPIERSedit
           the test build, $SPIERS_BUILD_DIR/tests, which builds every source; it must have its Makefile)

Then the build runs with "keep going" (-k), every compile error that quotes an old name is fixed on its
line (a member use after '.', '->' or '::', or a bare use inside the class), and it builds again, until no
such error is left. Errors about other names are listed at the end.

The default build command is SPIERSedit/tests/scripts/qtenv.bat with jom (Windows) or make -k (elsewhere);
--build replaces it, for example --build "make -k -j8". This changes files at once (there is no dry run:
the build is the check); start from a clean working tree so `git diff` shows what it did, and
`git checkout .` undoes it. After a fields rename it lists lines where a parameter or local now has the
new name, which would hide the member; build with SPIERSedit/tests/scripts/build.sh --hiding-warnings too.

All SPIERS code is released under the GNU General Public License (see spierstools.py).
"""

import argparse
import collections
import os
import re
import shlex
import sys

import spierstools


def rename_method_declarations(src, renames):
    """Rename the declarations in class bodies and the Class::Old( definitions; return the classes per name."""
    classes_for = collections.defaultdict(set)
    files = spierstools.source_files([src])
    for path in files:
        if not path.endswith('.h'):
            continue
        text = spierstools.read(path)
        new_text = text
        for class_name, start, end in reversed(list(spierstools.class_bodies(text))):
            body = new_text[start:end]
            new_body = body
            for old, new in renames.items():
                if re.search(r'^[^/\n]*?[\s\*&]' + old + r'\s*\(', body, re.M):
                    classes_for[old].add(class_name)
                    new_body = re.sub(r'(?<![\w:.>])' + old + r'(\s*\()', new + r'\1', new_body)
            new_text = new_text[:start] + new_body + new_text[end:]
        if new_text != text:
            spierstools.write(path, new_text)
    for path in files:
        text = spierstools.read(path)
        new_text = text
        for old, new in renames.items():
            for class_name in classes_for[old]:
                new_text = re.sub(r'\b' + class_name + r'::' + old + r'(\s*\()', class_name + '::' + new + r'\1', new_text)
        if new_text != text:
            spierstools.write(path, new_text)
    missing = [old for old in renames if not classes_for[old]]
    if missing:
        print('declared in no class:', ' '.join(missing))
    return classes_for


def rename_field_declarations(src, entries):
    """Rename each data member's declaration in its class; return {old: new}."""
    renames = {}
    for header, class_name, old, new in entries:
        if renames.get(old, new) != new:
            sys.exit('%s is renamed to two different names; rename them in separate runs' % old)
        renames[old] = new
        path = os.path.join(src, header)
        text = spierstools.read(path)
        bodies = list(spierstools.class_bodies(text, class_name))
        if not bodies:
            sys.exit('no class %s in %s' % (class_name, header))
        _, start, end = bodies[0]
        body = text[start:end]
        declaration = re.compile(r'^(\s+(?!return\b)[^(\n/=]*?[\s\*&])' + old + r'(\s*(\[[^\]]*\])?\s*(=(?!=)[^;\n]*)?;)', re.M)
        body, count = declaration.subn(lambda match: match.group(1) + new + match.group(2), body)
        if count != 1:
            sys.exit('%s::%s: found %d declarations in %s, expected 1' % (class_name, old, count, header))
        spierstools.write(path, text[:start] + body + text[end:])
    return renames


def check_hiding(src, entries):
    """List lines in each class's own files where a parameter or local takes a member's new name."""
    for header, class_name, _, new in entries:
        base = os.path.splitext(os.path.join(src, header))[0]
        for path in (base + '.h', base + '.cpp'):
            if not os.path.exists(path):
                continue
            for number, line in enumerate(spierstools.read(path).split('\n'), 1):
                declares = re.search(r'\b[\w:<>]+\s*[&*]?\s*\b' + new + r'\b\s*[,)=;\[{]', line)
                used = re.search(r'(->|\.)\s*' + new + r'\b', line)
                member = re.match(r'\s+[\w:<>, ]+\s[\*&]?' + new + r'\s*(\[[^\]]*\])?\s*(=[^;]*)?;\s*(///.*)?$', line)
                if declares and not used and not member:
                    print('   check %s::%s at %s:%d: %s' % (class_name, new, spierstools.shown(path), number, line.strip()[:120]))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('kind', choices=['methods', 'fields'])
    parser.add_argument('map')
    parser.add_argument('--src', required=True, help='the source folder, for example SPIERSedit/src')
    parser.add_argument('--build-dir', required=True, help='a configured build folder (holding its Makefile)')
    parser.add_argument('--build', help='build command, run in the build folder (default: jom or make, keep going)')
    parser.add_argument('--jobs', type=int, default=os.cpu_count() or 4)
    args = parser.parse_args()

    if not os.path.exists(os.path.join(args.build_dir, 'Makefile')):
        sys.exit('no Makefile in %s: configure it first (SPIERSedit/tests/scripts/build.sh)' % args.build_dir)
    command = shlex.split(args.build) if args.build else spierstools.default_build_command(args.jobs)

    if args.kind == 'methods':
        renames = dict((fields[0], fields[1]) for fields in spierstools.load_map(args.map, 2))
        rename_method_declarations(args.src, renames)
        entries = []
    else:
        entries = spierstools.load_map(args.map, 4)
        renames = rename_field_declarations(args.src, entries)

    clean = spierstools.build_and_fix(args.build_dir, command, renames.get, set(renames))
    if entries:
        check_hiding(args.src, entries)
    print('build clean' if clean else 'build NOT clean: see the errors above')
    sys.exit(0 if clean else 1)


if __name__ == '__main__':
    main()
