# Building Kamata

Windows 10 or 11, 64-bit. Unpack the source into a short path (for example `C:\src\kamata`): the fetched SDL3 sources have deep paths, and a long folder name passes Windows' 260-character limit during the first configure.

## You need

- Visual Studio 2022 Build Tools with the C++ workload (MSVC 14.4x) and the Windows 10/11 SDK 10.0.26100 (it provides `dxc.exe`, which bakes the shaders; override with `-DKAMATA_DXC=<path>`).
- CMake 3.25 or newer, Ninja, and Python 3 on `PATH`.
- Internet on the first configure: CMake fetches SDL3 and libchdr from their own upstream, pinned by commit and checked by SHA-256 (see `third_party/PROVENANCE.md`; sources go to `local/deps`). Nothing else is downloaded. If `local/deps/sdl3-src` and `local/deps/libchdr-src` already hold those sources, nothing is fetched.

## Build

```
scripts\build.cmd msvc-release build
```

This loads the Visual Studio environment, configures the preset `msvc-release` in `local/build/msvc-release`, and builds. The program is `local/build/msvc-release/src/host/kamata.exe`. Without the word `build` the script also runs the tests (many of them need the player's disc).

A release needs the optimised preset: `msvc-release` (flags `/O2`). Tracy and PIX profiling are off unless a profile preset is used.

## Run

Start `kamata.exe`; at the first start it asks for your own Ridge Racer V (USA) CHD and unpacks it beside the exe. `kamata.exe --help` lists the options.

## Licence

GNU General Public License version 3 (LICENSE).
