// The text script of `kamatatool sound-render` (tools/kamatatool/commands/sound_script.h): a valid script, the default length, and every kind of error.
#include <cstdio>
#include <string>

#include "audio/command.h"
#include "check.h"
#include "commands/sound_script.h"

using namespace kamata;
using namespace kamata::tool;

int g_failures = 0;

namespace {

bool refused(const std::string& text, const std::string& saying) {
  const auto script = parseSoundScript(text);
  return !script.ok() && script.error.find(saying) != std::string::npos;
}

void readsAScript() {
  const auto script = parseSoundScript(
      "# a comment\n"
      "ticks 10\n"
      "tick 0 start voice=3 bank=909 sample=2 pitch=0x0800 left=100 right=-5 words=0x80ff:0x5fc9 # trailing\n"
      "tick 0 master left=0x3fff right=0x1000\n"
      "tick 4 change voice=3 note=0x3c40 centre=0x3c00 left=7\n"
      "tick 5 release voice=3\n"
      "tick 6 stop voice=3\n"
      "tick 6 reverb mode=2 left=1 right=2\n");
  CHECK(script.ok());
  if (!script.ok()) return;
  CHECK(script.value.ticks == 10 && script.value.banks.size() == 1 && script.value.banks.count(909) == 1);
  const auto& first = script.value.commandsByTick.at(0);
  CHECK(first.size() == 2);
  const auto* start = std::get_if<audio::StartVoice>(&first[0]);
  CHECK((start != nullptr && start->voice == 3 && start->sample == core::SampleRef{909, 2} && start->left == 100 && start->right == -5));
  CHECK(start != nullptr && std::get<audio::PitchRatio>(start->pitch).value == 0x800);
  // words= is the tone's two words: attack rate 0, exponential attack, decay 15, sustain level 15, a falling sustain of rate 127, release rate 9.
  CHECK(start != nullptr && start->envelope.attackCurve == core::EnvelopeCurve::Exponential && start->envelope.decayRate == 15 && start->envelope.sustainRate == 127 &&
        start->envelope.sustainDirection == core::EnvelopeDirection::Fall && start->envelope.releaseRate == 9);
  const auto* change = std::get_if<audio::ChangeVoice>(&script.value.commandsByTick.at(4)[0]);
  CHECK((change != nullptr && change->pitch && std::get<audio::PitchNote>(*change->pitch) == audio::PitchNote{0x3c, 0x40, 0x3c, 0x00} && change->left == 7 && !change->right));
  CHECK(script.value.commandsByTick.at(6).size() == 2);
}

void defaultsTheLengthAndTheEnvelope() {
  const auto script = parseSoundScript("tick 3 start voice=0 bank=1 sample=0\n");
  CHECK(script.ok() && script.value.ticks == 63);  // the last command's tick and 60 more
  const auto* start = std::get_if<audio::StartVoice>(&script.value.commandsByTick.at(3)[0]);
  CHECK(start != nullptr && std::get<audio::PitchRatio>(start->pitch).value == 0x1000 && start->left == audio::kFullLevel && start->envelope.sustainLevel == 15 && start->envelope.attackRate == 0);
  const auto empty = parseSoundScript("# nothing\n");
  CHECK(empty.ok() && empty.value.ticks == 0);
}

void refusesWhatItDoesNotUnderstand() {
  CHECK(refused("tick 0 whistle voice=0\n", "line 1: unknown command whistle"));
  CHECK(refused("tick 0 start voice=0 bank=1 sample=0 loudness=3\n", "unknown key loudness"));
  CHECK(refused("tick 0 start voice=0 bank=1\n", "missing sample"));
  CHECK(refused("tick 0 start voice=0 bank=1 sample=\n", "sample= is not a number"));
  CHECK(refused("tick 0 start voice=48 bank=1 sample=0\n", "voice=48 is not a number from 0 to 47"));
  CHECK(refused("tick 0 start voice=0 bank=1 sample=0 attack=128\n", "attack=128"));
  CHECK(refused("# fine\ntick 0 stop voice=1 voice=2\n", "line 2: `voice` is given twice"));
  CHECK(refused("tick 0 start voice=0 bank=1 sample=0 note=0x3c00 centre=0x3c00 pitch=0x1000\n", "pitch and note together"));
  CHECK(refused("tick 0 start voice=0 bank=1 sample=0 note=0x3c00\n", "missing centre"));
  CHECK(refused("tick x stop voice=1\n", "the tick is not a number"));
  CHECK(refused("tick 0 stop voice\n", "is not key=value"));
  CHECK(refused("ticks\n", "ticks needs one number"));
  CHECK(refused("tick 0 start voice=0 bank=1 sample=0 words=0x80ff\n", "first:second"));
}

void readsTheReverbAndStreamCommands() {
  const auto script = parseSoundScript(
      "tick 0 reverb mode=3 left=0x1000 right=0x800 half=1\n"
      "tick 7 reverb left=0x7fff right=-0x8000\n"
      "tick 0 voicereverb voice=4 on=1\n"
      "tick 1 stream slot=2 entry=5 channels=4 pair=1 pitch=0x1000 left=100 right=-100 reverb=1\n"
      "tick 2 stream slot=0 entry=9\n"
      "tick 3 streamlevel slot=2 left=7 right=8\n"
      "tick 4 streamstop slot=2\n");
  CHECK(script.ok());
  if (!script.ok()) return;
  const auto& zero = script.value.commandsByTick.at(0);
  CHECK((std::get<audio::SetReverb>(zero[0]) == audio::SetReverb{3, 0x1000, 0x800, 1}));
  CHECK((std::get<audio::SetReverb>(script.value.commandsByTick.at(7)[0]) == audio::SetReverb{std::nullopt, 0x7FFF, -0x8000, 0}));   // depths only: no mode, the full range of a depth
  CHECK((std::get<audio::SetVoiceReverb>(zero[1]) == audio::SetVoiceReverb{4, true}));
  CHECK((std::get<audio::StartStream>(script.value.commandsByTick.at(1)[0]) == audio::StartStream{2, 5, 4, 1, audio::PitchRatio{0x1000}, 100, -100, true}));
  // A stream with only its slot and entry takes the game's pitch, full levels and two channels.
  CHECK((std::get<audio::StartStream>(script.value.commandsByTick.at(2)[0]) == audio::StartStream{0, 9, 2, 0, audio::PitchRatio{audio::kStreamPitch}, audio::kFullLevel, audio::kFullLevel, false}));
  CHECK((std::get<audio::SetStreamLevel>(script.value.commandsByTick.at(3)[0]) == audio::SetStreamLevel{2, 7, 8}));
  CHECK((std::get<audio::StopStream>(script.value.commandsByTick.at(4)[0]) == audio::StopStream{2}));
  CHECK(refused("tick 0 stream entry=5\n", "missing slot"));
  CHECK(refused("tick 0 voicereverb voice=0 on=2\n", "on=2 is not a number"));
}

}  // namespace

int main() {
  readsAScript();
  readsTheReverbAndStreamCommands();
  defaultsTheLengthAndTheEnvelope();
  refusesWhatItDoesNotUnderstand();
  if (g_failures != 0) std::printf("%d checks failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
