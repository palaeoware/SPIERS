#!/usr/bin/env python3
"""
Make a compile_commands.json for clang-tidy from a qmake-generated Makefile.

usage: make_compile_commands.py MAKEFILE [--output DIR]

  MAKEFILE  for example $SPIERS_BUILD_DIR/tests/editcore/Makefile.Release (Windows) or .../Makefile
  DIR       where to write compile_commands.json [the Makefile's folder]

Every existing .cpp file in the Makefile's SOURCES gets an entry with its DEFINES and INCPATH. On Windows
the entries use clang-cl with MSVC-style options (run clang-tidy after vcvars64.bat, as run_clang_tidy.sh
does, so the MSVC headers are found); elsewhere clang++ with the Makefile's CXXFLAGS. Paths with spaces in
DEFINES or INCPATH are not supported. On Linux and macOS `bear -- make` is an alternative.

All SPIERS code is released under the GNU General Public License (see ../spierstools.py).
"""

import argparse
import json
import os
import re
import shlex
import sys


def variables(text):
    """The Makefile's NAME = value assignments, continuation lines joined."""
    text = re.sub(r'\\\r?\n\s*', ' ', text)
    found = {}
    for match in re.finditer(r'^(\w+)\s*=\s*(.*)$', text, re.M):
        found.setdefault(match.group(1), match.group(2).strip())
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('makefile')
    parser.add_argument('--output')
    args = parser.parse_args()

    directory = os.path.dirname(os.path.abspath(args.makefile))
    with open(args.makefile, encoding='utf-8', errors='replace') as handle:
        values = variables(handle.read())
    defines = [define.replace('\\"', '"') for define in values.get('DEFINES', '').split()
               if define.startswith('-D') and 'QT_TESTCASE_BUILDDIR' not in define]
    includes = [include for include in values.get('INCPATH', '').split() if include.startswith('-I')]
    includes = ['-I' + os.path.normpath(os.path.join(directory, include[2:])) for include in includes]
    if os.name == 'nt':
        options = ['clang-cl.exe', '/std:c++17', '/EHsc', '/Zc:__cplusplus', '/permissive-', '-Wno-everything']
    else:
        options = ['clang++'] + [flag for flag in shlex.split(values.get('CXXFLAGS', '')) if flag.startswith(('-std', '-f', '-D'))]
        options.append('-Wno-everything')

    entries = []
    for source in values.get('SOURCES', '').split():
        path = os.path.normpath(os.path.join(directory, source))
        if path.endswith('.cpp') and os.path.exists(path):
            entries.append({'directory': directory, 'file': path, 'arguments': options + defines + includes + ['-c', path]})
    if not entries:
        sys.exit('no sources found in %s' % args.makefile)
    output = os.path.join(args.output or directory, 'compile_commands.json')
    with open(output, 'w', encoding='utf-8', newline='\n') as handle:
        json.dump(entries, handle, indent=1)
    print('%d files written to %s' % (len(entries), output))


if __name__ == '__main__':
    main()
