# Kamata

Kamata is a native Windows version of **Ridge Racer V**, rebuilt from the ground up for modern PCs: the original race, tick for tick, at any frame rate, with experimental ray-traced lighting, reflections and shadows, DLAA and FSR. It runs on the Steam Deck through Proton.

### [Get the latest release here](https://github.com/danisandoval/Kamata/releases/latest)

### This repository and its releases contain no game data. You need your own copy of Ridge Racer V (USA) to play.

### How Kamata was made

Kamata was built by its author with AI coding agents (Anthropic's Claude) working under strict, automated checks. Every race is compared tick for tick against the game's own code, pictures are compared by measurement against a reference build, and every change goes through an architecture review. It reuses no one else's decompilation: the reference it is checked against is the author's own private build of the original game's code.

## Table of Contents

- [System Requirements](#system-requirements)
- [How to Install](#how-to-install)
- [Mac (Apple Silicon)](#mac-apple-silicon)
- [Features](#features)
  - [Plug and Play](#plug-and-play)
  - [Settings Menu](#settings-menu)
  - [Steering Wheels and Force Feedback](#steering-wheels-and-force-feedback)
  - [The Original Race, Exactly](#the-original-race-exactly)
  - [High Frame Rate Support](#high-frame-rate-support)
  - [Ray-Traced Reflections and Shadows (Experimental)](#ray-traced-reflections-and-shadows-experimental)
  - [DLAA and FSR (Experimental)](#dlaa-and-fsr-experimental)
  - [Any Resolution, Any Window](#any-resolution-any-window)
  - [Low Input Lag](#low-input-lag)
  - [Fast Loading](#fast-loading)
  - [Steam Deck Support](#steam-deck-support)
  - [Portable and Private](#portable-and-private)
- [Known Issues](#known-issues)
- [FAQ](#faq)
- [Building](#building)
- [Libraries Used and Special Thanks](#libraries-used-and-special-thanks)

## System Requirements

- **Operating system:** Windows 10 or 11, 64-bit. Steam Deck and Linux through Proton 10.
- **Graphics:** a graphics card and driver with Direct3D 12.
  - The experimental ray-traced reflections and shadows need a card with ray queries (DirectX 12 Ultimate class).
  - The experimental DLAA needs an NVIDIA RTX card. The experimental FSR and Kamata's own anti-aliasing run on any card.
- **Storage:** about 700 MB beside `kamata.exe` for the unpacked disc.
- **Game:** your Ridge Racer V (USA, SLUS-20002) disc image as a `.chd` file.

Keep your graphics driver up to date: most startup problems come from old drivers.

## How to Install

1. Make a `.chd` image of your own Ridge Racer V (USA) disc.
2. Download `Kamata-<version>-win64.zip` from the [releases](https://github.com/danisandoval/Kamata/releases/latest) and unzip it anywhere you can write to.
3. Start `kamata.exe`. Windows may warn that the program is not signed: choose **More info**, then **Run anyway**.
4. Kamata asks for your `.chd` once (or drop it onto `kamata.exe`). It checks the image and unpacks it into a `disc` folder beside the exe. You can delete the `.chd` afterwards.

> **Note:** only the USA release is supported. A modified or damaged image is refused with a message saying which file is wrong.

## Mac (Apple Silicon)

A native Mac version, `Kamata.app`, draws with Metal. It is in preparation: no Mac download is published yet, and this section describes it as it is built and checked today.

- **Requirements:** a Mac with Apple silicon (M1 or later) and macOS 26 or later. Intel Macs are not supported. Ray tracing, DLAA and FSR are Windows only.
- **Disc setup:** at the first start Kamata asks for your `.chd` once, checks it and unpacks it (about 700 MB). To use a disc you have already unpacked, or a `.chd` kept elsewhere, set `disc = /full/path/to/the/folder` (or to the `.chd`) under `[game]` in `kamata.ini`.
- **Your files:** `kamata.ini`, `career.kcar`, `last_race.krpl`, `kamata.log` and the unpacked `disc` folder are in `~/Library/Application Support/Kamata` (in the Finder: **Go**, **Go to Folder**). Nothing is written inside `Kamata.app`, so a newer app replaces the old one and keeps your settings and progress.
- **First open (Gatekeeper):** the app is signed ad hoc, not notarised by Apple, so macOS refuses the first double-click. The expected steps, **not yet observed on a downloaded copy**: click **Done**, open **System Settings**, **Privacy & Security**, click **Open Anyway** beside the message about Kamata and confirm. From the Terminal the same is `xattr -dr com.apple.quarantine /Applications/Kamata.app`.

## Features

#### Plug and Play

Point Kamata at your disc image once and play. There is no emulator to set up, no BIOS and no plugins: Kamata is a native program that reads the game's models, textures, courses and sounds from your disc while it runs.

#### Settings Menu

Press **Select** on the controller or **F1** on the keyboard, anywhere in the game, to open the settings page, drawn in the game's own style. The game pauses while it is open. Display, graphics, controls and sound are there, with a line explaining each choice; your changes are saved to `kamata.ini` when you close it. The refresh rate, the full-screen resolution and turning rumble off change at once; the rest apply after a restart, and the menu says which. It opens by itself the first time you start Kamata. Editing `kamata.ini` by hand still works.

#### Steering Wheels and Force Feedback

Kamata plays with a PC steering wheel through SDL3 (tested on a MOZA R5). The wheel's steering is absolute (the game's own scheme 3) and linear: on a wheel the game's steering value follows the rim directly instead of ramping toward it as it does for a d-pad or a stick (a DualShock keeps the original's response). Its pedals are analog; the keyboard and a gamepad keep working beside it, and a wheel centred near straight ahead leaves them their steering. The settings menu has a **Wheel** page and an **FFB** page; the same keys are in `kamata.ini`:

- **[controls]** `wheel`, `wheel_axis`, `wheel_invert`, `wheel_range`, `wheel_deadzone`, `pedals_on_wheel`, `throttle_axis`, `brake_axis`, `throttle_invert`, `brake_invert`. `wheel_device` and `pedal_device` name a device by part of its name; `wheel_linearity`, `clutch_axis` and the calibration values are file-only. The wheel's buttons are bound on the **Buttons** page and stored as `wheel_button_start`, `_confirm`, `_back`, `_gear_down`, `_gear_up`, `_view`, `_look_back`, `_square` and `_circle`.
- **[ffb]** `preset` (`custom`, `direct-drive`, `direct-drive-soft`, `direct-drive-firm`; the old `arcade-belt`, `arcade`, `dd-native` and `arcade-belt-safe` load as their direct-drive equivalents), `enabled`, `gain`, `device_peak_torque_nm`, `max_torque_nm`, and `sat`, `damping`, `friction`, `spring`, `texture`, `impact`, `landing`, `engine`, `understeer` (percentages). `sat_invert` and the base's rotation `wheel_rotation_degrees` are file-only. `direction` (`auto`, `normal`, `inverted`) and `log` are on the FFB page; `wheel_profile` (`auto`, `off`) is file-only.

The torque is built from the car the game is simulating: self-aligning torque from the front tyres, damping and a light friction against the hand wheel's motion, a centring spring on the hand wheel (strongest at low speed, fading to a quarter at speed and adding to the SAT rather than hiding it), the road and kerb texture (a low burst over bumps, silent on smooth tarmac, a kerb the only case that rises), a short shake for impacts, a heavier shake when the car lands hard after a jump or a crest, the engine's firing vibration and a wheel that goes light and scrubs on understeer. The texture and the engine only take what the constant force leaves, so a vibration cannot drown it. It is off in a replay, a headless run or any run nobody plays, and it goes to rest when the window loses focus, the game pauses or the settings menu is open.

The defaults target a ~5 Nm direct-drive base, not the arcade cabinet's belt-driven servo: `direct-drive` lets the constant force use the whole **5 Nm**, takes the self-aligning torque from the car's slip angle, and adds no emulated belt compliance or breakaway friction, so the wheel stays crisp. Set `device_peak_torque_nm` to what your base actually produces (the R5 is sold as 5.5 Nm peak) and `wheel_rotation_degrees` to the rotation set in Pit House; use `direct-drive-soft` for a first session. If the wheel pushes into a slide instead of pulling toward the countersteer, set `sat_invert = true`.

**Other wheels.** With `wheel_profile = auto` (the default), Kamata recognises Logitech, Thrustmaster, Fanatec, Moza, Simucube, Simagic, Asetek, VRS and Cammus bases by their USB vendor and name. It uses the maker's published peak torque and the usual rotation, scales every component so a weaker wheel keeps the same balance, and calms gear and belt drives (no engine vibration on a gear wheel, no added friction on either). The Moza R5 keeps the values you set. Set `wheel_profile = off` to use `device_peak_torque_nm` and `wheel_rotation_degrees` as written. Turn off the driver's own centring spring (G HUB, the Thrustmaster control panel, Fanatec's FFB settings): it adds to the game's.

**Direction.** Wheel drivers do not agree on which way a positive force turns the rim. With `direction = auto`, the R5 uses its measured direction. Any other wheel gets two short, gentle pushes when Kamata finds it: keep your hands off the rim at startup. If the pushes do not show the direction (a hand on the rim, a wheel against its stop), the force stays limited to 1 Nm and the log says so. If the wheel ever pulls away from the centre instead of back to it, set `direction = inverted` (or `normal`) on the FFB page. `KAMATA_FFB_INVERT` still wins for a run.

**Reporting a force feedback problem.** Turn on **Diagnostic log** on the FFB page (`[ffb] log = true`, or `KAMATA_FFB_LOG=1` for one run), restart, reproduce the problem, close Kamata, and attach `kamata_ffb.log` (beside `kamata.log`) to your report. It records:
- the wheel as the driver reports it: vendor and product ids, firmware, haptic features, effect slots, the platform, and Wine/Proton;
- the profile and direction Kamata chose, and the direction test's raw readings;
- a 20 Hz trace of the force;
- a per-second summary of the loop rate and the driver's update calls;
- `WARN` lines for known quirks: an effect the driver will not make or start, a refused or slow effect update, an effect that stopped on the device (Kamata starts it again; checked every second on wheels that can report it), a driver that keeps its own centring spring, a force loop far below 1 kHz, a wheel pinned at full lock against the force (wrong direction), and a steering axis that never moves.

The log holds no personal data, only the wheel's details and the force. Leave it off when you are not reporting a problem.

To calibrate, close Kamata and run `ffb_probe.exe --watch 10` from `tools\ffb_probe`: it prints the axes and buttons that move, and the range of each axis. Put the ends in `wheel_min`/`wheel_max` (or `throttle_min`/`throttle_max`, `brake_min`/`brake_max`). To bind the wheel's buttons, open the settings menu's **Buttons** page, choose an action, press Confirm, then press the wheel button you want; it applies at once and Back cancels. The bindings are also in `kamata.ini` as `wheel_button_start`, `_confirm`, `_back`, `_gear_down`, `_gear_up`, `_view`, `_look_back`, `_square` and `_circle`. Start with `direct-drive-soft` or `max_torque_nm = 3.5`: a direct-drive wheel is strong. The `KAMATA_*` environment variables listed in the handover still work and win over the ini for that run.

#### The Original Race, Exactly

Kamata's simulation is a function-by-function reimplementation of the game's own logic, in new C++ source. Every race is checked tick for tick against the original: the same cars, the same AI, the same physics and the same results. The menus, the garage, the Grand Prix, Time Attack, Duel and the other modes, the replays and the attract mode are all there.

#### High Frame Rate Support

The game still thinks at its original 60 ticks a second, but Kamata draws every picture at its own moment in time, so it runs smoothly at 90, 120, 144, 240 Hz or any other refresh rate, or uncapped. The speed of the game never changes with the frame rate.

On a variable refresh rate (G-Sync, FreeSync) display, set `vrr = true` in `kamata.ini`: pictures come as fast as your machine draws them, capped just under the display's top rate so it stays in its variable refresh range. On a fixed-rate display of 120 Hz or more, a picture too heavy for the full rate (4K with ray tracing, for example) makes Kamata step down to an even rate (240, then 120, then 60) and back up when there is room, instead of stuttering.

#### Ray-Traced Reflections and Shadows (Experimental)

On cards that support it, the cars can show ray-traced reflections of the course, and the sun can cast ray-traced shadows.

New in 1.1: a ray-traced look (`lighting = rt`). The course is lit when the race loads by the sun, the sky, every street lamp and the tunnel lights, with one bounce; the cars, props and scenery are lit every picture from it, and the cars' own lights add to the scene.

All of these are off by default and switched on in `kamata.ini`. With them off you get the game's own lighting, reflections and shadows, rebuilt for modern hardware.

> **Note:** ray tracing is experimental in this release and will be improved in future versions. Expect rough edges.

#### DLAA and FSR (Experimental)

Kamata's own temporal anti-aliasing is on by default and is the recommended choice. NVIDIA DLAA and AMD FSR can be chosen in `kamata.ini`. DLAA's files come from NVIDIA and are never part of the download: Kamata asks before fetching them, and nothing is downloaded if you say no.

> **Note:** DLAA and FSR are experimental in this release and will be improved in future versions.

#### Any Resolution, Any Window

Full screen or a window of any size, switched with Alt+Enter or F11. The 3D picture fills the window at its own resolution, and the 2D screens keep the game's layout, scaled sharply. Full screen uses the desktop's resolution, or the one you set with `fullscreen_resolution` in `kamata.ini` (the display is switched while the game is full screen).

On laptops with two graphics cards Kamata picks the faster one; `adapter` in `kamata.ini` chooses another.

#### Low Input Lag

On Windows the CPU and the GPU work on one picture at a time, so your input reaches the screen as fast as the display allows. On the Steam Deck Kamata keeps one more picture in flight by default, because that is what keeps the Deck's GPU running at speed; `kamata.ini` lets you choose either way.

#### Fast Loading

Courses and menus load in a fraction of the original's time, and loads happen at the same points as in the game, behind its own fades.

#### Steam Deck Support

Kamata runs on the Steam Deck through Proton at the Deck's 90 Hz, tested in game mode. Rumble works, and the settings that suit the Deck are picked automatically. For the best frame rate with the lowest input lag, see [the Steam Deck FAQ](#how-do-i-get-the-best-experience-on-the-steam-deck).

#### Portable and Private

Settings, saves, the last replay and the log all live in the folder of `kamata.exe`, so the folder can be moved or copied. Kamata makes no network connection except the optional DLAA download and one request at the start that asks GitHub for the latest release's version number (nothing about the player is sent beyond what any HTTPS request carries; set `check_updates = false` in `kamata.ini` to turn it off), and crash reports stay on your machine.

## Known Issues

- Ray tracing, DLAA and FSR are experimental. With the ray-traced look, a dark car in a tunnel can look darker than in the game, and car brightness differs from the game's from shot to shot.
- Moving the window between monitors with different refresh rates is handled but has not been tested on real multi-monitor setups.
- The program is not code-signed, so Windows SmartScreen warns on the first start. Each release lists the SHA-256 of its files.
- Steering-wheel force feedback is new and has been tuned on one wheel (a MOZA R5): the strength and the direction may differ per base, and the exact arcade feel is not reproduced. Use `wheel_invert` and `max_torque_nm` first if it pulls the wrong way or too hard. The model is tuned for a direct-drive base, not a copy of the arcade's STR servo.

## FAQ

#### Is this an emulator?

No. Kamata simulates no PlayStation 2 hardware. It is a native Windows program: the game's logic is reimplemented in new C++ source, and every model, texture, course and sound is read from your disc at run time. The download contains no game data and no recompiled game binary.

#### Which version of the game do I need?

The USA release of Ridge Racer V (SLUS-20002), as a `.chd` disc image. Other regions are not supported.

#### Where are my settings and saves?

In the folder of `kamata.exe`: `kamata.ini` (settings, with a comment on every key), `career.kcar` (your progress), `last_race.krpl` (the last race) and `kamata.log`. If that folder cannot be written, for example under Program Files, they go to `%APPDATA%\Kamata\Kamata`.

#### How do I get the best experience on the Steam Deck?

Out of the box, Kamata keeps one extra picture in flight on the Deck (`frame_latency = auto` in `kamata.ini`), which keeps the frame rate steady with the Deck's automatic GPU clock.

For the best frame rate with the lowest input lag:

1. Set `frame_latency = 1` in `kamata.ini` (the `[display]` section).
2. Open the Quick Access menu (the **...** button), go to **Performance**, turn on **Manual GPU Clock** and set it to **1600 MHz**. Steam can keep this as a per-game setting for Kamata.

> **Note:** with `frame_latency = 1` and the automatic GPU clock, the Deck keeps its GPU at a low clock between pictures, and busy moments (smoke, many cars) can drop frames. The manual 1600 MHz clock avoids that, at the cost of some battery life.

#### The game does not start or reports a problem. What should I do?

Look at `kamata.log` beside `kamata.exe` first: it says what went wrong. Update your graphics driver. If it still fails, open an issue with the log attached.

## Building

You don't need to build Kamata to play it: download a [release](https://github.com/danisandoval/Kamata/releases/latest). To build it yourself, see [BUILDING.md](BUILDING.md). `SOURCE_COMMIT.txt` names the exact commit this source comes from.

## Libraries Used and Special Thanks

- [SDL3](https://github.com/libsdl-org/SDL) for the window, input and sound.
- [libchdr](https://github.com/rtissera/libchdr) with [miniz](https://github.com/richgel999/miniz), [dr_flac](https://github.com/mackron/dr_libs) and the [LZMA SDK](https://www.7-zip.org/sdk.html) to read the disc image.
- [AMD FidelityFX Super Resolution 2](https://github.com/GPUOpen-Effects/FidelityFX-FSR2) for FSR.
- [NVIDIA Streamline](https://github.com/NVIDIA-RTX/Streamline) headers for DLAA (the libraries themselves are downloaded only on your choice).
- [DirectX Shader Compiler](https://github.com/microsoft/DirectXShaderCompiler) to build the shaders.
- The private reference Kamata was checked against was built with [PS2Recomp](https://github.com/ran-j/PS2Recomp); it is not part of Kamata.
- Third-party components and their licences: [third_party/PROVENANCE.md](third_party/PROVENANCE.md).

Kamata is free software under the GNU General Public License version 3, with additional permissions under its section 7 for loading NVIDIA's Streamline and DLSS libraries at run time and for conveying the Mac version with Apple's Metal Shader Converter library (see [LICENSE](LICENSE)). Kamata is not affiliated with or endorsed by Bandai Namco. Ridge Racer is a trademark of Bandai Namco Entertainment Inc.
