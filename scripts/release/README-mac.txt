Kamata {version} for the Mac
==========================

Kamata is a native version of Ridge Racer V. It contains no game data. You need your own copy of the game: the USA release of Ridge Racer V (SLUS-20002) as a CHD disc image.

What you need
- A Mac with Apple silicon (M1 or later) and macOS {minimum} or later. Intel Macs are not supported.
- Your Ridge Racer V (USA) disc image as a .chd file, and about 700 MB of free space for the unpacked disc.

First start
1. Unzip, and move Kamata.app to your Applications folder (or anywhere you like).
2. Double-click Kamata.app. Kamata is signed by its author only (ad hoc), not notarised by Apple, so the first time macOS refuses to open it
   ("Kamata" Not Opened, or "Apple could not verify..."). Click Done (not Move to Trash). Then open System Settings, Privacy & Security, scroll down to Security:
   it says "Kamata" was blocked. Click Open Anyway, confirm with your password or Touch ID, and click Open Anyway again in the box that follows.
   macOS remembers the choice; later starts are a plain double-click. (Since macOS 15 a Control-click on the app and Open no longer skips this step.)
   From the Terminal the same is: xattr -dr com.apple.quarantine /Applications/Kamata.app
3. Kamata asks for your CHD once. Choose the file. It is checked and unpacked into the disc folder below. You may delete the CHD afterwards.
4. The game starts. Later starts go straight in.

Where things live
Everything Kamata writes is in ~/Library/Application Support/Kamata (in the Finder: Go, Go to Folder, then that path). Nothing is ever written inside Kamata.app, so replacing the app with a
newer one keeps your settings and progress.
- kamata.ini   your settings (display, sound, rumble, graphics), made with a comment on every key at the first start; the settings menu (Select or F1) changes them for you
- career.kcar  your saved progress
- last_race.krpl  the last race you played
- kamata.log and kamata.prev.log   what the program says; look here first if something is wrong
- disc/        the unpacked game files
An already unpacked disc folder (or a CHD) elsewhere can be named instead of the first-start question: in kamata.ini, under [game], set disc = /full/path/to/the/folder (or to the .chd).
Kamata makes no network connection on the Mac: there is no update check and nothing is downloaded.

Good to know
- Game Mode: Kamata is marked as a game, so macOS turns Game Mode on while it is full screen (the game controller icon in the menu bar).
- Ray tracing, DLAA and FSR are not available on the Mac. The game draws with its own anti-aliasing.
- Select on the controller or F1 on the keyboard opens the settings menu anywhere; the game pauses while it is open. It opens by itself on the first start.
- Option+Return or F11 switches between full screen and a window (on many Mac keyboards F11 needs the fn key).
- Two players (VS): the second player uses a second controller, or the keyboard's right half: I J K L to steer and drive, U and O the gears, P is Start, N looks back.
- The options for the command line: /Applications/Kamata.app/Contents/MacOS/kamata --help
- Licences of the libraries inside Kamata: THIRD_PARTY_NOTICES.txt (also inside the app, in Contents/Resources).

Licence and source
Kamata is free software under the GNU General Public License version 3 (LICENSE in this folder), with an additional permission under its section 7: Kamata may be conveyed with Apple's Metal Shader Converter library, which it links and which is not under the GPL. You may use, study, change and share it under those terms.
Kamata.app also carries Apple's Metal Shader Converter library (Contents/Frameworks/libmetalirconverter.dylib), which is Apple's, under Apple's own terms, and not part of Kamata's source.
Source code: {source_line}
