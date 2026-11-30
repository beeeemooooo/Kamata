#include "trail.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "core/byte_io.h"
#include "core/hash.h"

namespace kamata::trail {

namespace {

constexpr char kMagic[4] = {'K', 'T', 'R', 'L'};
constexpr std::uint32_t kVersion = 1;
constexpr std::uint32_t kMaxFieldsPerEntry = 1u << 20;  // sanity bound while reading

std::string hex(std::uint32_t v) {
  char b[16];
  std::snprintf(b, sizeof b, "0x%x", v);
  return b;
}

bool same_position(const Entry& a, const Entry& b) {
  return a.function == b.function && a.kind == b.kind && a.tick == b.tick;
}

}  // namespace

std::string NameMap::field(std::uint32_t id) const {
  const auto it = fields.find(id);
  return it == fields.end() ? "field#" + std::to_string(id) : it->second;
}
std::string NameMap::function(std::uint32_t addr) const {
  const auto it = functions.find(addr);
  return it == functions.end() ? "func_" + hex(addr) : it->second + " (" + hex(addr) + ")";
}

Divergence compare(const Trail& a, const Trail& b) {
  Divergence d;
  std::vector<std::uint32_t> stack;  // walked from trail A; equal to B's before the divergence
  const std::size_t n = a.entries.size() < b.entries.size() ? a.entries.size() : b.entries.size();
  std::size_t i = 0;
  for (; i < n; ++i) {
    const Entry& ea = a.entries[i];
    const Entry& eb = b.entries[i];
    if (!same_position(ea, eb)) {
      d.kind = DivergenceKind::Control;
      d.index = i; d.tick = ea.tick; d.function = ea.function; d.function_b = eb.function;
      d.entry_kind = ea.kind; d.path = stack;
      return d;
    }
    if (ea.fields != eb.fields) {
      d.kind = DivergenceKind::Data;
      d.index = i; d.tick = ea.tick; d.function = ea.function; d.function_b = eb.function;
      d.entry_kind = ea.kind; d.path = stack;
      // Merge by ascending id: the first id that is missing on a side or has another hash.
      std::size_t x = 0, y = 0;
      while (x < ea.fields.size() || y < eb.fields.size()) {
        const bool ha = x < ea.fields.size(), hb = y < eb.fields.size();
        if (ha && hb && ea.fields[x].field == eb.fields[y].field) {
          if (ea.fields[x].hash != eb.fields[y].hash) {
            d.field = ea.fields[x].field; d.field_in_a = d.field_in_b = true;
            d.hash_a = ea.fields[x].hash; d.hash_b = eb.fields[y].hash;
            return d;
          }
          ++x; ++y;
        } else if (ha && (!hb || ea.fields[x].field < eb.fields[y].field)) {
          d.field = ea.fields[x].field; d.field_in_a = true; d.hash_a = ea.fields[x].hash;
          return d;
        } else {
          d.field = eb.fields[y].field; d.field_in_b = true; d.hash_b = eb.fields[y].hash;
          return d;
        }
      }
      return d;  // unreachable: the lists differ
    }
    if (ea.kind == EntryKind::Enter) stack.push_back(ea.function);
    else if (!stack.empty()) stack.pop_back();
  }
  if (a.entries.size() != b.entries.size()) {
    d.kind = DivergenceKind::Length;
    d.index = n; d.path = stack;
    d.a_continues = a.entries.size() > b.entries.size();
    const Entry& next = d.a_continues ? a.entries[n] : b.entries[n];
    d.tick = next.tick; d.function = next.function; d.entry_kind = next.kind;
  }
  return d;
}

std::string describe(const Divergence& d, const NameMap& names) {
  std::ostringstream o;
  auto where = [&] {
    o << "tick " << d.tick << ", entry " << d.index;
    if (!d.path.empty()) {
      o << ", inside";
      for (std::size_t k = 0; k < d.path.size(); ++k) o << (k ? " > " : " ") << names.function(d.path[k]);
    }
  };
  switch (d.kind) {
    case DivergenceKind::None:
      return "trails are equal";
    case DivergenceKind::Control:
      o << "control divergence at ";
      where();
      o << ": A has " << (d.entry_kind == EntryKind::Enter ? "enter " : "exit ") << names.function(d.function)
        << ", B has " << names.function(d.function_b) << " (or another kind or tick)";
      break;
    case DivergenceKind::Data: {
      o << "data divergence in " << names.function(d.function) << " ("
        << (d.entry_kind == EntryKind::Enter ? "on entry" : "on exit") << ") at ";
      where();
      o << "; first differing field " << names.field(d.field);
      char b[96];
      if (d.field_in_a && d.field_in_b)
        std::snprintf(b, sizeof b, ": A %016llx, B %016llx", (unsigned long long)d.hash_a, (unsigned long long)d.hash_b);
      else
        std::snprintf(b, sizeof b, ": only %s has it (%016llx)", d.field_in_a ? "A" : "B",
                      (unsigned long long)(d.field_in_a ? d.hash_a : d.hash_b));
      o << b;
      break;
    }
    case DivergenceKind::Length:
      o << "length divergence at ";
      where();
      o << ": " << (d.a_continues ? "B" : "A") << " ends, " << (d.a_continues ? "A" : "B") << " continues with "
        << (d.entry_kind == EntryKind::Enter ? "enter " : "exit ") << names.function(d.function);
      break;
  }
  return o.str();
}

std::uint64_t digest(const Trail& t) {
  const std::vector<std::uint8_t> bytes = encodeTrail(t);
  return core::fnv1a64(bytes.data(), bytes.size());
}

std::vector<std::uint8_t> encodeTrail(const Trail& t) {
  core::ByteWriter out;
  out.raw({reinterpret_cast<const std::uint8_t*>(kMagic), sizeof kMagic});
  out.u32(kVersion);
  out.u64(t.entries.size());
  for (const Entry& e : t.entries) {
    out.u32(e.function);
    out.u32(e.tick);
    out.u32(static_cast<std::uint32_t>(e.kind));
    out.u32(static_cast<std::uint32_t>(e.fields.size()));
    for (const FieldHash& f : e.fields) {
      out.u32(f.field);
      out.u64(f.hash);
    }
  }
  return out.release();
}

core::Outcome<Trail> decodeTrail(std::span<const std::uint8_t> bytes) {
  using Result = core::Outcome<Trail>;
  core::ByteReader in(bytes);
  const auto magic = in.raw(sizeof kMagic);
  if (!in.ok() || std::string_view(reinterpret_cast<const char*>(magic.data()), magic.size()) != std::string_view(kMagic, sizeof kMagic))
    return Result::failure("not a trail file (bad magic)");
  const std::uint32_t version = in.u32();
  const std::uint64_t count = in.u64();
  if (!in.ok()) return Result::failure("truncated header");
  if (version != kVersion) return Result::failure("unsupported trail version");
  Trail t;
  for (std::uint64_t i = 0; i < count; ++i) {
    Entry e;
    e.function = in.u32();
    e.tick = in.u32();
    const std::uint32_t kind = in.u32();
    const std::uint32_t fieldCount = in.u32();
    if (!in.ok()) return Result::failure("truncated entry");
    if (kind > 1) return Result::failure("bad entry kind");
    if (fieldCount > kMaxFieldsPerEntry) return Result::failure("implausible field count");
    e.kind = static_cast<EntryKind>(kind);
    e.fields.resize(fieldCount);
    for (std::uint32_t k = 0; k < fieldCount; ++k) {
      e.fields[k].field = in.u32();
      e.fields[k].hash = in.u64();
      if (!in.ok()) return Result::failure("truncated field list");
      if (k && e.fields[k].field <= e.fields[k - 1].field) return Result::failure("field ids not strictly ascending");
    }
    t.entries.push_back(std::move(e));
  }
  return Result::success(std::move(t));
}

core::Outcome<NameMap> parseNameMap(std::string_view text) {
  using Result = core::Outcome<NameMap>;
  NameMap names;
  std::istringstream in{std::string(text)};
  std::string line;
  int lineno = 0;
  const auto bad = [&](const std::string& what) { return Result::failure("line " + std::to_string(lineno) + ": " + what); };
  while (std::getline(in, line)) {
    ++lineno;
    const auto hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    std::istringstream ls(line);
    std::string what, id, name;
    if (!(ls >> what)) continue;  // blank
    if (!(ls >> id) || !(ls >> name)) return bad("expected '<field|function> <id> <name>'");
    char* end = nullptr;
    const unsigned long v = std::strtoul(id.c_str(), &end, what == "function" ? 16 : 10);
    if (end == id.c_str() || *end != '\0') return bad("bad number '" + id + "'");
    if (what == "field") names.fields[static_cast<std::uint32_t>(v)] = name;
    else if (what == "function") names.functions[static_cast<std::uint32_t>(v)] = name;
    else return bad("unknown kind '" + what + "'");
  }
  return Result::success(std::move(names));
}

}  // namespace kamata::trail
