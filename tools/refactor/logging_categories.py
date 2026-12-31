#!/usr/bin/env python3
"""
Put qDebug(), qInfo(), qWarning() and qCritical() calls into logging categories by source folder, and
include the categories' header. Report only unless --apply is given.

usage: logging_categories.py SRC MAP [--include HEADER] [--apply]

  SRC      the source folder, for example SPIERSedit/src
  MAP      lines "path-prefix category", most specific first (the first prefix that matches a file's
           path relative to SRC wins), for example:
               gui/views/previewwidget  lcPreview
               io/                      lcIo
               gui/                     lcGui
  HEADER   the include that declares the categories [app/logging.h]

qDebug() << x becomes qCDebug(lcIo) << x, qWarning("text") becomes qCWarning(lcIo, "text"). The
categories themselves (Q_DECLARE_LOGGING_CATEGORY in the header, Q_LOGGING_CATEGORY in its .cpp) must
exist already; see SPIERSedit/src/app/logging.h. The header is added among the project includes in
alphabetical order. A file no prefix matches is reported and left alone.

All SPIERS code is released under the GNU General Public License (see spierstools.py).
"""

import argparse
import os
import re

import spierstools

CALL = re.compile(r'\bq(Debug|Info|Warning|Critical)\(')


def convert(text, category, include, own_header):
    lines = text.split('\n')
    count = 0
    for index, line in enumerate(lines):
        if line.lstrip().startswith('//') or not CALL.search(line):
            continue

        def replace(match):
            rest = line[match.end():]
            return 'qC%s(%s%s' % (match.group(1), category, '' if rest.startswith(')') else ', ')

        lines[index], hits = CALL.subn(replace, line)
        count += hits
    text = '\n'.join(lines)
    directive = '#include "%s"' % include
    if count and directive not in text:
        includes = list(re.finditer(r'^#include "([^"]+)"\n', text, re.M))
        later = [match for match in includes if match.group(1) != own_header and match.group(1) > include]
        if later:
            text = text[:later[0].start()] + directive + '\n' + text[later[0].start():]
        elif includes:
            text = text[:includes[-1].end()] + directive + '\n' + text[includes[-1].end():]
        else:
            text = directive + '\n' + text
    return text, count


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('src')
    parser.add_argument('map')
    parser.add_argument('--include', default='app/logging.h')
    parser.add_argument('--apply', action='store_true', help='write the changes (default: report only)')
    args = parser.parse_args()
    prefixes = [(fields[0], fields[1]) for fields in spierstools.load_map(args.map, 2)]
    header_base = os.path.splitext(args.include)[0]
    changes = []
    for path in spierstools.source_files([args.src]):
        relative = os.path.relpath(path, args.src).replace('\\', '/')
        if os.path.splitext(relative)[0] == header_base:
            continue
        text = spierstools.read(path)
        if not CALL.search(text):
            continue
        category = next((name for prefix, name in prefixes if relative.startswith(prefix)), None)
        if category is None:
            print('no category for %s: left alone' % relative)
            continue
        new_text, count = convert(text, category, args.include, os.path.splitext(relative)[0] + '.h')
        if count:
            changes.append((path, count))
            if args.apply:
                spierstools.write(path, new_text)
    spierstools.report(changes, args.apply, 'log calls')


if __name__ == '__main__':
    main()
