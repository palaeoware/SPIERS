"""
Shared helpers for the SPIERS refactoring tools: reading and writing sources with their LF line ends,
finding source files, splitting C++ into code, comments and strings, and the build-and-fix loop that
the member renaming tools use.

All SPIERS code is released under the GNU General Public License. See LICENSE.md files in the
programme directory. All SPIERS code is Copyright 2008-2026 by Russell J. Garwood, Mark D. Sutton,
and Alan R.T. Spencer.

This program is free software; you can redistribute it and/or modify it under the terms of the GNU
General Public License as published by the Free Software Foundation; either version 3 of the License,
or (at your option) any later version. This program is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY.
"""

import collections
import os
import re
import subprocess
import sys

REPO_ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
SOURCE_EXTENSIONS = ('.cpp', '.h')
WINDOWS = os.name == 'nt'


def read(path):
    """The file's text exactly as stored (no line end conversion)."""
    with open(path, encoding='utf-8', newline='') as handle:
        return handle.read()


def write(path, text):
    """Write text without converting line ends (Python on Windows would write CRLF otherwise)."""
    with open(path, 'w', encoding='utf-8', newline='') as handle:
        handle.write(text)


def source_files(paths, extensions=SOURCE_EXTENSIONS):
    """Every file with one of the extensions under the given files and folders, sorted."""
    found = []
    for path in paths:
        if os.path.isdir(path):
            for root, _, names in os.walk(path):
                found += [os.path.join(root, name) for name in names if name.endswith(extensions)]
        elif path.endswith(extensions) and os.path.exists(path):
            found.append(path)
    return sorted(set(os.path.normpath(path) for path in found))


def load_map(path, columns):
    """Lines of whitespace-separated fields (blank lines and '#' comments skipped), at least `columns` each."""
    entries = []
    with open(path, encoding='utf-8') as handle:
        for number, line in enumerate(handle, 1):
            line = line.split('#', 1)[0].strip()
            if not line:
                continue
            fields = line.split()
            if len(fields) < columns:
                sys.exit('%s:%d: expected %d fields, found %d' % (path, number, columns, len(fields)))
            entries.append(fields)
    return entries


# A C++ comment, string literal or character literal. Raw strings are rare in SPIERS and not handled.
TOKEN = re.compile(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*\'''', re.S)


def split_cpp(text):
    """Yield (kind, piece) for the text in order; kind is 'code', 'comment' or 'string'."""
    position = 0
    for match in TOKEN.finditer(text):
        if match.start() > position:
            yield 'code', text[position:match.start()]
        token = match.group(0)
        yield ('comment' if token.startswith('/') else 'string'), token
        position = match.end()
    if position < len(text):
        yield 'code', text[position:]


def shown(path):
    """The path relative to the current folder when it is on the same drive, else as it is."""
    try:
        return os.path.relpath(path)
    except ValueError:
        return path


def report(changes, apply, what):
    """Print what changed (or would change) per file; return the total."""
    total = sum(count for _, count in changes)
    for path, count in changes:
        print('%s%s: %d %s' % ('' if apply else '[dry run] ', shown(path), count, what))
    print('%s%d %s in %d files' % ('' if apply else '[dry run] ', total, what, len(changes)))
    if not apply and total:
        print('Nothing was written. Run again with --apply to make these changes.')
    return total


# ---------------------------------------------------------------------------------------------------------------
# The build-and-fix loop
# ---------------------------------------------------------------------------------------------------------------

# MSVC:  D:\path\file.cpp(12,5): error C2039: 'oldName': is not a member of 'Class'
# Clang: /path/file.cpp:12:5: error: no member named 'oldName' in 'Class'
# GCC:   /path/file.cpp:12:5: error: 'class Class' has no member named 'oldName'
MSVC_ERROR = re.compile(r'^(?P<file>[A-Za-z]:[^(]+|[^(:]+)\((?P<line>\d+)(?:,(?P<col>\d+))?\)\s*:\s*error\s+(?P<code>C\d+)\s*:\s*(?P<text>.*)$')
GNU_ERROR = re.compile(r'^(?P<file>(?:[A-Za-z]:)?[^:]+):(?P<line>\d+):(?:(?P<col>\d+):)?\s*error:\s*(?P<text>.*)$')
BARE_USE = re.compile(r'undeclared|not declared|identifier not found|C3861|C2065|C2614|C2064')


def default_build_command(jobs):
    """Keep going past errors (-k), so one build lists every line to fix."""
    if WINDOWS:
        qtenv = os.path.join(REPO_ROOT, 'SPIERSedit', 'tests', 'scripts', 'qtenv.bat')
        return ['cmd', '/c', qtenv, 'spiersmake', str(jobs), '-k']
    return ['make', '-k', '-j%d' % jobs]


def build(build_dir, command):
    """Run the build; return its combined output."""
    environment = dict(os.environ)
    environment['CL'] = (environment.get('CL', '') + ' /diagnostics:column').strip()  # MSVC: columns in errors
    result = subprocess.run(command, cwd=build_dir, capture_output=True, text=True, errors='replace', env=environment)
    return result.returncode, result.stdout + result.stderr


def errors_naming(output, names):
    """Map (file, line) to {(name, bare, column)} for every compile error that quotes one of the names."""
    found = collections.defaultdict(set)
    other = []
    for line in output.splitlines():
        line = line.strip()
        match = MSVC_ERROR.match(line) or GNU_ERROR.match(line)
        if not match:
            continue
        text = match.group('text')
        if 'code' in match.groupdict() and match.group('code'):
            text = match.group('code') + ' ' + text
        quoted = [word for word in re.findall(r"'(\w+)'", text) if word in names]
        if not quoted:
            other.append(line)
            continue
        bare = bool(BARE_USE.search(text))
        column = int(match.group('col') or 0)
        found[(os.path.normpath(match.group('file')), int(match.group('line')))].add((quoted[0], bare, column))
    return found, other


def fix_line(line, fixes, new_name_for):
    """Rename each reported use in one line; right to left, so the earlier columns stay valid."""
    for name, bare, column in sorted(fixes, key=lambda fix: -fix[2]):
        if bare:
            pattern = r'(?<![\w>.:])' + name + r'\b(?!\s*::)'
        else:
            pattern = r'(?:(?<=->)|(?<=\.)|(?<=::))\s*' + name + r'\b'
        hits = list(re.finditer(pattern, line))
        if not hits:
            continue
        if column:
            hits = [min(hits, key=lambda hit: abs(hit.start() + 1 - column))]
        for hit in reversed(hits):
            line = line[:hit.start()] + hit.group(0).replace(name, new_name_for(name)) + line[hit.end():]
    return line


def build_and_fix(build_dir, command, new_name_for, names, rounds=15):
    """Build, rename every use the compiler reports, repeat until it reports none. Returns True if clean."""
    for round_number in range(rounds):
        code, output = build(build_dir, command)
        found, other = errors_naming(output, names)
        print('build %d: exit %d, %d lines to fix' % (round_number + 1, code, len(found)))
        if not found:
            for line in sorted(set(other))[:40]:
                print('   other error:', line[:240])
            return code == 0
        by_file = collections.defaultdict(list)
        for (path, line_number), fixes in found.items():
            by_file[path].append((line_number, fixes))
        for path, items in by_file.items():
            lines = read(path).split('\n')
            for line_number, fixes in items:
                original = lines[line_number - 1]
                lines[line_number - 1] = fix_line(original, fixes, new_name_for)
                if lines[line_number - 1] == original:
                    print('   could not fix %s:%d %s' % (path, line_number, original.strip()[:120]))
            write(path, '\n'.join(lines))
    print('stopped after %d builds' % rounds)
    return False


def class_bodies(text, class_name=None):
    """Yield (name, start, end) of each class or struct body in a header (end: the line '};')."""
    for match in re.finditer(r'^(?:class|struct)\s+(\w+)\b[^;]*?$', text, re.M):
        if class_name and match.group(1) != class_name:
            continue
        end = text.find('\n};', match.end())
        if end != -1:
            yield match.group(1), match.end(), end
