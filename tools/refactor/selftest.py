#!/usr/bin/env python3
"""
Self-test of the refactoring tools on small samples: run it after changing a tool, or before trusting
one on a new program. Prints "all N checks passed" or the failures, and exits 1 on any failure.

usage: python tools/refactor/selftest.py

The build-and-fix loop of rename_members.py and the clang-tidy chain need a configured build; they are
checked by hand as described in README.md (Checking a tool).

All SPIERS code is released under the GNU General Public License (see spierstools.py).
"""

import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import c_casts  # noqa: E402
import logging_categories  # noqa: E402
import make_private  # noqa: E402
import remove_commented_code  # noqa: E402
import rename_identifiers  # noqa: E402
import spierstools  # noqa: E402

checks = 0
failures = []


def check(name, actual, expected):
    global checks
    checks += 1
    if actual != expected:
        failures.append('%s\n  expected: %r\n  actual:   %r' % (name, expected, actual))


# rename_identifiers: code renamed, members of other classes, strings and plain words in comments kept
pairs = [('LoadFile', 'loadFile', False)]
text, _ = rename_identifiers.rename_cpp('LoadFile(a); x.LoadFile(); s = "LoadFile"; // LoadFile() then LoadFile again\n', pairs, False)
check('rename: code, member, string, comment', text, 'loadFile(a); x.LoadFile(); s = "LoadFile"; // loadFile() then LoadFile again\n')
text, _ = rename_identifiers.rename_cpp('x.LoadFile(); p->LoadFile();', [('LoadFile', 'loadFile', True)], False)
check('rename: member flag', text, 'x.loadFile(); p->loadFile();')
text, _ = rename_identifiers.rename_cpp('invokeWindowSlot("LoadFile"); label("LoadFile");', pairs, True)
check('rename: slot strings', text, 'invokeWindowSlot("loadFile"); label("LoadFile");')
text, _ = rename_identifiers.rename_prose('Call `LoadFile` or LoadFile(); LoadFile is old.', pairs)
check('rename: Markdown', text, 'Call `loadFile` or loadFile(); LoadFile is old.')

# c_casts
for source, expected in [
        ('    int a = (int)b;', '    int a = static_cast<int>(b);'),
        ('    x = (double)(a + b) / 2;', '    x = static_cast<double>(a + b) / 2;'),
        ('    p = (uchar *)array.data();', '    p = reinterpret_cast<uchar *>(array.data());'),
        ('    v = (int)data[i].value;', '    v = static_cast<int>(data[i].value);'),
        ('    n = sizeof(int);', '    n = sizeof(int);'),
        ('    // (int)x in a comment', '    // (int)x in a comment')]:
    check('casts: ' + source.strip(), c_casts.convert(source)[0], expected)

# remove_commented_code: code goes, prose and Doxygen stay
source = '\n'.join(['int a;', '// int b = 0;', '// if (a)', '// {', '//     a++;', '// }', '// Load the slice first;',
                    '/// The count;', '/* old(); */', '/** Kept; **/', 'int c;'])
expected = '\n'.join(['int a;', '// Load the slice first;', '/// The count;', '/** Kept; **/', 'int c;'])
check('commented code', remove_commented_code.clean(source)[0], expected)

# logging_categories
source = '#include "io/a.h"\n#include "project/project.h"\n\nvoid f()\n{\n    qDebug() << 1;\n    qWarning("x");\n}\n'
expected = ('#include "io/a.h"\n#include "app/logging.h"\n#include "project/project.h"\n\nvoid f()\n{\n'
            '    qCDebug(lcIo) << 1;\n    qCWarning(lcIo, "x");\n}\n')
check('logging', logging_categories.convert(source, 'lcIo', 'app/logging.h', 'io/a.h')[0], expected)

# make_private: the member and its comment move to a new private section, a slot to private slots
source = '\n'.join(['class A', '{', 'public:', '    A();', '    /// Helper', '    void helper();',
                    '    int get() const', '    {', '        return value;', '    }', 'public slots:', '    void onClick();',
                    'private:', '    int value;', '};'])
expected = '\n'.join(['class A', '{', 'public:', '    A();', '    int get() const', '    {', '        return value;', '    }',
                      'public slots:', 'private:', '    int value;', '', 'private slots:', '    void onClick();', '',
                      'private:', '    /// Helper', '    void helper();', '};'])
check('make private', make_private.privatise(source, 'A', ['helper', 'onClick']), expected)

# compiler errors of the three compilers, and fixing a line
names = {'oldName'}
for line, bare in [(r"D:\src\a.cpp(12,5): error C2039: 'oldName': is not a member of 'Klass'", False),
                   (r"D:\src\a.cpp(12,5): error C3861: 'oldName': identifier not found", True),
                   ("/src/a.cpp:12:5: error: no member named 'oldName' in 'Klass'", False),
                   ("/src/a.cpp:12:5: error: use of undeclared identifier 'oldName'", True),
                   ("/src/a.cpp:12:5: error: 'class Klass' has no member named 'oldName'", False)]:
    found, _ = spierstools.errors_naming(line, names)
    check('error parse: ' + line[:50], [(fix[0], fix[1]) for fixes in found.values() for fix in fixes], [('oldName', bare)])
check('fix member use', spierstools.fix_line('    k.oldName(); oldName();', {('oldName', False, 0)}, lambda n: 'newName'),
      '    k.newName(); oldName();')
check('fix bare use', spierstools.fix_line('    k.oldName(); oldName();', {('oldName', True, 0)}, lambda n: 'newName'),
      '    k.oldName(); newName();')

# check_slot_names: a slot whose object is missing is a problem, one connected with connect() a note
with tempfile.TemporaryDirectory() as folder:
    os.makedirs(os.path.join(folder, 'src'))
    os.makedirs(os.path.join(folder, 'ui'))
    spierstools.write(os.path.join(folder, 'ui', 'w.ui'), '<widget class="QPushButton" name="okButton"/>\n')
    spierstools.write(os.path.join(folder, 'src', 'w.h'),
                      'class W\n{\n    void on_okButton_clicked();\n    void on_gone_clicked();\n    void on_made_clicked();\n};\n')
    spierstools.write(os.path.join(folder, 'src', 'w.cpp'), 'connect(b, &QPushButton::clicked, this, &W::on_made_clicked);\n')
    result = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'check_slot_names.py'),
                             os.path.join(folder, 'src'), os.path.join(folder, 'ui')], capture_output=True, text=True)
    check('slot check: exit code', result.returncode, 1)
    check('slot check: missing object', 'on_gone_clicked() names no object' in result.stdout, True)
    check('slot check: connect() note', 'note:' in result.stdout and 'on_made_clicked' in result.stdout, True)
    check('slot check: good slot', 'on_okButton' in result.stdout, False)

for failure in failures:
    print('FAIL', failure)
print('all %d checks passed' % checks if not failures else '%d of %d checks failed' % (len(failures), checks))
sys.exit(1 if failures else 0)
