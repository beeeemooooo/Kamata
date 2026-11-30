Kamata {version}
================

Kamata is a PC version of Ridge Racer V for Windows. It contains no game data. You need your own copy of the game: the USA release of Ridge Racer V (SLUS-20002) as a CHD disc image.

What you need
- Windows 10 or 11, 64-bit, and a graphics card and driver with Direct3D 12.
- Your Ridge Racer V (USA) disc image as a .chd file, and about 700 MB of free space beside kamata.exe for the unpacked disc.

First start
1. Unzip this folder anywhere you can write to, and start kamata.exe. (Windows may warn that the program is not signed: choose More info, then Run anyway.)
2. Kamata asks for your CHD once. Choose the file. It is checked and unpacked into a folder called disc beside kamata.exe. You may delete the CHD afterwards.
   You can also drop the .chd file onto kamata.exe.
3. The game starts. Later starts go straight in.

Where things live
Everything is kept in the folder of kamata.exe, so the folder can be moved or copied:
- kamata.ini   your settings (display, sound, rumble, graphics), made with a comment on every key at the first start
- career.kcar  your saved progress
- last_race.krpl  the last race you played
- kamata.log and kamata.prev.log   what the program says; look here first if something is wrong
- disc\        the unpacked game files
If that folder cannot be written (for example under Program Files), these go to %APPDATA%\Kamata\Kamata instead.
Nothing is sent anywhere. The program makes no network connection except the optional download below.

Optional: DLAA on NVIDIA cards
Anti-aliasing with DLAA needs NVIDIA's DLSS files, which are not part of this download. If you choose DLAA in kamata.ini (anti_aliasing = dlaa), Kamata asks before downloading
them (about 32 MB) from NVIDIA's Streamline releases on GitHub (github.com/NVIDIA-RTX/Streamline) into a folder beside kamata.exe. Say no and the game uses its own anti-aliasing.
Nothing is downloaded otherwise.

More
- kamata.exe --help lists every option; kamata.exe --version says the version.
- Alt+Enter or F11 switches between full screen and a window.
- Licences of the libraries inside Kamata: THIRD_PARTY_NOTICES.txt.

Licence and source
Kamata is free software under the GNU General Public License version 3 (LICENSE in this folder), with one additional permission under its section 7: Kamata may load NVIDIA's Streamline and DLSS libraries, which you download on your own choice and which are never part of this download. You may use, study, change and share it under those terms.
Source code: {source_line}
The same source is in the file Kamata-{version}-source.zip, published with this download: it is exactly what this kamata.exe was built from (BUILDING.md in it says how to build).
