"""The data of the simulation depends on no stage (docs/ARCHITECTURE.md, the register's row on `GameConstants`; K2, workstream C).

`SimData` and `GameConstants` are what the loader makes and the stages only read. A stage is a template over the records and its callees (`*_stage.h`); a
header of the data that includes one, directly or through another header, makes the data depend on the stages, so that a change of a stage's signature
rebuilds the loader and the loader cannot be written without them. This check follows the `#include "..."` lines of the headers named below and fails
when a header whose name ends in `_stage.h` is reachable.

    py -I scripts/check_data_closure.py <repository root>     exit 0 when clean, 1 with the chains found, 2 usage
    py -I scripts/check_data_closure.py --selftest            plants a stage behind two headers in a scratch tree: the check must reject it, and accept a clean tree
"""
import os
import re
import sys
import tempfile

ROOTS = ('sim/sim_data.h', 'sim/game_constants.h', 'sim/world.h')
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)


def stage_chains(src, roots):
    """The chains `root -> ... -> x_stage.h` found by following the quoted includes under `src`. A root that does not exist is a chain of its own (a renamed
    root must not make the check pass)."""
    found = []
    seen = set()
    stack = [(root, (root,)) for root in roots]
    while stack:
        header, chain = stack.pop()
        if header in seen:
            continue
        seen.add(header)
        if header.endswith('_stage.h'):
            found.append(chain)
            continue
        path = os.path.join(src, header)
        if not os.path.exists(path):
            if header in roots:
                found.append(chain + ('(missing)',))
            continue
        with open(path, encoding='utf-8', errors='replace') as handle:
            for included in INCLUDE.findall(handle.read()):
                stack.append((included, chain + (included,)))
    return found


def check(root):
    chains = stage_chains(os.path.join(root, 'src'), ROOTS)
    for chain in chains:
        print('data depends on a stage: ' + ' -> '.join(chain))
    return 1 if chains else 0


def selftest():
    with tempfile.TemporaryDirectory() as scratch:
        sim = os.path.join(scratch, 'src', 'sim')
        os.makedirs(sim)
        files = {
            'sim_data.h': '#include "sim/game_constants.h"\n',
            'game_constants.h': '#include "sim/middle.h"\n',
            'world.h': '',
            'middle.h': '#include "sim/leaf_stage.h"\n',
            'leaf_stage.h': '',
        }
        for name, text in files.items():
            with open(os.path.join(sim, name), 'w', encoding='utf-8') as handle:
                handle.write(text)
        if check(scratch) != 1:
            print('selftest: a stage behind two headers was not found')
            return 1
        with open(os.path.join(sim, 'middle.h'), 'w', encoding='utf-8') as handle:
            handle.write('')
        if check(scratch) != 0:
            print('selftest: a clean tree was refused')
            return 1
        os.remove(os.path.join(sim, 'world.h'))
        if check(scratch) != 1:
            print('selftest: a missing root was accepted')
            return 1
    print('selftest: ok')
    return 0


def main(argv):
    if len(argv) == 2 and argv[1] == '--selftest':
        return selftest()
    if len(argv) != 2:
        print(__doc__)
        return 2
    return check(argv[1])


if __name__ == '__main__':
    sys.exit(main(sys.argv))
