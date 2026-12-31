#!/usr/bin/env python3
"""
Convert C-style casts of built-in types, such as (int)x or (uchar *)data.data(), to static_cast or
reinterpret_cast. Report only unless --apply is given.

usage: c_casts.py PATH... [--apply]

Casts to the integer, floating point and bool types (and pointers to them) are converted: a pointer
cast of something.data() becomes reinterpret_cast, any other static_cast. Comment lines and function
declarations are skipped, as are casts in a call or declaration such as sizeof(int). A cast to a class
type is not converted. Check each change in the diff: (int)a / b becomes static_cast<int>(a) / b, as it
was, but a reinterpret_cast may be needed where static_cast does not compile.

All SPIERS code is released under the GNU General Public License (see spierstools.py).
"""

import argparse
import re

import spierstools

TYPES = r'(?:unsigned char|unsigned short|unsigned int|uint64_t|qint64|quint8|quint16|qint16|quint32|size_t|uchar|char|double|float|short|long|uint|int|bool|QRgb)'
CAST = re.compile(r'\((' + TYPES + r')(\s*\*)?\)\s*')


def balanced(text, index):
    """text[index] is ( or [: the index after its partner."""
    pairs = {'(': ')', '[': ']'}
    stack = [pairs[text[index]]]
    position = index + 1
    while stack:
        if position >= len(text):
            raise ValueError('unbalanced')
        character = text[position]
        if character in pairs:
            stack.append(pairs[character])
        elif character == stack[-1]:
            stack.pop()
        position += 1
    return position


def postfix(text, position):
    """Extend an operand over calls, indexing and member access."""
    while True:
        if position < len(text) and text[position] in '([':
            position = balanced(text, position)
        elif text.startswith('.', position) or text.startswith('->', position):
            position += 1 if text[position] == '.' else 2
            match = re.match(r'[A-Za-z_]\w*', text[position:])
            if not match:
                raise ValueError('member')
            position += match.end()
        else:
            return position


def operand(text, index):
    """End of the unary operand starting at text[index]."""
    if text[index] == '(':
        return postfix(text, balanced(text, index))
    if text[index] in '*-&':
        position = index + 1
        while text[position] == ' ':
            position += 1
        return operand(text, position)
    match = re.match(r'[A-Za-z_]\w*(?:::[A-Za-z_]\w*)*|\d+(?:\.\d*)?', text[index:])
    if not match:
        raise ValueError(text[index:index + 40])
    return postfix(text, index + match.end())


def convert_line(line):
    code, separator, comment = line.partition('//')
    count = 0
    position = 0
    while True:
        match = CAST.search(code, position)
        if not match:
            break
        before = code[:match.start()].rstrip()
        if before and (before[-1].isalnum() or before[-1] in '_>'):
            position = match.end()  # a call or declaration: sizeof(int), foo(int), QList<int>(...)
            continue
        try:
            end = operand(code, match.end())
        except (ValueError, IndexError):
            position = match.end()  # an operand this tool cannot follow: leave it
            continue
        expression = code[match.end():end].strip()
        if expression.startswith('(') and balanced(expression, 0) == len(expression):
            expression = expression[1:-1].strip()
        expression = re.sub(r'^\*\s+', '*', expression)
        if match.group(2):
            kind = 'reinterpret_cast' if re.search(r'(\.|->)data\(\)$', expression) else 'static_cast'
            target = match.group(1) + ' *'
        else:
            kind = 'static_cast'
            target = match.group(1)
        code = code[:match.start()] + '%s<%s>(%s)' % (kind, target, expression) + code[end:]
        count += 1
    return code + separator + comment, count


def convert(text):
    lines = text.split('\n')
    total = 0
    for index, line in enumerate(lines):
        stripped = line.lstrip()
        if stripped.startswith(('//', '*', '/*')) or 'override' in line or re.match(r'\s*(void|int|bool)\s+\w+\(', line):
            continue
        lines[index], count = convert_line(line)
        total += count
    return '\n'.join(lines), total


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('paths', nargs='+')
    parser.add_argument('--apply', action='store_true', help='write the changes (default: report only)')
    args = parser.parse_args()
    changes = []
    for path in spierstools.source_files(args.paths):
        new_text, count = convert(spierstools.read(path))
        if count:
            changes.append((path, count))
            if args.apply:
                spierstools.write(path, new_text)
    spierstools.report(changes, args.apply, 'casts')


if __name__ == '__main__':
    main()
