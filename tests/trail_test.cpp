// Tests of the V2 trail comparer on synthetic traces. With --emit <dir> it
// writes sample files for the CLI test (tests/trail_cli.cmake).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "trail/trail.h"
#include "check.h"

using namespace kamata::trail;

int g_failures = 0;

// A walk shaped like the update tree: root -> car update -> (physics, ai),
// at two ticks. Field ids: 1 pos, 2 vel, 3 steer, 4 lap.
enum : std::uint32_t { kRoot = 0x2045E8, kCar = 0x204488, kPhys = 0x204C28, kAi = 0x207268 };
enum : std::uint32_t { kPos = 1, kVel = 2, kSteer = 3, kLap = 4 };

static Entry enter(std::uint32_t fn, std::uint32_t tick) { return Entry{fn, tick, EntryKind::Enter, {}}; }
static Entry leave(std::uint32_t fn, std::uint32_t tick, std::vector<FieldHash> f = {}) {
  return Entry{fn, tick, EntryKind::Exit, std::move(f)};
}

static Trail walk(std::uint64_t pos_hash, std::uint64_t steer_hash) {
  Trail t;
  for (std::uint32_t tick = 0; tick < 2; ++tick) {
    t.entries.push_back(enter(kRoot, tick));
    t.entries.push_back(enter(kCar, tick));
    t.entries.push_back(enter(kPhys, tick));
    t.entries.push_back(leave(kPhys, tick, {{kPos, pos_hash + tick}, {kVel, 20 + tick}}));
    t.entries.push_back(enter(kAi, tick));
    t.entries.push_back(leave(kAi, tick, {{kSteer, steer_hash + tick}}));
    t.entries.push_back(leave(kCar, tick, {{kLap, 1}}));
    t.entries.push_back(leave(kRoot, tick));
  }
  return t;
}

static NameMap names() {
  NameMap n;
  n.fields = {{kPos, "cars[0].pos"}, {kVel, "cars[0].vel"}, {kSteer, "cars[0].steer"}, {kLap, "cars[0].lap"}};
  n.functions = {{kRoot, "UpdateRace"}, {kCar, "UpdateCar"}, {kPhys, "CarPhysics"}, {kAi, "CarAi"}};
  return n;
}

static void test_equal() {
  const Trail a = walk(100, 200), b = walk(100, 200);
  const Divergence d = compare(a, b);
  CHECK(d.kind == DivergenceKind::None);
  CHECK(digest(a) == digest(b));
  CHECK(compare(Trail{}, Trail{}).kind == DivergenceKind::None);
}

static void test_data() {
  // Position differs on the exit of CarPhysics at tick 1 (and only there).
  Trail a = walk(100, 200), b = a;
  b.entries[8 + 3].fields[0].hash ^= 0xFF;
  Divergence d = compare(a, b);
  CHECK(d.kind == DivergenceKind::Data);
  CHECK(d.index == 11 && d.tick == 1 && d.function == kPhys && d.entry_kind == EntryKind::Exit);
  CHECK(d.field == kPos && d.field_in_a && d.field_in_b && d.hash_a != d.hash_b);
  CHECK((d.path == std::vector<std::uint32_t>{kRoot, kCar, kPhys}));
  CHECK(digest(a) != digest(b));
  const std::string text = describe(d, names());
  CHECK(text.find("CarPhysics") != std::string::npos);
  CHECK(text.find("cars[0].pos") != std::string::npos);
  CHECK(text.find("UpdateRace") != std::string::npos && text.find("UpdateCar") != std::string::npos);
  CHECK(text.find("tick 1") != std::string::npos);

  // Two fields differ in one entry: the lower id is named.
  Trail c = a;
  c.entries[3].fields[0].hash ^= 1;  // pos, tick 0
  c.entries[3].fields[1].hash ^= 1;  // vel, tick 0
  d = compare(a, c);
  CHECK(d.kind == DivergenceKind::Data && d.index == 3 && d.field == kPos);

  // A later field only.
  Trail e = a;
  e.entries[3].fields[1].hash ^= 1;
  d = compare(a, e);
  CHECK(d.field == kVel);

  // A field present on one side only.
  Trail f = a;
  f.entries[3].fields.pop_back();  // B lacks vel
  d = compare(a, f);
  CHECK(d.kind == DivergenceKind::Data && d.field == kVel && d.field_in_a && !d.field_in_b);
  d = compare(f, a);
  CHECK(d.field == kVel && !d.field_in_a && d.field_in_b);
  CHECK(describe(d, names()).find("only B has it") != std::string::npos);

  // The first differing entry wins over a later one.
  Trail g = a;
  g.entries[3].fields[0].hash ^= 1;
  g.entries[11].fields[0].hash ^= 1;
  CHECK(compare(a, g).index == 3);
}

static void test_control() {
  // Same length, a different function in the middle (the AI ran, physics did not).
  Trail a = walk(100, 200), b = a;
  b.entries[2].function = kAi;
  Divergence d = compare(a, b);
  CHECK(d.kind == DivergenceKind::Control);
  CHECK(d.index == 2 && d.function == kPhys && d.function_b == kAi);
  CHECK((d.path == std::vector<std::uint32_t>{kRoot, kCar}));
  CHECK(describe(d, names()).find("control divergence") != std::string::npos);

  // Same function, other kind (exit where an enter was expected).
  Trail c = a;
  c.entries[4].kind = EntryKind::Exit;
  CHECK(compare(a, c).kind == DivergenceKind::Control && compare(a, c).index == 4);

  // Same function and kind at another tick.
  Trail e = a;
  e.entries[5].tick = 7;
  d = compare(a, e);
  CHECK(d.kind == DivergenceKind::Control && d.index == 5);

  // Control wins over a data difference at the same entry.
  Trail f = a;
  f.entries[3].function = kAi;
  f.entries[3].fields[0].hash ^= 1;
  CHECK(compare(a, f).kind == DivergenceKind::Control);
}

static void test_length() {
  const Trail a = walk(100, 200);
  Trail shorter = a;
  shorter.entries.resize(10);
  Divergence d = compare(a, shorter);
  CHECK(d.kind == DivergenceKind::Length && d.a_continues && d.index == 10);
  CHECK(d.function == a.entries[10].function && d.tick == a.entries[10].tick);
  d = compare(shorter, a);
  CHECK(d.kind == DivergenceKind::Length && !d.a_continues);
  CHECK(describe(d, names()).find("A ends") != std::string::npos);
  d = compare(Trail{}, a);
  CHECK(d.kind == DivergenceKind::Length && d.index == 0 && d.path.empty());
  // A difference inside the common prefix is reported before the length.
  Trail h = shorter;
  h.entries[3].fields[0].hash ^= 1;
  CHECK(compare(a, h).kind == DivergenceKind::Data);
}

static void test_files() {
  const Trail a = walk(100, 200);
  const std::vector<std::uint8_t> good = encodeTrail(a);
  const auto back = decodeTrail(good);
  CHECK(back.ok());
  CHECK(compare(a, back.value).kind == DivergenceKind::None && digest(a) == digest(back.value));

  // Corrupt inputs are refused with a message, never trusted.
  const auto reads = [](const std::vector<std::uint8_t>& bytes) { return decodeTrail(bytes).ok(); };
  CHECK(reads(good));
  CHECK(!reads({}));
  std::vector<std::uint8_t> bad_magic = good;
  bad_magic[0] = 'X';
  CHECK(!reads(bad_magic));
  CHECK(decodeTrail(bad_magic).error.find("magic") != std::string::npos);
  CHECK(!reads(std::vector<std::uint8_t>(good.begin(), good.end() - 3)));
  std::vector<std::uint8_t> bad_version = good;
  bad_version[4] = 9;
  CHECK(!reads(bad_version));
  std::vector<std::uint8_t> bad_kind = good;
  bad_kind[16 + 8] = 5;  // header 16 bytes, then function, tick, kind
  CHECK(!reads(bad_kind));

  // Names.
  const auto named = parseNameMap("# comment\nfield 1 cars[0].pos\nfunction 204c28 CarPhysics  # trailing\n\n");
  CHECK(named.ok());
  const NameMap& n = named.value;
  CHECK(n.field(1) == "cars[0].pos" && n.field(9) == "field#9");
  CHECK(n.function(0x204C28) == "CarPhysics (0x204c28)" && n.function(0x1234) == "func_0x1234");
  const auto bad = parseNameMap("field x name\n");
  CHECK(!bad.ok() && bad.error.find("line 1") != std::string::npos);
  CHECK(!parseNameMap("wibble 1 name\n").ok());
}

static void emit(const std::string& dir) {
  auto save = [&](const char* name, const Trail& t) {
    const std::vector<std::uint8_t> bytes = encodeTrail(t);
    std::ofstream f(dir + "/" + name, std::ios::binary);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  };
  Trail a = walk(100, 200), b = a;
  b.entries[8 + 3].fields[0].hash ^= 0xFF;
  save("a.ktrl", a); save("a_copy.ktrl", a); save("b.ktrl", b);
  std::ofstream m(dir + "/names.txt");
  m << "field 1 cars[0].pos\nfunction 204c28 CarPhysics\n";
}

int main(int argc, char** argv) {
  if (argc == 3 && std::strcmp(argv[1], "--emit") == 0) { emit(argv[2]); return 0; }
  test_equal();
  test_data();
  test_control();
  test_length();
  test_files();
  if (g_failures) { std::printf("%d check(s) failed\n", g_failures); return 1; }
  std::printf("trail tests passed\n");
  return 0;
}
