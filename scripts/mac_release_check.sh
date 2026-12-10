#!/bin/sh
# The Mac release check (K13 slice 13; the PC's is scripts/release_check.ps1 plus scripts/package_release.py's refusals). One heavy step at a time, no window shown.
#   sh scripts/mac_release_check.sh [--no-build]        needs the unpacked disc in KAMATA_DISC_FOLDER (or --disc <folder>)
# Steps, each a stop on failure:
#   1. build mac-release (cmake --build; --no-build skips it);
#   2. package it as a draft (scripts/package_mac_app.py --draft --no-build) into local/release-check: every refusal of the packager applies (clean tree, Release -O3, arm64, the version,
#      the linked libraries, no forbidden name or profiler or disc bytes in the exe, the converter's SHA-256 and signature, codesign --verify --strict of the bundle);
#   3. unpack the zip (ditto -x -k) and check what a player gets: codesign --verify --strict, the exe's only LC_RPATH is @executable_path/../Frameworks (no /usr/local/lib), Info.plist's keys;
#   4. run the unpacked bundle's exe directly (a hidden 600-tick race, --disc given) with DYLD_PRINT_LIBRARIES=1 and dyld's fallback folders emptied
#      (DYLD_FALLBACK_LIBRARY_PATH=/var/empty: /usr/local/lib is not searched): the replay hash must be b12a41dc38663db0 (the bare binary's, BASELINES "Windowed race hashes"),
#      libmetalirconverter.dylib must load from the bundle's Frameworks and nothing from /usr/local/lib, and the player's files must be ~/Library/Application Support/Kamata;
#   5. a negative control: a copy of the bundle without the library, fallback emptied, must fail to start (so step 4 shows that the bundle's copy is the one used);
#   6. start the bundle through LaunchServices as the Finder does (open -W -n -g -j, no environment of this shell, the working folder /) with the same hidden race; same hash (the hash line
#      is the app's result: open's own exit code says only that LaunchServices started it and waited);
#   7. codesign --verify --strict again: no run wrote into the bundle.
# Writes under local/release-check (the build log too) and LaunchServices' registration of the checked copy (removed at the end). A hidden race writes none of the player's files, but every Mac
# start of kamata makes ~/Library/Application Support/Kamata when it is missing (SDL_GetPrefPath creates it, and a bundled run takes it as its data root): steps 4 and 6 leave that folder,
# empty if it was not there before.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD=$ROOT/local/build/mac-release
OUT=$ROOT/local/release-check
WANT=b12a41dc38663db0
LSREGISTER=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
DISC=${KAMATA_DISC_FOLDER:-}
build=1
while [ $# -gt 0 ]; do
  case $1 in
    --no-build) build=0 ;;
    --disc) shift; DISC=${1:-} ;;
    *) echo "usage: sh scripts/mac_release_check.sh [--no-build] [--disc <folder>]"; exit 2 ;;
  esac
  shift
done
fail() { echo "MAC RELEASE CHECK FAILED: $*"; exit 1; }
step() { echo; echo "== $*"; }
[ -n "$DISC" ] && [ -d "$DISC" ] || fail "no disc folder: set KAMATA_DISC_FOLDER or give --disc <folder>"
RACE="--race --hidden --ticks 600 --size 1280x720"   # --disc "$DISC" is given beside it, quoted (a folder with spaces)
rm -rf "$OUT"
mkdir -p "$OUT"

if [ $build = 1 ]; then
  step "1. build mac-release"
  cmake --build "$BUILD" > "$OUT/build.log" 2>&1 || { tail -30 "$OUT/build.log"; fail "the build failed (log $OUT/build.log)"; }
  grep -E ' error[: ]' "$OUT/build.log" && fail "the build reported errors"
  echo "built, 0 errors"
else
  step "1. build: skipped (--no-build)"
fi

step "2. package (draft)"
python3 -I "$ROOT/scripts/package_mac_app.py" --draft --no-build --out "$OUT" --disc "$DISC" || fail "the packager refused"
ZIP=$(ls "$OUT"/Kamata-*-mac-arm64-draft.zip)

step "3. the unpacked zip"
ditto -x -k "$ZIP" "$OUT/unzipped" || fail "ditto could not unpack $ZIP"
APP=$(ls -d "$OUT"/unzipped/Kamata-*-mac/Kamata.app)
EXE=$APP/Contents/MacOS/kamata
codesign --verify --strict --verbose=2 "$APP" || fail "codesign --verify --strict of the unpacked bundle"
rpaths=$(otool -l "$EXE" | awk '/cmd LC_RPATH/{r=1} r&&/ path /{print $2; r=0}')
[ "$rpaths" = "@executable_path/../Frameworks" ] || fail "LC_RPATH is '$rpaths'"
otool -L "$EXE" | grep -q '@rpath/libmetalirconverter.dylib' || fail "the exe does not link @rpath/libmetalirconverter.dylib"
cmp -s "$APP/Contents/Frameworks/libmetalirconverter.dylib" /usr/local/lib/libmetalirconverter.dylib || echo "note: the bundled converter differs from /usr/local/lib's (the packager checked it against PROVENANCE)"
for key in LSApplicationCategoryType GCSupportsGameMode NSHighResolutionCapable LSMinimumSystemVersion CFBundleShortVersionString CFBundleIdentifier; do
  printf '  %s = %s\n' "$key" "$(/usr/libexec/PlistBuddy -c "Print :$key" "$APP/Contents/Info.plist")"
done
[ "$(/usr/libexec/PlistBuddy -c 'Print :LSApplicationCategoryType' "$APP/Contents/Info.plist")" = public.app-category.racing-games ] || fail "the category"
[ "$(/usr/libexec/PlistBuddy -c 'Print :GCSupportsGameMode' "$APP/Contents/Info.plist")" = true ] || fail "GCSupportsGameMode"
echo "signature, rpath, library and Info.plist: ok"

step "4. the bundle's exe, directly: hash, the library's place, the player's files"
mkdir -p "$OUT/run"
(cd "$OUT/run" && timeout 300 /usr/bin/env DYLD_PRINT_LIBRARIES=1 DYLD_FALLBACK_LIBRARY_PATH=/var/empty "$EXE" $RACE --disc "$DISC" > direct.out 2>&1)   # set by env, after timeout: SIP drops DYLD_ variables when it starts a system binary
code=$?
grep -E 'replay hash|player.s files' "$OUT/run/direct.out"
[ $code = 0 ] || { tail -20 "$OUT/run/direct.out"; fail "the bundle's exe exited $code"; }
grep -q "replay hash $WANT" "$OUT/run/direct.out" || fail "the replay hash is not $WANT"
loaded=$(grep 'libmetalirconverter' "$OUT/run/direct.out")
echo "dyld: $loaded"
echo "$loaded" | grep -q "$APP/Contents/Frameworks/libmetalirconverter.dylib" || fail "the converter was not loaded from the bundle"
grep -q '/usr/local/lib' "$OUT/run/direct.out" && fail "a library was loaded from /usr/local/lib"
grep -q "player's files: $HOME/Library/Application Support/Kamata " "$OUT/run/direct.out" || fail "the player's files are not in ~/Library/Application Support/Kamata"
echo "hash $WANT, the converter from the bundle, nothing from /usr/local/lib, the player's files in Application Support: ok"

step "5. negative control: the bundle without its library"
cp -R "$APP" "$OUT/run/NoLib.app"
rm "$OUT/run/NoLib.app/Contents/Frameworks/libmetalirconverter.dylib"
if DYLD_FALLBACK_LIBRARY_PATH=/var/empty "$OUT/run/NoLib.app/Contents/MacOS/kamata" --version > "$OUT/run/nolib.out" 2>&1; then
  fail "the bundle started without its library (step 4 would not show that the bundle's copy is used)"
fi
grep -m1 -i 'library not loaded\|libmetalirconverter' "$OUT/run/nolib.out"
rm -rf "$OUT/run/NoLib.app"
echo "without the bundle's copy the program does not start: ok"

step "6. through LaunchServices, as the Finder starts it (no environment, working folder /)"
rm -f "$OUT/run/open.out"
timeout 300 open -W -n -g -j --stdout "$OUT/run/open.out" --stderr "$OUT/run/open.out" "$APP" --args $RACE --disc "$DISC"
code=$?   # open's own exit code (LaunchServices started the app and waited for it), not the app's: the app's result is the hash line checked below
"$LSREGISTER" -u "$APP" > /dev/null 2>&1
grep -E 'replay hash|player.s files' "$OUT/run/open.out"
[ $code = 0 ] || fail "open itself exited $code (LaunchServices could not start or wait for the app)"
grep -q "replay hash $WANT" "$OUT/run/open.out" || { tail -20 "$OUT/run/open.out"; fail "the LaunchServices run's replay hash is not $WANT"; }
echo "open Kamata.app: hash $WANT: ok"

step "7. the bundle is untouched"
codesign --verify --strict "$APP" || fail "codesign --verify --strict after the runs: something wrote into the bundle"
echo "ok"

echo
echo "MAC RELEASE CHECK PASSED: $ZIP ($(cut -d' ' -f1 "$ZIP.sha256"))"
echo "To open the checked app (a visible window): open \"$APP\""
