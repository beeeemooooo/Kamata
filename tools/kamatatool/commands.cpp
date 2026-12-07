#include "command.h"

#include <array>

#include "commands/camera_path_survey_command.h"
#include "commands/character_skin_check_command.h"
#include "commands/character_soup_hash_command.h"
#include "commands/cinematic_cards_command.h"
#include "commands/cinematic_character_command.h"
#include "commands/pack_sections_command.h"
#include "commands/cinematic_draw_command.h"
#include "commands/cinematic_frame_command.h"
#include "commands/cinematic_run_command.h"
#include "commands/cinematic_survey_command.h"
#include "commands/course_survey_command.h"
#include "commands/animated_props_command.h"
#include "commands/course_assets_survey_command.h"
#include "commands/disc_compare_command.h"
#include "commands/disc_survey_command.h"
#include "commands/frame_census_command.h"
#include "commands/frame_draw_command.h"
#include "commands/frame_hash_command.h"
#include "commands/rt_size_command.h"
#include "commands/gate_v7_command.h"
#include "commands/materials_command.h"
#include "commands/rt_split_command.h"
#include "commands/geometry_oracle_command.h"
#include "commands/geometry_survey_command.h"
#include "commands/maths_fingerprint_command.h"
#include "commands/oracle_replay_command.h"
#include "commands/oracle_sound_command.h"
#include "commands/oracle_voices_command.h"
#include "commands/perf_command.h"
#include "commands/presentmon_command.h"
#include "commands/hud_art_command.h"
#include "commands/reflection_art_command.h"
#include "commands/logo_art_command.h"
#include "commands/demo_draw_command.h"
#include "commands/logo_draw_command.h"
#include "commands/logo_run_command.h"
#include "commands/loading_draw_command.h"
#include "commands/menu_trace_draw.h"
#include "commands/menu_mode_picture_command.h"
#include "commands/title_draw_command.h"
#include "commands/title_run_command.h"
#include "commands/smoke_art_command.h"
#include "commands/course_card_command.h"
#include "commands/menu_art_command.h"
#include "commands/sound_compare_command.h"
#include "commands/sound_render_command.h"
#include "commands/sound_survey_command.h"
#include "commands/replay_info_command.h"
#include "commands/results_shot_command.h"
#include "commands/settings_check_command.h"
#include "commands/scenery_facts_command.h"
#include "commands/save_dump_command.h"
#include "commands/trail_command.h"

namespace kamata::tool {

std::span<const Command> commands() {
  static constexpr std::array<Command, 55> kCommands = {{
      {"rt-split", "<disc> [--group G] [--out file.tsv]", "RT plan L1: do a course's day, evening and night variants share geometry; the colour ratio per texture where they do; the vertex colours' spread within a texture; area-weighted course normals split at 30 and 45 degrees", runRtSplit},
      {"materials", "signals <disc> [--course N | --all] [--out file.tsv] [--threads N] | sheets <disc> (--course N | --all) --out <dir> [--cars] [--threads N] | table <disc> (--course N | --all) [--check] | table <disc> --car-roles <out.tsv>", "RT plan M0 to M3: classify each course texture by the game's own signals (sky, glass redraws, billboards, glares, environment pass, cut-out alpha) and print a TSV of every key and a summary of keys settled and left; or write contact sheets (PNG) of the keys left, of the facade pages and of the cars' textures; or merge signals and labels into the runtime table and print its counts and unclassified keys (M3)", runMaterials},
      {"save-dump", "<file>", "print the structure of the game's save or Kamata's career file (counts only) and check the codec's round trip", runSaveDump},
      {"save-presets", "<disc> <folder>", "write the four career presets (new, mid, all, ending) as the game's file and Kamata's file, over the new record's defaults of the disc's executable", runSavePresets},
    {"save-import", "<game save> <career file>", "write a card's game save as Kamata's career file (a scratch career for --save)", runSaveImport},
      {"maths-fingerprint", "", "print the maths fingerprint of this build", runMathsFingerprint},
      {"replay-info", "<file.krpl>", "print a replay header and whether this build can reproduce it", runReplayInfo},
      {"oracle-replay", "<ticks.kotk> <pad.jsonl> <out.krpl> [workload.txt]",
       "make a replay from the oracle's tick trace and Fukami's pad recording", runOracleReplay},
      {"disc-survey", "<disc> [--threads N] [--expect key=value]...",
       "read and unpack every entry of R5.ALL from a CHD or a folder; print the counts and the digest", runDiscSurvey},
      {"geometry-survey", "<disc> [--threads N] [--expect key=value]...",
       "lift every course and car model of a CHD or a folder; print the counts, hashes and digest", runGeometrySurvey},
      {"geometry-oracle", "<loads folder> <disc>",
       "lift the post-load images of the oracle's loads and compare them with the same files lifted from the disc", runGeometryOracle},
      {"course-survey", "<disc> [--expect key=value]...",
       "parse the seven course packs of a CHD or a folder and count the relations of the course format", runCourseSurvey},
      {"camera-path-survey", "<disc> [--expect key=value]...",
       "read the camera-path selector of the executable and parse the 30 camera-path files of a CHD or a folder; count the shots and the effects records", runCameraPathSurvey},
      {"oracle-sound", "<trace.kosn> [--expect key=value]...",
       "read an oracle sound trace and print its census: the batch's commands, the calls outside it, the read-backs, the marks, the shapes of a tick", runOracleSound},
      {"oracle-voices", "<trace.kosn> [--offset-ticks N] [--window-ticks N]",
       "from an oracle sound trace, list the V6 windows in which no voice but the three stream voices is keyed on (the music-only windows)", runOracleVoices},
      {"sound-survey", "<disc> [--expect key=value]...",
       "parse the 180 sound banks of a CHD or a folder and decode their samples; count the programs, tones and samples", runSoundSurvey},
      {"sound-render", "<disc> <script> <out.wav> | <disc> --replay <file.krpl> <out.wav> [--levels]",
       "render a script of timed mixer commands over the disc's sound banks, or the sound of a race's replay, to a 16-bit stereo 48 kHz WAV; print the output hash", runSoundRender},
      {"sound-compare", "<kamata.wav> <oracle.wav> (--ticks-tsv F | --oracle-ticks N) [--offset-ticks N] [--window-ticks N] [--windows A-B]",
       "compare a rendered mix with the oracle's by the measure of docs/behaviour/audio-compare.md (lag, levels, octave bands); exit 1 when the bar fails", runSoundCompare},
      {"course-assets-survey", "<disc> [--threads N] [--expect key=value]...",
       "lift every course's textures, visibility lists and props; check the textures against the keys the draws name; print the counts and digests", runCourseAssetsSurvey},
      {"animated-props-survey", "<disc> [--threads N] [--out folder] [--expect key=value]...",
       "make every course's animated props textures (the props file's 24 chains: a 28 x 12 and a 96 x 64 patch); print the keys each patch changes, the variants and their bytes; with --out write the patches' pictures as PNGs", runAnimatedPropsSurvey},
      {"frame-census", "<disc> [course index]", "list the distinct draw states of a course's passes 0 and 1 and its sky", runFrameCensus},
      {"frame-hash", "<disc> [--course N] [--threads N] [--frames N] [--expect key=value]...", "prepare a course's scene and print the hashes of the scene and of the command streams of a few frames", runFrameHash},
      {"frame-draw", "<disc> --out <file.png> [--course N] [--adapter name] [--size WxH] [--hud | --hud-only] [--yaw radians] [--eye x,y,z] [--section N] [--octant N] [--rt-view distance|instance|material|materials --rt-out <file.png>] [--no-debug]", "draw one frame of a course offscreen through the frontend and the executor and write it as a PNG; --hud puts the owner's race HUD over it (ComposePass), --hud-only draws the HUD alone", runFrameDraw},
      {"rt-size", "<disc> [--course N] [--adapter name] [--instances N] [--iterations N] [--debug] | <disc> --survey", "K9 RT0 sizing: bottom-level acceleration structures over a course's and a car's scene geometry (memory, compaction, GPU build times) and a top-level rebuild; --survey lists every course's triangles by class", runRtSize},
      {"hud-art", "<disc> [--kind N] [--out folder [--raw]] [--expect key=value]...", "compose the HUD files of each kind and count the sprite sheets they write; with --out write them as PNGs (--raw: the palettes' own alpha, not laid over a grey)", runHudArt},
      {"reflection-art", "<disc> [--out folder] [--expect key=value]...", "play each course's reflection-picture file and read the three pictures; with --out write them as PNGs", runReflectionArt},
      {"smoke-art", "<disc> [--out folder] [--expect key=value]...", "read the smoke's mask and two tint layers out of archive entry 260; with --out write them as PNGs", runSmokeArt},
      {"course-card", "<disc> [--expect key=value]...", "read the course card's 14 3D scene files (camera path, visibility rows, models); print the counts and a digest", runCourseCard},
      {"logo-art", "<disc> [--out folder] [--expect key=value]...", "read the Namco logo's entry (the wordmark's points, the model, its pictures); print the counts and a digest; with --out write the wordmark and the pictures as PNGs", runLogoArt},
      {"logo-draw", "<disc> --field N --out file.png [--from F] [--size WxH] [--adapter name] [--no-debug]", "draw the Namco logo at the attract loop's field N on the GPU (the logo screen's facts, the logo pass) and write a PNG; --size 597x448 is the oracle's frames", runLogoDraw},
      {"logo-run", "<disc> [--expect key=value]...", "run the Namco logo screen over the disc logo file and the executable words; print the phases, the group start ticks, the dots extent and the fade levels", runLogoRun},
      {"title-draw", "<disc> --field N --out file.png [--size WxH] [--adapter name] [--no-debug]", "draw the title screen at the attract loop's field N on the GPU (the title screen's facts, the screen pass) and write it as a PNG", runTitleDraw},
      {"demo-draw", "<disc> --tick N --out file.png [--demo N] [--size WxH] [--adapter name] [--no-debug]", "draw the demo race of the attract loop at its tick N on the GPU (the demo's camera and fades, the frame builder, the recorder) and write a PNG; --size 597x448 is the oracle's frames", runDemoDraw},
      {"title-run", "<disc> [--expect key=value]...", "run the title screen over the executable words with no Start; print its timeline and the sprites' places", runTitleRun},
      {"presentmon-merge", "<frame-log.csv> <presentmon.csv> --out <merged.csv> [--application kamata.exe] [--process-id N] [--qpc-hz N]", "give a frame log the display times of a PresentMon capture (--v1_metrics --qpc_time), so that perf judges the pacing", runPresentMonMerge},
      {"perf", "<frame-log.csv> [--period-ns N] [--baseline <log.csv>] [--interval-tolerance-ns N] [--motion-error-ns N] [--cpu-budget-ns N] [--regression-percent N] [--strict] [--expect key=value]...", "print the figures of a frame log and check the gates of PLAN 4 (missed flips, pacing, motion error, CPU budget, regression)", runPerf},
      {"gate-v7", "<disc> [--replay file.krpl] [--ticks N] [--threads N] [--list file] [--expect key=value]...", "K3a gate V7: run the race three times (1 thread, again, N threads), build four frames of each tick and compare every frame's command-stream hash", runGateV7},
      {"disc-compare", "<disc a> <disc b> [file]...", "say whether two discs (CHD or folder) hold the same bytes in the named files", runDiscCompare},
      {"scenery-facts", "<disc> <replay.krpl> --tick T [--types] [--threads N]", "run a replay to tick T and print the scenery objects of its facts (parts, lamps, the beacon) and the scenery passes draws, projected into the game picture (640 x 448), to lay beside a capture; --types prints instead, for each type of object, the ticks up to T that had one", runSceneryFacts},
      {"trail", "compare <a.ktrl> <b.ktrl> [--names <map.txt>]", "name the first divergence of two function-hash trails (V2)", runTrail},
      {"loading-draw", "<disc> --counter N --out file.png [--size WxH] [--adapter name] [--no-debug]", "draw the \"Now Loading\" screen at the animation's counter N (1 to 144; 145 is the black set-up tick) on the GPU (the loading screen's facts, the screen pass) and write it as a PNG; --size 597x448 is the oracle's frames", runLoadingDraw},
      {"menu-art", "<disc> [--trace menu.kmtr] [--out folder] [--expect key=value]...", "read what the menus keep as data (sprite table, fonts, colour table, layout, 3D letters) and print counts and a digest", runMenuArt},
      {"menu-mode-picture", "<disc> --item N --frame F --out file.png [--raw]", "decode one mode picture of the menu carousel (run-length indices and palette of entry 682) and write it as a PNG", runMenuModePicture},
      {"menu-draw", "<disc> --trace menu.kmtr --tick N --out file.png [--size WxH] [--mode-picture item,frame[,swap]] [--adapter name] [--no-debug]", "draw the oracle's own menu calls of one tick through the layer builder on the GPU and write them as a PNG", runMenuTraceDraw},
      {"settings-check", "<disc> [--fonts-out table.md] [--out page.png] [--size WxH] [--expect-hash H] [--adapter name] [--no-debug]", "check which characters the menus' fonts and the information line's glyphs draw, and with --out draw a mock page of the PC settings menu's own labels through the menus' picture path (PNG, pixel hash)", runSettingsCheck},
      {"results-shot", "<disc> --replay file.krpl --out file.png [--laps N] [--size WxH] [--shots T1,T2,...] [--adapter name] [--no-debug]", "run a replay's race to its end, then the game's own results (K8 H4) over the menus' state with idle pads, and draw the results' ticks as the window draws them (PNG)", runResultsShot},
      {"cinematic-survey", "<disc> [--threads N] [--expect key=value]...", "read the opening cinematic's script, shot tables, city pack and camera tracks; play the script into its timeline and check the nine anchors measured on the running game", runCinematicSurvey},
      {"cinematic-run", "<disc> [--skip-at N] [--expect key=value]...", "run the opening cinematic's screen over the disc's script, tables and camera tracks; print the ticks it reaches (set-up from the game's 360), the 3D tick counts and the camera poses' orthonormality; --skip-at N presses Start at the game's tick N", runCinematicRun},
      {"cinematic-cards", "<disc> [--out dir] [--expect key=value]...", "read the opening cinematic's five cards (LHA-packed), banner and flare; print their pictures and a digest; with --out write every picture as a PNG", runCinematicCards},
      {"pack-sections", "<disc> <entry>", "open an R5.ALL entry as a pack and print its section table (index, offset, size, first bytes) and whether the cinematic character's reader takes it", runPackSections},
      {"cinematic-character","<disc> [--expect key=value]...", "read the opening cinematic's character (parts, skin groups, skeleton records, animation tracks) from entry 897 and print the counts its structure gives", runCinematicCharacter},
      {"cinematic-draw", "<disc> [--out dir] [--expect key=value]...", "read the opening cinematic character's draw facts: the part draw modes and the pictures of the pack's texture chains each part's texture register names; with --out write every picture as a PNG", runCinematicDraw},
      {"cinematic-frame", "<disc> --tick N --out file.png [--size WxH] [--adapter name] [--no-debug]", "draw the opening cinematic's 3D picture at the game's tick N (360 is the set-up's first tick; the city, the shot's camera, the fog, the depth of field, the bars and the flash; no grade, cars, character or cards yet) on the GPU and write it as a PNG; --size 597x448 is the oracle's frames (record N + 1)", runCinematicFrame},
      {"character-soup-hash", "[<disc>] [--tick T] [--stride N]", "pose the opening cinematic's character on every tick that shows it and hash the de-indexed triangles its draws take (the proof that a change of how the vertices are made draws the same triangles)", runCharacterSoupHash},
      {"character-skin-check", "[<disc>] [--tick T] [--stride N] [--adapter all|name] [--debug]", "skin the opening cinematic's character on the GPU for every tick that shows it and compare every float with the CPU's (bit for bit), on every adapter; print the skin pass's GPU time; exit 1 when any float differs", runCharacterSkinCheck},
  }};
  return kCommands;
}

}  // namespace kamata::tool
