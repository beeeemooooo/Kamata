"""No function of the code that ships is long (Tier 0: small readable units; K3a N5, the Opus phase review of K3b).

A function body, from the line its header starts on to its closing brace, may be at most LIMIT lines long. A function over the limit must be named in the
allow-list `scripts/function_length_allowlist.tsv` (path, function, its length now, the reason), where it can only shrink: a function that grows past its
entry fails, and so does an entry that is no longer needed (the function is gone, or is now under the limit), so that the list is the debt and it empties.
The scan covers `src/` and `tools/` (not `tools/study`, which are research scripts), test code that lives under them included (`src/rhi/internal_tests`, `swapchain_test.cpp`,
the caps smoke checks); the top-level `tests/` directory is not scanned. A lambda counts as a function of its own
(named `<lambda>`) when it is a definition at namespace or class scope.

The scanner is a small brace tracker over text with the comments, strings and preprocessor lines blanked; it is not a C++ parser. It finds a body as the `{` after a header that has
a parenthesis, at namespace or class scope; a brace after `name{...}` of a constructor's initialiser list is skipped, and a function's body counts everything inside it, lambdas too.

    py -I scripts/check_function_length.py <repository root>     exit 0 when clean, 1 with the findings, 2 usage
    py -I scripts/check_function_length.py --selftest            plants a long function, a grown one, a stale entry and an allowed one in a scratch tree
"""
import os
import re
import sys
import tempfile

LIMIT = 100   # lines. The longest function a reader can hold in one screen of thought is far shorter; 100 is where the reviewers' findings begin (Executor::record, 107, the phase review's S1),
              # and every function over it today is in the allow-list, to be split at the K8 gate.
ALLOWLIST = 'scripts/function_length_allowlist.tsv'
SCANNED = ('src', 'tools')
EXTENSIONS = ('.cpp', '.h', '.hpp', '.inl', '.mm')


def blank(text):
    """The text with comments, string and character literals and preprocessor lines turned into spaces (newlines kept, so line numbers hold)."""
    out = []
    i, n = 0, len(text)
    line_start = True
    while i < n:
        c = text[i]
        if line_start and c in ' \t':
            j = i
            while j < n and text[j] in ' \t':
                j += 1
            if j < n and text[j] == '#':   # a preprocessor line, with its continuations
                while j < n and text[j] != '\n':
                    if text[j] == '\\' and j + 1 < n and text[j + 1] == '\n':
                        out.append('  ')
                        j += 2
                        continue
                    out.append(' ')
                    j += 1
                i = j
                continue
        if line_start and c == '#':
            j = i
            while j < n and text[j] != '\n':
                if text[j] == '\\' and j + 1 < n and text[j + 1] == '\n':
                    out.append('  ')
                    j += 2
                    continue
                out.append(' ')
                j += 1
            i = j
            continue
        if c == '\n':
            out.append(c)
            line_start = True
            i += 1
            continue
        line_start = False
        if text.startswith('//', i):
            while i < n and text[i] != '\n':
                out.append(' ')
                i += 1
            continue
        if text.startswith('/*', i):
            end = text.find('*/', i + 2)
            end = n if end < 0 else end + 2
            out.extend(' ' if ch != '\n' else '\n' for ch in text[i:end])
            i = end
            continue
        if text.startswith('R"', i):   # a raw string: R"delim( ... )delim"
            m = re.compile(r'R"([^()\\ ]{0,16})\(').match(text, i)
            if m:
                close = ')' + m.group(1) + '"'
                end = text.find(close, m.end())
                end = n if end < 0 else end + len(close)
                out.extend(' ' if ch != '\n' else '\n' for ch in text[i:end])
                i = end
                continue
        if c in '"\'':
            if c == "'" and i > 0 and text[i - 1].isalnum():   # a digit separator (1'000), not a character literal
                out.append(' ')
                i += 1
                continue
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            out.extend(' ' for _ in text[i:j + 1])
            i = j + 1
            continue
        out.append(c)
        i += 1
    return ''.join(out)


def matching(text, at):
    """The index of the `}` that closes the `{` at `at` (or the end of the text)."""
    depth = 0
    for i in range(at, len(text)):
        if text[i] == '{':
            depth += 1
        elif text[i] == '}':
            depth -= 1
            if depth == 0:
                return i
    return len(text) - 1


TYPE_HEAD = re.compile(r'\b(class|struct|union|enum|namespace)\b|\bextern\b')
LAMBDA_HEAD = re.compile(r'\]\s*(\([^()]*(\([^()]*\)[^()]*)*\))?\s*(mutable\s*)?(noexcept\s*)?(->[^{;]*)?$')
NAME = re.compile(r'((?:[A-Za-z_~][A-Za-z0-9_]*\s*(?:<[^<>()]*>)?\s*::\s*)*(?:operator\s*[^\s(]+|~?[A-Za-z_][A-Za-z0-9_]*))\s*\(')


def function_name(header):
    """The qualified name before the header's first top-level parenthesis, or `<lambda>`."""
    if LAMBDA_HEAD.search(header) and not re.search(r'[A-Za-z0-9_]\s*\([^{}]*\)\s*(const|noexcept|override|final|&&|&|->|\s)*$', header.split('=')[-1]):
        return '<lambda>'
    names = [m.group(1) for m in NAME.finditer(header)]
    keywords = {'if', 'for', 'while', 'switch', 'catch', 'return', 'sizeof', 'decltype', 'alignas', 'static_assert', 'noexcept', 'requires'}
    for name in names:
        if re.sub(r'\s+', '', name) not in keywords:
            return re.sub(r'\s+', '', name)
    return '<function>'


def functions(text):
    """(name, first line, last line) of every function definition in the file's text, for the scope rules in the module's docstring."""
    clean = blank(text)
    found = []
    i, n = 0, len(clean)
    header_start = 0   # where the text since the last `;`, `{` or `}` at this scope begins
    scopes = []   # one entry per open brace of a namespace or a type: nothing is a function body inside a body
    while i < n:
        c = clean[i]
        if c == ';' or c == '}':
            if c == '}' and scopes:
                scopes.pop()
            header_start = i + 1
        elif c == '{':
            header = clean[header_start:i]
            stripped = header.strip()
            if TYPE_HEAD.search(header) and '(' not in re.sub(r'\balignas\s*\([^)]*\)', '', header):
                scopes.append('type')
                header_start = i + 1
            elif stripped.endswith('='):   # an initialiser: `T x = {...}`
                i = matching(clean, i)
                continue
            elif '(' in stripped or LAMBDA_HEAD.search(stripped):
                close = matching(clean, i)
                after = clean[close + 1:close + 40].lstrip()
                if after[:1] in (',', '{') and '(' in stripped and re.search(r'[A-Za-z0-9_>]\s*$', stripped):   # `member{...}` of an initialiser list
                    i = close + 1
                    continue
                first = clean.count('\n', 0, header_start + (len(header) - len(header.lstrip()))) + 1
                found.append((function_name(stripped), first, clean.count('\n', 0, close) + 1))
                i = close
                header_start = close + 1
                continue
            else:   # `T x{...}`, an array's braces and the like
                i = matching(clean, i)
                continue
        i += 1
    return found


def read_allowlist(root):
    """{(path, function): (length, reason)} from the allow-list; a malformed line is an error line in `problems`."""
    entries, problems = {}, []
    path = os.path.join(root, ALLOWLIST)
    if not os.path.exists(path):
        return entries, problems
    with open(path, encoding='utf-8') as handle:
        for number, line in enumerate(handle, 1):
            if not line.strip() or line.startswith('#'):
                continue
            parts = line.rstrip('\r\n').split('\t')
            if len(parts) != 4 or not parts[2].isdigit() or not parts[3].strip():
                problems.append('%s:%d: a line is `path<TAB>function<TAB>length<TAB>reason` (a debt row or K8-gate-split)' % (ALLOWLIST, number))
                continue
            entries[(parts[0], parts[1])] = (int(parts[2]), parts[3])
    return entries, problems


def measured(root, limit):
    """{(path, function): longest length} of the functions over `limit`, over the scanned directories."""
    over = {}
    for top in SCANNED:
        for folder, dirs, files in os.walk(os.path.join(root, top)):
            dirs[:] = [d for d in dirs if d != 'study']
            for name in files:
                if not name.endswith(EXTENSIONS):
                    continue
                full = os.path.join(folder, name)
                rel = os.path.relpath(full, root).replace(os.sep, '/')
                with open(full, encoding='utf-8', errors='replace') as handle:
                    text = handle.read()
                for function, first, last in functions(text):
                    length = last - first + 1
                    if length > limit:
                        key = (rel, function)
                        over[key] = max(over.get(key, 0), length)
    return over


def check(root, limit=LIMIT, quiet=False):
    allowed, problems = read_allowlist(root)
    over = measured(root, limit)
    for (path, function), length in sorted(over.items()):
        if (path, function) not in allowed:
            problems.append('%s: %s is %d lines, over the limit of %d: split it (or, until its split, name it in %s with the debt row that ends it)' % (path, function, length, limit, ALLOWLIST))
        elif length > allowed[(path, function)][0]:
            problems.append('%s: %s grew to %d lines, over its allowed %d: it may only shrink' % (path, function, length, allowed[(path, function)][0]))
    for (path, function), (length, _) in sorted(allowed.items()):
        if (path, function) not in over:
            problems.append('%s: the entry for %s (%s) is no longer needed: the function is gone or is under %d lines; remove the entry' % (ALLOWLIST, function, path, limit))
        elif over[(path, function)] < length:
            problems.append('%s: %s in %s is now %d lines, under its entry of %d: lower the entry' % (ALLOWLIST, function, path, over[(path, function)], length))
    if problems:
        print('Function length violations:\n  ' + '\n  '.join(problems))
        return 1
    if not quiet:
        print('Function length OK (%d functions over %d lines, all in the allow-list)' % (len(over), limit))
    return 0


def write_allowlist(root, limit=LIMIT):
    """Prints the allow-list lines for the current long functions (to start or to refresh the file: `--print`)."""
    for (path, function), length in sorted(measured(root, limit).items()):
        print('%s\t%s\t%d\tK8-gate-split' % (path, function, length))
    return 0


def selftest():
    body = '\n'.join('  x += %d;' % k for k in range(12))
    source = ('namespace n {\n'
              'struct S { int a; S() : a{1}, b(2) {} int b; };\n'
              'int ok(int x) {\n  return x;\n}\n'
              'int longOne(int x) {\n%s\n  return x;\n}\n'
              'int S::grown(int x) const {\n%s\n  return x;\n}\n'
              'int withLambda(int x) {\n  auto f = [&](int y) {\n%s\n    return y;\n  };\n  return f(x);\n}\n'
              '// int commented() {\n%s\n}\n'
              'const char* text = "{ not a body\\n";\n'
              '}  // namespace n\n') % (body, body, body, body)
    with tempfile.TemporaryDirectory() as scratch:
        os.makedirs(os.path.join(scratch, 'src'))
        os.makedirs(os.path.join(scratch, 'scripts'))
        with open(os.path.join(scratch, 'src', 'a.cpp'), 'w', encoding='utf-8') as handle:
            handle.write(source)
        found = {name: last - first + 1 for name, first, last in functions(source)}
        expected = ('S', 'ok', 'longOne', 'S::grown', 'withLambda')   # (S: the constructor with its initialiser list; no commented-out or string-held function)
        if sorted(found) != sorted(expected):
            print('selftest: the scanner found %s' % sorted(found))
            return 1
        if found.get('longOne') != 15 or found.get('ok') != 3 or 'commented' in found or any(name.startswith('<') for name in found):
            print('selftest: wrong lengths or names: %s' % found)
            return 1
        if check(scratch, 14, quiet=True) != 1:   # three functions over 14, none allowed
            print('selftest: a long function was accepted')
            return 1
        allow = os.path.join(scratch, ALLOWLIST)
        with open(allow, 'w', encoding='utf-8') as handle:
            handle.write('src/a.cpp\tlongOne\t15\tK8-gate-split\nsrc/a.cpp\tS::grown\t15\tK8-gate-split\nsrc/a.cpp\twithLambda\t18\tK8-gate-split\n')
        if check(scratch, 14, quiet=True) != 0:
            print('selftest: allowed functions were refused')
            return 1
        with open(allow, 'w', encoding='utf-8') as handle:
            handle.write('src/a.cpp\tlongOne\t14\tK8-gate-split\nsrc/a.cpp\tS::grown\t15\tK8-gate-split\nsrc/a.cpp\twithLambda\t18\tK8-gate-split\n')
        if check(scratch, 14, quiet=True) != 1:
            print('selftest: a function that grew past its entry was accepted')
            return 1
        with open(allow, 'w', encoding='utf-8') as handle:
            handle.write('src/a.cpp\tlongOne\t15\tK8-gate-split\nsrc/a.cpp\tS::grown\t15\tK8-gate-split\nsrc/a.cpp\twithLambda\t18\tK8-gate-split\nsrc/a.cpp\tgone\t30\tK8-gate-split\n')
        if check(scratch, 14, quiet=True) != 1:
            print('selftest: a stale entry was accepted')
            return 1
        if check(scratch, 40, quiet=True) != 1:   # with a higher limit every entry is stale
            print('selftest: entries under the limit were accepted')
            return 1
    print('selftest: ok')
    return 0


def main(argv):
    if len(argv) == 2 and argv[1] == '--selftest':
        return selftest()
    if len(argv) == 3 and argv[2] == '--print':
        return write_allowlist(argv[1])
    if len(argv) != 2:
        print(__doc__)
        return 2
    return check(argv[1])


if __name__ == '__main__':
    sys.exit(main(argv=sys.argv))
