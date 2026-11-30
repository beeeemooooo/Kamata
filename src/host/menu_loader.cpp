#include "host/menu_loader.h"

#include <exception>
#include <utility>

namespace kamata::host {

MenuLoader::MenuLoader(const RaceOptions& options, std::string disc, std::string storePath, MenuSound* sound, GpuParts gpuParts)
    : options_(options), disc_(std::move(disc)), storePath_(std::move(storePath)), sound_(sound), gpuParts_(std::move(gpuParts)) {}

MenuLoader::~MenuLoader() {
  stop_.request_stop();
  if (result_.valid()) result_.wait();
}

void MenuLoader::begin() {
  if (started_) return;
  started_ = true;
  result_ = std::async(std::launch::async, [options = options_, disc = disc_, store = storePath_, token = stop_.get_token()]() -> Worked {
    const auto began = std::chrono::steady_clock::now();
    Worked worked;
    try {
      worked.setup = makeMenuSetup(options, disc, store, token);
    } catch (const std::exception& e) {   // reaches the flow as the setup's failure, not as an exception in a tick
      worked.setup = core::Outcome<std::unique_ptr<MenuSetup>>::failure(std::string("the menus' setup: ") + e.what());
    }
    worked.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    return worked;
  });
}

void MenuLoader::ask() {
  begin();
  if (!asked_) asked_ = std::chrono::steady_clock::now();
}

core::Outcome<const MenuParts*> MenuLoader::poll() {
  ask();
  if (!failure_.empty()) return core::Outcome<const MenuParts*>::failure(failure_);
  if (parts_) return core::Outcome<const MenuParts*>::success(&*parts_);
  if (result_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return core::Outcome<const MenuParts*>::success(nullptr);
  return arrive();
}

core::Outcome<const MenuParts*> MenuLoader::finish() {
  ask();
  if (!failure_.empty()) return core::Outcome<const MenuParts*>::failure(failure_);
  if (parts_) return core::Outcome<const MenuParts*>::success(&*parts_);
  return arrive();
}

core::Outcome<const MenuParts*> MenuLoader::arrive() {
  using Result = core::Outcome<const MenuParts*>;
  Worked worked = result_.get();   // the future is consumed here, once: what follows is kept in `setup_`, `parts_` or `failure_`
  loadSeconds_ = worked.seconds;
  entryWaitSeconds_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - *asked_).count();
  auto made = std::move(worked.setup);
  if (!made.ok()) {
    failure_ = made.error;
    return Result::failure(failure_);
  }
  setup_ = std::move(made.value);
  const core::Outcome<const MenuCarGate*> gate = gpuParts_ ? gpuParts_(*setup_) : core::Outcome<const MenuCarGate*>::success(nullptr);
  if (!gate.ok()) {
    failure_ = gate.error;
    return Result::failure(failure_);
  }
  const MenuData& data = *setup_->data;
  parts_.emplace(MenuParts{.tables = *data.tables,
                           .layers = *data.layers,
                           .pauseLayers = *data.pauseLayers,
                           .colours = data.art.colours.words,
                           .record = setup_->record,
                           .recordLoaded = setup_->recordLoaded,
                           .browse = options_.browse,
                           .screen = options_.menuScreen,
                           .store = setup_->store.get(),
                           .sound = sound_,
                           .textBank = data.textBank.get(),
                           .logStates = options_.logStates,
                           .readEntry = load::archiveEntryReader(*data.game),
                           .carGate = gate.value,
                           .turntableFrames = data.turntableFrames.get()});   // K8 G2: the garage's car loads wait for the painter's set
  return Result::success(&*parts_);
}

}  // namespace kamata::host
