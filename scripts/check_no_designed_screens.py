"""No designed screen remains (docs/status/k8/gate-gaps.md; fast boot C2, docs/status/k8/fast-boot.md).

The race picker, the results screen and the pause menu of K5-B were stand-ins for the game's own menus (the owner chose to delete them, not to keep them beside the real ones). This check fails when
a name of what C2 deleted comes back in the code: a file or include path or a class or function name, whole tokens only, in `src`, `tests`, `tools`, `cmake` and `scripts`. It reads the text of the
files and nothing else. The names that are common words on their own (`menu_input`, `menu_layout`, `MenuFrame`, `RaceResults`, `race_choice`, ...) are listed with their path or namespace, so that a
different thing of the same name is not refused.

A line with `designed-screens-ok` is skipped (the layering selftest plants a deleted adapter's name on purpose).

What is not listed is deliberately live: `ReplayFlowScreen` (the game's Replay, played through the menus' REPLAY choice), `host/race_modes` (the menus' race start and `--race --mode`), `replay_offer` (the
game's screen), `kPauseMenuUp` (the simulation's pause word).

    py -I scripts/check_no_designed_screens.py <repository root>     exit 0 when clean, 1 with the hits found, 2 usage
    py -I scripts/check_no_designed_screens.py --selftest            plants every name in every scanned folder: the check must reject each, and accept a clean tree
"""
import os
import re
import sys
import tempfile

DIRS = (('src', '.cpp'), ('tests', '.cmake'), ('tools', '.cpp'), ('cmake', '.cmake'), ('scripts', '.py'))
EXTENSIONS = ('.cpp', '.h', '.hlsl', '.cmake', '.txt', '.py', '.cmd')
NAMES = (
    # the screens of ui/menu, their library and their input
    'PauseMenu', 'PickerScreen', 'ResultsScreen', 'PickerFlowScreen', 'ResultsFlowScreen',
    'ui::PauseAnswer', 'ui::PickerChoice', 'ui::PickerLimits', 'ui::PickerMode', 'ui::PickerResult', 'ui::MenuInput',
    'ui/menu/pause_menu', 'ui/menu/picker_screen', 'ui/menu/results_screen', 'ui/menu/menu_input', 'kamata_ui_menu',
    # the host's adapters and flow screens that fed them
    'host/menu_flow_screens', 'host/race_choice', 'host/results_adapter', 'view/results_facts',
    'host::RaceResults', 'host::ResultsSource', 'host::pickerLimits', 'host::defaultPickerChoice', 'host::raceStartOfChoice', 'host::resultsFactsOf', 'host::menuInputOf',
    'view::ResultsFacts', 'view::ResultsEnd',
    # the designed menus' picture and layout
    'view/menu_frame', 'render/hud/menu_layout', 'view::MenuFrame', 'view::MenuBackdrop', 'render::hud::layoutMenu', 'render::hud::menuFontOf',
    # the flow's picker mode and slot
    'Mode::Picker', 'Screens::picker',
)
PATTERN = re.compile(r'(?<![A-Za-z0-9_])(' + '|'.join(re.escape(n) for n in NAMES) + r')(?![A-Za-z0-9_])')
SKIP_LINE = 'designed-screens-ok'
# This file names every deleted thing.
EXEMPT = (os.path.join('scripts', 'check_no_designed_screens.py'),)


def hits(root):
    found = []
    for top, _ in DIRS:
        for folder, _, files in os.walk(os.path.join(root, top)):
            for name in files:
                if not name.endswith(EXTENSIONS):
                    continue
                path = os.path.join(folder, name)
                relative = os.path.relpath(path, root)
                if relative in EXEMPT:
                    continue
                with open(path, encoding='utf-8', errors='replace') as handle:
                    for number, line in enumerate(handle, 1):
                        if SKIP_LINE in line:
                            continue
                        match = PATTERN.search(line)
                        if match:
                            found.append('%s:%d: %s' % (relative.replace(os.sep, '/'), number, match.group(1)))
    return found


def check(root):
    found = hits(root)
    for hit in found:
        print('a deleted designed screen is back: ' + hit)
    return 1 if found else 0


def selftest():
    with tempfile.TemporaryDirectory() as scratch:
        paths = []
        for top, extension in DIRS:
            folder = os.path.join(scratch, top, 'sub')
            os.makedirs(folder)
            paths.append(os.path.join(folder, 'planted' + extension))

        def plant(text):
            for path in paths:
                with open(path, 'w', encoding='utf-8') as handle:
                    handle.write(text)

        plant('#include "host/menu_flow_screen.h"\nconst char* x = "ReplayFlowScreen race_modes replay_offer kPauseMenuUp menu_input menu_layout MenuFrame RaceResults race_choice kamata_ui_menus";\n')
        if check(scratch) != 0:
            print('selftest: a clean tree (the live names and the bare common words) was refused')
            return 1
        plant('int x = 0;  // Mode::Picker designed-screens-ok\n')
        if check(scratch) != 0:
            print('selftest: a line marked designed-screens-ok was refused')
            return 1
        for name in NAMES:
            plant('int x = 0;  // %s\n' % name)
            if len(hits(scratch)) != len(paths):
                print('selftest: %s was not found in every scanned folder' % name)
                return 1
        plant('#include "ui/menu/pause_menu.h"\n')
        if check(scratch) != 1:
            print('selftest: an include of a deleted header was accepted')
            return 1
    print('selftest: ok (%d names, each planted in %d folders: all refused; the live names and the bare common words accepted)' % (len(NAMES), len(DIRS)))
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
