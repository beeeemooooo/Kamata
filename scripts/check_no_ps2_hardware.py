"""The mechanical half of the K1 gate's "nothing from 'What Kamata does not contain' in the code" (docs/PLAN.md section 5, table "What Kamata does not contain").

Scans the code that ships (src/) with its comments and string literals removed, for the names of what Kamata does not port: the EE's registers and
recompiled-code runtime, guest memory, cycle counts and the machine's events, the vector units, DMA, VIF and GIF, the GS, the IOP, SIF and SPU, the Sony SDK's
`sce` functions and the float rules of Fukami. A word `address` in an identifier of `src/sim` and `src/core` is refused too (a ref is a ref). Integer literals in the range of the original's memory are not scanned: the floats' bit masks (0x7FFFFF, 0x800000) share the range, so that part is the review's. A name in a comment is allowed (the code cites the original's addresses and says what the original did); a name in
code is not. `src/` only: the test layer (tests/v1, tools/) reads the game's memory on purpose and is not shipped.

    py -I scripts/check_no_ps2_hardware.py <repository root>        exit 0 when clean, 1 with the hits, 2 usage
    py -I scripts/check_no_ps2_hardware.py --selftest               plants each term and a clean file in a scratch tree: the check must reject and accept
"""
import os
import re
import sys
import tempfile

# Matched case-insensitively against identifiers and words of the code. Each group is a row of the table.
TERMS = {
    'EE execution': ['r5900', 'ps2runtime', 'registerfunction', 'eecontext', 'cop0', 'cop1', 'cop2'],
    'EE float rules': ['ps2float', 'eefloat', 'fpclamp', 'flushdenormal', 'kfmax'],
    'guest memory': ['rdram', 'guestmem', 'guestmemory', 'guestaddr', 'guestaddress', 'scratchpad', 'readguest', 'writeguest'],
    'cycles and events': ['cyclecount', 'guestcycle', 'guesttime', 'vblank', 'vsync', 'fieldevent'],
    'vector units': ['vu0', 'vu1', 'vumem', 'vuprogram', 'vumicro'],
    'DMA, VIF, GIF': ['dmac', 'dmatag', 'dmachain', 'vif', 'vifcode', 'giftag', 'gifpacket', 'displaylist'],
    'GS': ['gsregs', 'gsmem', 'gsmemory', 'gsprim', 'gsblend'],
    'IOP, SIF, SPU': ['iopmem', 'sifrpc', 'sifcmd', 'spu2', 'spuregs', 'spureg'],
}
SDK = re.compile(r'\bsce[A-Z]\w*')
# `src/sim` and `src/core` hold no word that says address: a ref is a ref (the loaders, which know addresses, are the test layer's).
ADDRESS_WORD = re.compile(r'(?i)address')
STRICT_DIRS = ('src/sim/', 'src/core/')
# Names an operating-system API gives its own members, exact and case-sensitive, that contain a term above by accident, per file: `qpcVBlank` is the
# compositor's own field of DWM_TIMING_INFO (dwmapi.h, Windows SDK), read by the swap chain's display-time query, nothing of the PS2's vertical blank.
# Exempt only in the file that reads that struct; the same token anywhere else is a hit.
OS_API_NAMES = {'src/rhi/d3d12/d3d12_swapchain.cpp': frozenset(['qpcVBlank'])}
WORD = re.compile(r'[A-Za-z_][A-Za-z0-9_]*')
CODE_SUFFIXES = ('.h', '.hpp', '.cpp', '.cc', '.inl')


def strip(text):
    """The text with comments and string and character literals blanked (newlines kept, so line numbers stay)."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        two = text[i:i + 2]
        if two == '//':
            while i < n and text[i] != '\n':
                i += 1
        elif two == '/*':
            i += 2
            while i < n and text[i:i + 2] != '*/':
                out.append('\n' if text[i] == '\n' else ' ')
                i += 1
            i += 2
        elif c in '"\'':
            quote = c
            out.append(' ')
            i += 1
            while i < n and text[i] != quote:
                if text[i] == '\\':
                    i += 1
                out.append('\n' if i < n and text[i] == '\n' else ' ')
                i += 1
            i += 1
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def hits(path, text, strict=False):
    found = []
    code = strip(text)
    lowered = {t: group for group, terms in TERMS.items() for t in terms}
    exempt = OS_API_NAMES.get(path, frozenset())
    for number, line in enumerate(code.split('\n'), 1):
        for m in SDK.finditer(line):
            found.append((number, m.group(0), 'Sony SDK'))
        for word in WORD.findall(line):
            if word in exempt:
                continue
            low = word.lower()
            if strict and ADDRESS_WORD.search(word):
                found.append((number, word, 'the word address'))
            for term, group in lowered.items():
                if low.startswith(term) or (len(term) > 4 and term in low):
                    found.append((number, word, group))
                    break
    return found


def scan(root):
    src = os.path.join(root, 'src')
    problems = []
    checked = 0
    for base, _dirs, files in os.walk(src):
        for name in files:
            if not name.endswith(CODE_SUFFIXES):
                continue
            path = os.path.join(base, name)
            checked += 1
            rel = os.path.relpath(path, root).replace(os.sep, '/')
            with open(path, encoding='utf8', errors='replace') as f:
                for number, word, group in hits(rel, f.read(), rel.startswith(STRICT_DIRS)):
                    problems.append('%s:%d: %s (%s)' % (rel, number, word, group))
    return checked, problems


def selftest():
    with tempfile.TemporaryDirectory() as scratch:
        os.makedirs(os.path.join(scratch, 'src'))
        path = os.path.join(scratch, 'src', 'x.cpp')
        os.makedirs(os.path.join(scratch, 'src', 'sim'))
        strict_path = os.path.join(scratch, 'src', 'sim', 'y.cpp')
        for sample in ['int startAddress;', 'auto readAddress = 1;']:
            with open(strict_path, 'w') as f:
                f.write(sample + '\n')
            if scan(scratch)[1] == []:
                print('the check accepted: ' + sample)
                return 1
        for ok in ['int mask = 0x7FFFFF;', 'float one = 0x3F800000;', '// an address in a comment\nint x;\n']:
            with open(strict_path, 'w') as f:
                f.write(ok)
            if scan(scratch)[1] != []:
                print('the check rejected a clean file: ' + ok)
                return 1
        os.remove(strict_path)
        samples = ['int R5900Context;', 'int guestMemory;', 'void f() { sceVu0Normalize(); }', 'int vu0Program;', 'int dmaChain;', 'int vblankCount;',
                   'int spu2Regs;', 'int ps2Float;', 'int scratchpadBase;', 'auto t = info.qpcVBlank;']
        for sample in samples:
            with open(path, 'w') as f:
                f.write(sample + '\n')
            if scan(scratch)[1] == []:
                print('the check accepted: ' + sample)
                return 1
        for ok in ['// sceVu0Normalize and the R5900 in a comment\nint x;\n', 'const char* s = "vu0 in a string";\n', '/* guestMemory\n rdram */ int y;\n', 'struct Scratch { int work; };\n']:
            with open(path, 'w') as f:
                f.write(ok)
            if scan(scratch)[1] != []:
                print('the check rejected a clean file: ' + ok)
                return 1
        # the OS member name is exempt only in the file that reads DWM_TIMING_INFO: near variants stay hits there
        exempt_dir = os.path.join(scratch, 'src', 'rhi', 'd3d12')
        os.makedirs(exempt_dir)
        exempt_path = os.path.join(exempt_dir, 'd3d12_swapchain.cpp')
        with open(exempt_path, 'w') as f:
            f.write('auto t = info.qpcVBlank;\n')
        if scan(scratch)[1] != []:
            print('the check rejected qpcVBlank in the file that reads DWM_TIMING_INFO')
            return 1
        for near in ['int qpcVBlankX;', 'int qpcvblank;', 'int VBlankNs;', 'int vblankNs;']:
            with open(exempt_path, 'w') as f:
                f.write(near + '\n')
            if scan(scratch)[1] == []:
                print('the check accepted in the exempt file: ' + near)
                return 1
    print('no-PS2-hardware check self-test OK')
    return 0


def main(argv):
    if len(argv) == 2 and argv[1] == '--selftest':
        return selftest()
    if len(argv) != 2:
        print(__doc__)
        return 2
    checked, problems = scan(os.path.abspath(argv[1]))
    if checked == 0:
        print('no source files under %s/src: the check would pass over nothing' % argv[1])
        return 2
    for p in problems:
        print(p)
    print('%d files checked, %d hits' % (checked, len(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
