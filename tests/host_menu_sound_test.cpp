// The sound of the game's menus (K8 A1, docs/status/k8/a1.md): the owner's recorded path run headless over the host's menu services and the menus' sound (`MenuRun`, the same pieces as `kamata --menus`, no pictures, no device).
//
// What it proves, without ears:
//  (a) every sound call of the path is made on the sound: no "not played" line, no refused call (`failure`), nothing the mixer ignored (every cue's group is in the banks, every voice start finds its sample);
//  (b) the sound is audible (the blocks are not silence) and a pure function of the calls: two runs give the same audio hash chain, the stored hashes at the stored ticks are met, and a path that differs by one tick does not;
//  (c) the menus' timeline still reaches the race at the tick the recorded one does (the music's ready query now comes from the stream's state).
// Skipped (77) without KAMATA_DISC_FOLDER.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/menu/menu_colours.h"
#include "assets/record_initialiser.h"
#include "career/record_initialiser.h"
#include "host/control_state.h"
#include "host/menu_record_defaults.h"
#include "host/menu_run.h"
#include "host/menu_sound.h"
#include "host/menu_tables.h"
#include "host/menu_text_bank.h"
#include "host/music_player_preview.h"
#include "host/title_flow_screen.h"
#include "core/library_random.h"
#include "load/sound_load.h"
#include "flow/screen.h"
#include "ui/title/title_constants.h"
#include "view/logo_frame.h"
#include "view/title_frame.h"

namespace {

using namespace kamata;
int g_failures = 0;

#define CHECK(cond)                                                \
  do {                                                             \
    if (!(cond)) {                                                 \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
      ++g_failures;                                                \
    }                                                              \
  } while (0)

// What a menus run needs of the user's game, made once (what `makeMenuSetup` makes, without the pictures).
struct Disc {
  std::unique_ptr<assets::GameFiles> game;
  assets::ExecutableImage image;
  assets::MenuColours colours;
  std::unique_ptr<host::MenuTables> tables;
  std::unique_ptr<host::MenuTextBank> textBank;
};

bool open(Disc& out, std::string& why) {
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  if (folder == nullptr) {
    why = "KAMATA_DISC_FOLDER is not set";
    return false;
  }
  auto game = assets::GameFiles::open(std::filesystem::path(folder));
  if (!game.ok()) {
    why = game.error;
    return false;
  }
  out.game = std::move(game.value);
  auto bytes = assets::readWholeFile(out.game->files(), out.game->release().bootExecutable);
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  auto colours = assets::readMenuColours(out.game->archive(), out.game->release().menu);
  if (!bytes.ok() || !image.ok() || !colours.ok()) {
    why = "the menus' data: " + bytes.error + image.error + colours.error;
    return false;
  }
  out.image = std::move(image.value);   // the tables refer to the image where it lies now
  out.colours = std::move(colours.value);
  auto tables = host::MenuTables::make(out.image, out.game->release());
  if (!tables.ok()) {
    why = "the menus' tables: " + tables.error;
    return false;
  }
  out.tables = std::move(tables.value);
  auto bank = host::MenuTextBank::read(*out.game);   // the information line's texts: the screens' timing follows its typing
  if (!bank.ok()) {
    why = "the information line's texts: " + bank.error;
    return false;
  }
  out.textBank = std::make_unique<host::MenuTextBank>(std::move(bank.value));
  out.tables->useTextBank(out.textBank.get());
  // What makeMenuSetup gives a fresh career: the game's initialiser over this executable's tables and constants (K8 C3).
  const auto source = assets::readRecordInitialiserSource(out.image, out.game->release().recordInitialiser);
  if (!source.ok()) {
    why = "the new record's defaults: " + source.error;
    return false;
  }
  const auto made = career::make_record_defaults(source.value);
  if (!made.ok()) {
    why = "the new record's defaults: " + made.error;
    return false;
  }
  out.tables->useRecordDefaults(host::menuRecordDefaults(made.value, nullptr));
  return true;
}

// The owner's recorded path as presses (menus ticks): Start every 30 ticks, Right at the save question (docs/status/k8/h1.md); `shift` moves every press later.
host::ControlState pathControls(std::uint64_t tick, std::uint64_t shift) {
  host::ControlState c;
  const auto held = [&](std::uint64_t at) { return tick >= at + shift && tick < at + shift + 3; };
  for (std::uint64_t at = 30; at <= 2400; at += 30) c.start = c.start || held(at);
  c.right = held(435);
  return c;
}

// The audio hash chain at these menus ticks (after the tick's block), in the order of `kCheckpoints`.
constexpr std::uint64_t kCheckpoints[] = {100, 600, 1000, 1500};

struct PathResult {
  std::uint64_t ticks = 0;
  bool raceChosen = false;
  std::vector<std::uint64_t> hashes;   // at the checkpoints
  std::uint64_t finalHash = 0;
  std::uint64_t cues = 0, musicStarts = 0, ignored = 0, calls = 0;
  std::string failure;
  std::vector<std::string> notes;      // every line the services logged: none is expected
  std::size_t loudBlocks = 0;          // 800-frame blocks whose peak is over 1000 (of 32767)
  std::size_t blocks = 0;
};

PathResult runPath(Disc& disc, host::MenuSound& sound, std::uint64_t shift) {
  PathResult r;
  std::vector<std::int16_t> heard;
  sound.captureInto(&heard);
  host::MenuRun run({.tables = *disc.tables, .colours = disc.colours.words, .quiet = true, .sound = &sound, .textBank = disc.textBank.get()});
  std::uint64_t t = 0;
  for (; t < 2400 && !run.screen().chosenRace(); ++t) {
    run.step(pathControls(t, shift));
    if (std::find(std::begin(kCheckpoints), std::end(kCheckpoints), t) != std::end(kCheckpoints)) r.hashes.push_back(sound.hash());
  }
  sound.captureInto(nullptr);
  r.ticks = t;
  r.raceChosen = run.screen().chosenRace().has_value();
  r.finalHash = sound.hash();
  r.cues = sound.cues();
  r.musicStarts = sound.musicStarts();
  r.ignored = sound.ignoredByMixer();
  r.calls = run.screen().services().sounds();
  r.failure = sound.failure();
  r.notes = run.screen().services().log();
  constexpr std::size_t kBlock = 800 * 2;   // frames of a tick, two channels
  for (std::size_t at = 0; at + kBlock <= heard.size(); at += kBlock) {
    std::int32_t peak = 0;
    for (std::size_t i = at; i < at + kBlock; ++i) peak = std::max<std::int32_t>(peak, std::abs(static_cast<std::int32_t>(heard[i])));
    ++r.blocks;
    if (peak > 1000) ++r.loudBlocks;
  }
  return r;
}

// The stored result (BASELINES "K8 A1"): the audio hash chain of the path at the checkpoints and at the end. A change to the mixer, the banks' decoding, the music's levels or a screen's sound calls moves them on purpose.
constexpr std::uint64_t kStoredCheckpoints[] = {0xd48fb92a4fed8692ull, 0xb3d30ab8f93ff130ull, 0x57924dcf81e125c6ull, 0x1f356818b95d76b7ull};   // the last two moved by the console's reverb (2026-12-09, BASELINES "Reverb of the console")
constexpr std::uint64_t kStoredFinal = 0x225c8e7ba7989d73ull;   // moved by the menus' reverb depth (Kamata#23: 0x29A580 sets 0x1FFF at the menus' entry), then by the console's reverb in place of Kamata's own rooms
constexpr std::uint64_t kStoredTicks = 1502;   // the menus' tick at which the race is chosen

int pathRun() {
  Disc disc;
  std::string why;
  if (!open(disc, why)) {
    std::printf("host_menu_sound: SKIPPED, %s\n", why.c_str());
    return 77;
  }
  const auto made = [&] { return host::makeMenuSound(*disc.game, disc.image); };
  auto first = made();
  auto second = made();
  auto shifted = made();
  if (!first.ok() || !second.ok() || !shifted.ok()) {
    std::printf("FAIL: %s\n", (first.ok() ? (second.ok() ? shifted.error : second.error) : first.error).c_str());
    return 1;
  }
  const PathResult a = runPath(disc, *first.value, 0);
  const PathResult b = runPath(disc, *second.value, 0);
  const PathResult c = runPath(disc, *shifted.value, 1);

  std::printf("host_menu_sound: %llu ticks, race chosen %d, %llu sound calls, %llu voice starts, %llu music starts, %zu of %zu blocks loud, mixer ignored %llu, audio hash %016llx\n",
              static_cast<unsigned long long>(a.ticks), a.raceChosen ? 1 : 0, static_cast<unsigned long long>(a.calls), static_cast<unsigned long long>(a.cues), static_cast<unsigned long long>(a.musicStarts),
              a.loudBlocks, a.blocks, static_cast<unsigned long long>(a.ignored), static_cast<unsigned long long>(a.finalHash));
  for (std::size_t i = 0; i < a.hashes.size(); ++i) std::printf("  tick %llu: %016llx\n", static_cast<unsigned long long>(kCheckpoints[i]), static_cast<unsigned long long>(a.hashes[i]));

  // (a) every call made, nothing refused or ignored.
  CHECK(a.raceChosen);
  CHECK(a.notes.empty());   // no "sound not played", no sound the menus' sound does not make, no failure line
  for (const std::string& line : a.notes) std::printf("  note: %s\n", line.c_str());
  CHECK(a.failure.empty());
  CHECK(a.ignored == 0);
  CHECK(a.calls > 50 && a.cues >= 10 && a.musicStarts >= 3);
  // (b) audible, deterministic, stored.
  CHECK(a.blocks == a.ticks && a.loudBlocks > a.blocks / 4);   // the music plays through most of the path
  CHECK(a.finalHash == b.finalHash && a.hashes == b.hashes);
  CHECK(c.finalHash != a.finalHash);                           // negative control: the same path one tick later is another sound
  CHECK(a.finalHash == kStoredFinal);
  CHECK(a.hashes.size() == std::size(kStoredCheckpoints) && std::equal(a.hashes.begin(), a.hashes.end(), std::begin(kStoredCheckpoints)));
  // (c) the timeline.
  CHECK(a.ticks == kStoredTicks);
  return g_failures == 0 ? 0 : 1;
}

// Playtest 1.3: the title's sound on the menus' sound (`TitleFlowScreen::useSound`). The title runs idle past its 200th tick (the counter's cue 0x61, sound 97 of the title's bank 0x38D), then Start (the cue 2
// of the start bank, the leaving fade, the bank's release). Every cue is played and finds its sample (nothing ignored, no failure), the counter's cue is heard (a loud block after it, silence before),
// and after the release sound 97 is gone again: a cue of it then starts nothing the mixer can play. Without the bank the counter's cue is not heard (the negative control).
std::size_t loudBlocksOf(const std::vector<std::int16_t>& heard, std::size_t from, std::size_t to) {
  constexpr std::size_t kBlock = 800 * 2;
  std::size_t loud = 0;
  for (std::size_t at = from * kBlock; at + kBlock <= heard.size() && at < to * kBlock; at += kBlock) {
    std::int32_t peak = 0;
    for (std::size_t i = at; i < at + kBlock; ++i) peak = std::max<std::int32_t>(peak, std::abs(static_cast<std::int32_t>(heard[i])));
    if (peak > 1000) ++loud;
  }
  return loud;
}

int titleRun() {
  Disc disc;
  std::string why;
  if (!open(disc, why)) return 77;
  auto made = host::makeMenuSound(*disc.game, disc.image);
  if (!made.ok()) {
    std::printf("FAIL: %s\n", made.error.c_str());
    return 1;
  }
  host::MenuSound& sound = *made.value;
  std::vector<std::int16_t> heard;
  sound.captureInto(&heard);
  ui::TitleConstants constants;
  constants.spriteDelay = {180, 210, 240, 300};
  host::TitleFlowScreen title(constants, &sound);
  CHECK(title.rendersSound());
  core::LibraryRandomStream random{0};
  flow::ScreenContext context{random};
  std::size_t counterTick = 0, startTick = 0, ticks = 0;
  bool released = false;
  for (; ticks < 2000; ++ticks) {
    const bool start = ticks >= 400;
    const flow::ScreenStatus status = title.step({.start = start}, context);
    for (const view::TitleSound s : title.frame().sounds) {
      if (s == view::TitleSound::CounterCue) counterTick = ticks;
      if (s == view::TitleSound::StartCue) startTick = ticks;
      if (s == view::TitleSound::Release) released = true;
    }
    if (status == flow::ScreenStatus::Done) break;
  }
  sound.captureInto(nullptr);
  std::printf("host_menu_sound title: %zu ticks, counter cue at %zu, start cue at %zu, released %d, %llu cues, mixer ignored %llu, loud blocks: %zu before the counter cue, %zu after it\n", ticks + 1, counterTick, startTick,
              released ? 1 : 0, static_cast<unsigned long long>(sound.cues()), static_cast<unsigned long long>(sound.ignoredByMixer()), loudBlocksOf(heard, 0, counterTick), loudBlocksOf(heard, counterTick, startTick));
  CHECK(counterTick != 0 && startTick > counterTick && released);
  CHECK(sound.cues() == 2);
  CHECK(sound.failure().empty());
  CHECK(sound.ignoredByMixer() == 0);
  CHECK(heard.size() == (ticks + 1) * 800 * 2);   // one block a tick
  CHECK(loudBlocksOf(heard, 0, counterTick) == 0);   // the title is silent until its counter's cue
  CHECK(loudBlocksOf(heard, counterTick, startTick) > 0);

  // After the release sound 97 is not the title's: a cue of it is played on whatever the menus' banks make there (none), so the mixer has nothing to sound. (Ten seconds idle first, so the Start cue's
  // tail is over; no restart, which would reset the groups whatever the release did.)
  for (int i = 0; i < 600; ++i) {
    sound.beginTick();
    sound.endTick();
  }
  std::vector<std::int16_t> after;
  sound.captureInto(&after);
  sound.beginTick();
  sound.cue(0x61, 0xFFFF, 3);
  sound.endTick();
  for (int i = 0; i < 30; ++i) {
    sound.beginTick();
    sound.endTick();
  }
  sound.captureInto(nullptr);
  CHECK(loudBlocksOf(after, 0, 31) == 0);

  // The negative control: on a sound that never brought the bank in, the counter's cue is silent (the menus' own banks do not make sound 97), so the loud blocks above are the title's bank's.
  auto bare = host::makeMenuSound(*disc.game, disc.image);
  if (!bare.ok()) return 1;
  std::vector<std::int16_t> bareHeard;
  bare.value->captureInto(&bareHeard);
  bare.value->restart();
  for (std::size_t t = 0; t <= counterTick + 60; ++t) {
    bare.value->beginTick();
    if (t == counterTick) bare.value->cue(0x61, 0xFFFF, 3);
    bare.value->endTick();
  }
  bare.value->captureInto(nullptr);
  CHECK(loudBlocksOf(bareHeard, counterTick, counterTick + 60) == 0);
  return g_failures == 0 ? 0 : 1;
}

// Playtest 1.3: the Namco logo's jingle (`view::LogoSound`, LogoFlowScreen::play): the bank 0x3A3 in and the voice pair 0x62, 0x63 started is heard, with every sample found; the pair stopped and the bank
// out is silence again; without the bank the pair is silent (the negative control).
int logoRun() {
  Disc disc;
  std::string why;
  if (!open(disc, why)) return 77;
  auto made = host::makeMenuSound(*disc.game, disc.image);
  auto bare = host::makeMenuSound(*disc.game, disc.image);
  if (!made.ok() || !bare.ok()) return 1;
  host::MenuSound& sound = *made.value;
  constexpr auto kBank = static_cast<std::int32_t>(load::kLogoBank);
  const auto run = [](host::MenuSound& s, bool bank, std::vector<std::int16_t>& heard) {
    s.captureInto(&heard);
    s.restart();
    s.beginTick();
    if (bank) s.bankIn(kBank);
    s.startPair(view::kLogoJingleFirst, view::kLogoJingleSecond, view::kLogoJingleVolume, view::kLogoJingleVolume, view::kLogoJingleRamp);
    s.endTick();
    for (int i = 0; i < 240; ++i) {
      s.beginTick();
      s.endTick();
    }
    s.beginTick();
    s.stopPair();
    if (bank) s.bankOut(kBank);
    s.endTick();
    for (int i = 0; i < 120; ++i) {
      s.beginTick();
      s.endTick();
    }
    s.captureInto(nullptr);
  };
  std::vector<std::int16_t> heard, bareHeard;
  run(sound, true, heard);
  run(*bare.value, false, bareHeard);
  std::printf("host_menu_sound logo: %llu sound starts, mixer ignored %llu, loud blocks %zu while the pair plays, %zu after its stop; %zu without the bank\n", static_cast<unsigned long long>(sound.cues()),
              static_cast<unsigned long long>(sound.ignoredByMixer()), loudBlocksOf(heard, 0, 241), loudBlocksOf(heard, 302, 362), loudBlocksOf(bareHeard, 0, 241));
  CHECK(sound.failure().empty());
  CHECK(sound.ignoredByMixer() == 0);
  CHECK(sound.cues() == 2);   // the pair's two sounds
  CHECK(loudBlocksOf(heard, 0, 241) > 0);
  CHECK(loudBlocksOf(heard, 302, 362) == 0);   // a second after the stop
  CHECK(loudBlocksOf(bareHeard, 0, 241) == 0);
  // A bank this sound was not given is a failure, not a silent no-op.
  bare.value->bankIn(0x123);
  CHECK(!bare.value->failure().empty());
  return g_failures == 0 ? 0 : 1;
}

// Playtest 4: the race-side results' music (the Grand Prix standings' points page starts 0x15, the leave page 0x16) is heard on the menus' sound, as the menus' own tracks are: the owner heard nothing on the
// points page because the menus' sound decoded the tracks 2 to 5 only.
int resultsMusicRun() {
  Disc disc;
  std::string why;
  if (!open(disc, why)) return 77;
  auto made = host::makeMenuSound(*disc.game, disc.image);
  if (!made.ok()) return 1;
  host::MenuSound& sound = *made.value;
  for (const std::int32_t track : {0x15, 0x16}) {
    std::vector<std::int16_t> heard;
    sound.captureInto(&heard);
    sound.restart();
    sound.beginTick();
    sound.musicStart(track, false);
    sound.endTick();
    for (int i = 0; i < 180; ++i) {
      sound.beginTick();
      sound.endTick();
    }
    sound.beginTick();
    sound.musicStop();
    sound.endTick();
    sound.captureInto(nullptr);
    std::printf("host_menu_sound results music 0x%X: loud blocks %zu of 181, mixer ignored %llu\n", static_cast<unsigned>(track), loudBlocksOf(heard, 0, 181), static_cast<unsigned long long>(sound.ignoredByMixer()));
    CHECK(sound.failure().empty());
    CHECK(sound.ignoredByMixer() == 0);
    CHECK(loudBlocksOf(heard, 0, 181) > 60);
  }
  return g_failures == 0 ? 0 : 1;
}

// The menus never fail for sound: a block that fails on the worker (injected: `failNextBlock`) is kept as the sound's failure when the next touch waits for it, throws nothing out of the leave's wait (`finishBlock`,
// so `bind(nullptr)` after it always runs), silences the mixer, and every later tick is a silent block that makes no sound whatever the calls ask.
int failedBlockRun() {
  Disc disc;
  std::string why;
  if (!open(disc, why)) return 77;
  auto made = host::makeMenuSound(*disc.game, disc.image);
  if (!made.ok()) return 1;
  host::MenuSound& sound = *made.value;
  core::LibraryRandomStream random{0};
  std::vector<std::int16_t> heard;
  sound.captureInto(&heard);
  sound.bind(&random);
  sound.beginTick();
  sound.musicStart(2, false);
  sound.endTick();
  for (int i = 0; i < 120; ++i) {
    sound.beginTick();
    sound.endTick();
  }
  const std::size_t before = heard.size() / (800 * 2);   // (reading `heard` after a touch that waited: `captureInto` and `finishBlock` do)
  sound.finishBlock();
  CHECK(sound.failure().empty());
  CHECK(loudBlocksOf(heard, 0, before) > 0);   // the music sounds before the failure
  sound.beginTick();
  sound.failNextBlock("injected block failure");
  sound.endTick();
  sound.finishBlock();   // the leave's wait: nothing is thrown
  sound.bind(nullptr);
  CHECK(sound.failure().find("injected block failure") != std::string::npos);
  const std::size_t after = heard.size() / (800 * 2);
  for (int i = 0; i < 60; ++i) {   // the screen goes on: its calls and ticks are no-ops, its blocks silence
    sound.bind(&random);
    sound.beginTick();
    sound.cue(0x61, 0xFFFF, 3);
    sound.musicStart(2, false);
    sound.endTick();
    sound.bind(nullptr);
  }
  sound.finishBlock();
  const std::size_t end = heard.size() / (800 * 2);
  std::printf("host_menu_sound failed block: %zu loud blocks of %zu before, %zu blocks after the failure, loud among them %zu, failure \"%s\"\n", loudBlocksOf(heard, 0, before), before, end - after,
              loudBlocksOf(heard, after, end), sound.failure().c_str());
  CHECK(end - after == 60);   // one silent block a tick, none for the failed one
  CHECK(loudBlocksOf(heard, after, end) == 0);
  sound.captureInto(nullptr);
  sound.restart();   // a restart is a fresh start: the failure is gone and the sound is heard again
  CHECK(sound.failure().empty());
  return g_failures == 0 ? 0 : 1;
}

// The music player (docs/status/k8/music-player.md): the DJ's clips (ids from 0x1F4F, a range of the DJ package each) play on the clip channel and are heard, and the announcer is busy for as long as the
// oracle measured on k8-music-long (the ticks from the clip's start to the first `0x2A0818` that answers 0); the DJ's pair (the player's banks, set 4) is heard and its query follows it; the set's release puts the
// menus' groups back.
int djRun() {
  Disc disc;
  std::string why;
  if (!open(disc, why)) return 77;
  auto made = host::makeMenuSound(*disc.game, disc.image);
  if (!made.ok()) {
    std::printf("host_menu_sound dj: %s\n", made.error.c_str());
    return 1;
  }
  host::MenuSound& sound = *made.value;
  core::LibraryRandomStream random{0};
  sound.bind(&random);
  struct Measured {
    std::int32_t id, ticks;
  };
  for (const Measured m : {Measured{0x1F56, 158}, Measured{0x1F63, 119}, Measured{0x1F6A, 50}, Measured{0x1F81, 21}, Measured{0x1F67, 60}, Measured{0x1F78, 51}, Measured{0x1F71, 90}, Measured{0x1F87, 168}}) {
    std::vector<std::int16_t> heard;
    sound.captureInto(&heard);
    sound.beginTick();
    const bool started = sound.soundStart(m.id, 0xFFFF, 1);
    sound.endTick();
    // Asked between the ticks, as the pair below: the oracle's answer is the stream's state before the tick's callbacks (a screen asks after `beginTick`, so it hears the end one tick later: the design
    // note's section 4).
    std::int32_t ticks = 1;
    for (; ticks < 400 && sound.playing() != 0; ++ticks) {
      sound.beginTick();
      sound.endTick();
    }
    --ticks;
    sound.finishBlock();
    sound.captureInto(nullptr);
    const std::size_t blocks = heard.size() / (800 * 2);
    std::printf("host_menu_sound dj clip 0x%X: busy %d ticks (oracle %d), loud blocks %zu of %zu\n", static_cast<unsigned>(m.id), ticks, m.ticks, loudBlocksOf(heard, 0, blocks), blocks);
    CHECK(started && sound.failure().empty());
    CHECK(ticks == m.ticks + 1);   // one tick longer than the oracle, every clip alike (the design note's section 4: the memory clip's start is heard in its own tick's block; open)
    CHECK(loudBlocksOf(heard, 0, blocks) > static_cast<std::size_t>(m.ticks) / 2);
  }
  for (const std::int32_t bank : {0x3DF, 0x3E1, 0x3E7, 0x3E9}) sound.bankSetIn(bank, 4);
  std::vector<std::int16_t> heard;
  sound.captureInto(&heard);
  sound.beginTick();
  sound.startPair(0x32, 0x33, 0xFFFF, 0xFFFF, 1);
  sound.endTick();
  std::int32_t ticks = 1;
  for (; ticks < 1200 && sound.pairPlaying() != 0; ++ticks) {
    sound.beginTick();
    sound.endTick();
  }
  --ticks;
  sound.finishBlock();
  sound.captureInto(nullptr);
  const std::size_t blocks = heard.size() / (800 * 2);
  std::printf("host_menu_sound dj intro pair: plays %d ticks, loud blocks %zu of %zu, mixer ignored %llu\n", ticks, loudBlocksOf(heard, 0, blocks), blocks, static_cast<unsigned long long>(sound.ignoredByMixer()));
  CHECK(ticks == 988 && loudBlocksOf(heard, 0, blocks) > 60);   // k8-w3-c1: started at 2257, `0x2A0580` first answers 0 at 3245
  CHECK(sound.ignoredByMixer() == 0 && sound.failure().empty());
  sound.bankSetOut(4);
  CHECK(sound.failure().empty());
  sound.bind(nullptr);
  return g_failures == 0 ? 0 : 1;
}

// A preview source with nothing to load: ready at the first poll, or after `busyPolls` busy ones (`MusicPlayerPreview` reads no race of it).
class ReadyPreview final : public host::DemoSource {
 public:
  explicit ReadyPreview(int busyPolls = 0) : busy_(busyPolls) {}
  const host::DemoPlan& beginNext() override { return plan_; }
  bool poll() override { return busy_-- <= 0; }
  core::Status finish() override { return core::done(); }
  void setFrameWord(std::uint32_t) override {}
  const host::DemoPlan& plan() const override { return plan_; }
  host::RaceSession& session() override { std::abort(); }
  host::FrameBuilder& frames() override { std::abort(); }
  bool beginPreview(std::int32_t, std::int32_t) override { return true; }

 private:
  host::DemoPlan plan_{};
  int busy_;
};

// D1773: the preview's steps in the game's order (`0x217678` reaches the player's step `0x2A4858` once the race is loaded, k8-w3-c1 2157): while the race loads the music's ramp keeps its level; then it falls
// to 0 over 0x28 frames and only then is the preview done.
int previewOrderRun() {
  Disc disc;
  std::string why;
  if (!open(disc, why)) return 77;
  auto made = host::makeMenuSound(*disc.game, disc.image);
  if (!made.ok()) return 1;
  host::MenuSound& sound = *made.value;
  constexpr int kLoadPolls = 10;
  ReadyPreview source(kLoadPolls);
  host::MusicPlayerPreview preview(source, &sound);
  const std::int32_t level = sound.rampLevelOf(2);
  CHECK(level != 0);
  int polls = 0, rampPolls = 0;
  host::MusicPlayerPreview::Poll poll = host::MusicPlayerPreview::Poll::Busy;
  for (; polls < 200 && poll == host::MusicPlayerPreview::Poll::Busy; ++polls) {
    sound.beginTick();
    poll = preview.poll(2, 0);
    sound.endTick();
    if (polls < kLoadPolls) CHECK(sound.rampLevelOf(2) == level);   // the race is loading: no ramp yet
    else ++rampPolls;
  }
  sound.finishBlock();
  std::printf("host_menu_sound preview order: %d polls (%d loading, %d ramp and done), ramp level %d before\n", polls, kLoadPolls, rampPolls, level);
  CHECK(poll == host::MusicPlayerPreview::Poll::Ready && sound.rampLevelOf(2) == 0 && rampPolls > 1);
  return g_failures == 0 ? 0 : 1;
}

// Review round 2: a menus' sound made without the player's banks (`playerRefused`) is not asked for them at the preview's end: it keeps its sound (no failure), and the player's banks stay out. With them, they come in.
int refusedPlayerRun() {
  Disc disc;
  std::string why;
  if (!open(disc, why)) return 77;
  for (const bool refused : {false, true}) {
    auto made = host::makeMenuSound(*disc.game, disc.image);
    if (!made.ok()) return 1;
    host::MenuSound& sound = *made.value;
    if (refused) sound.refusePlayer("test: the player's banks were refused");
    ReadyPreview source;
    host::MusicPlayerPreview preview(source, &sound);
    host::MusicPlayerPreview::Poll poll = host::MusicPlayerPreview::Poll::Busy;
    for (int tick = 0; tick < 200 && poll == host::MusicPlayerPreview::Poll::Busy; ++tick) {   // the music's ramp falls over 0x28 frames first
      sound.beginTick();
      poll = preview.poll(2, 0);
      sound.endTick();
    }
    sound.finishBlock();
    std::printf("host_menu_sound preview, player %s: poll %d, %zu banks in set 4, failure \"%s\"\n", refused ? "refused" : "given", static_cast<int>(poll), sound.banksInSet(4), sound.failure().c_str());
    CHECK(poll == host::MusicPlayerPreview::Poll::Ready && sound.failure().empty());
    CHECK(sound.banksInSet(4) == (refused ? 0u : 4u));
  }
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

int main() {
  const int path = pathRun();
  if (path == 77) return 77;
  const int title = titleRun();
  const int logo = logoRun();
  const int results = resultsMusicRun();
  const int failed = failedBlockRun();
  const int dj = djRun();
  const int refused = refusedPlayerRun();
  const int order = previewOrderRun();
  return path != 0 ? path : title != 0 ? title : logo != 0 ? logo : results != 0 ? results : failed != 0 ? failed : dj != 0 ? dj : refused != 0 ? refused : order;
}
