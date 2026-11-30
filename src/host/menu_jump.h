#pragma once
// The menus' jumps (`kamata --menus --shot T --shots ... --jump <name>`): a menus' picture reached with no race. One table of names drives the command line's parser, its refusal text and its usage line; the
// shot dispatches each jump to its own driver (`resultsSceneOf`, host/results_scene.h: the results' award scenes; `turntablePhaseOf`, host/turntable_jump.h: the status report's turntable). No view or
// results types here: options.h includes it.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace kamata::host {

enum class MenuJump : std::uint8_t { Standings, Duel, DuelFifth, DuelLost, EatIt, Trial99, TurntableCar, TurntableEngine };

struct MenuJumpName {
  std::string_view name;
  MenuJump jump;
};

inline constexpr std::array<MenuJumpName, 8> kMenuJumps = {{
    {"standings", MenuJump::Standings},                  // the Grand Prix's points page of a won final round
    {"duel", MenuJump::Duel},                            // the Duel's winner page and medal
    {"duel-fifth", MenuJump::DuelFifth},                 // the same against the fifth opponent (its class's medal)
    {"duel-lost", MenuJump::DuelLost},                   // the Duel's page of a lost race (second place, played to its end)
    {"eat-it", MenuJump::EatIt},                         // the Eat It trophy
    {"trial99", MenuJump::Trial99},                      // the 99 Trial's hundred-lap trophy
    {"turntable", MenuJump::TurntableCar},               // the status report's turntable, car 0, at the --shots car frames
    {"turntable-engine", MenuJump::TurntableEngine},     // the same, engine 0, at the --shots engine frames
}};

// The jump a `--jump` value names, or nothing.
constexpr std::optional<MenuJump> menuJumpNamed(std::string_view name) {
  for (const MenuJumpName& entry : kMenuJumps) {
    if (entry.name == name) return entry.jump;
  }
  return std::nullopt;
}

// The names joined by `separator` (the usage line's "a|b|c", the refusal's "a, b, c").
inline std::string menuJumpNames(std::string_view separator) {
  std::string out;
  for (const MenuJumpName& entry : kMenuJumps) {
    if (!out.empty()) out += separator;
    out += entry.name;
  }
  return out;
}

}  // namespace kamata::host
