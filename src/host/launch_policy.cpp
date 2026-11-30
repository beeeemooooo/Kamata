#include "host/launch_policy.h"

#include "host/path_text.h"
#include "host/prepared_race.h"

namespace kamata::host {

LaunchPolicy launchPolicyOf(const RaceOptions& options, bool droppedChd) {
  const bool byHand = options.playedByHand();
  LaunchPolicy policy;
  policy.windowed = !options.headless && !options.deterministic;
  policy.createSettings = byHand || (droppedChd && policy.windowed);
  policy.repairBadSettings = byHand;
  policy.showDialogs = byHand;
  policy.playerFiles = byHand;
  return policy;
}

DiscRequest discRequestOf(const RaceOptions& options, const LaunchPolicy& policy, const std::filesystem::path& root, const std::string& iniDisc, const std::string& droppedChd) {
  DiscRequest request;
  request.named = std::filesystem::path(discPath(options));   // in the narrow form the rest of the program reads it
  request.windowed = policy.windowed;
  request.mayAsk = policy.showDialogs;
  request.root = root;
  request.iniDisc = iniDisc;
  if (!droppedChd.empty()) request.droppedChd = pathFromUtf8(droppedChd);
  return request;
}

}  // namespace kamata::host
