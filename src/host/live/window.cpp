#include "host/live/window.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "host/gamepad_mapping.h"
#include "host/rumble_sender.h"

namespace kamata::host::live {

namespace {

// How long the platform keeps a rumble going: as long as it lets (SDL clamps it to 65.5 s). The motors are stopped by a zero pair that is sent (`RumbleSender`), not by this running out, and an
// unchanged pair is never said again: Fukami's note is that re-sending the same level pulsed on the Steam Deck, and a call costs about 1.8 ms there under Proton. A level that no tick changes for
// 65 s (the large motor's changes nearly every tick while the car moves, the small one's lasts 30 ticks at most) would lapse.
constexpr Uint32 kRumbleDurationMs = 0xFFFF;

// The first player's gamepad as the sender's thread reaches it. SDL says SDL_RumbleGamepad is safe from any thread, but not that the gamepad outlives the call: the handle is opened and closed on the
// main thread, which `use`s null (that waits for a call in flight) before it closes the handle, so the thread never has a closed one.
class FirstGamepadMotors final : public RumbleDevice {
 public:
  void use(SDL_Gamepad* pad) {
    const std::lock_guard<std::mutex> lock(mutex_);
    pad_ = pad;
  }
  void send(const RumbleLevels& levels) override {
    const std::lock_guard<std::mutex> lock(mutex_);
    // The large motor is the low-frequency one. The small motor of the original's is on or off; the platform's is a level: on is its full.
    if (pad_ != nullptr) SDL_RumbleGamepad(pad_, static_cast<Uint16>(levels.large * 257u), levels.small != 0 ? 0xFFFF : 0, kRumbleDurationMs);   // false when the controller cannot: the race plays on
  }

 private:
  std::mutex mutex_;
  SDL_Gamepad* pad_ = nullptr;
};

DisplayModeValue valueOf(const SDL_DisplayMode* mode) {
  DisplayModeValue value;
  if (mode != nullptr) value = {mode->w, mode->h, mode->refresh_rate, mode->pixel_density};
  return value;
}

// What the window's display says now, read from SDL: the display is the window's at the time of the read.
class SdlDisplayReads final : public DisplayReads {
 public:
  explicit SdlDisplayReads(SDL_Window* window) : window_(window) {}
  float windowScale() const override { return SDL_GetWindowDisplayScale(window_); }
  float contentScale() const override { return SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window_)); }
  DisplayModeValue currentMode() const override { return valueOf(SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_))); }
  DisplayModeValue desktopMode() const override { return valueOf(SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window_))); }

 private:
  SDL_Window* window_;
};

}  // namespace

struct Window::Impl {
  SDL_Window* window = nullptr;
  std::array<SDL_Gamepad*, 2> pads{};   // the first gamepad plugged in is the first player's, the second the second player's (K6 H1b); a gamepad pulled out gives its place to the next one plugged in
  bool videoStarted = false;
  RumbleLevels wanted;     // what the race last asked for
  SDL_Gamepad* boundPad = nullptr;      // the gamepad `motors` has now
  FirstGamepadMotors motors;           // the first gamepad, for the sender's thread
  RumbleSender sender{motors};          // makes the platform calls, off the tick; after `motors`, which it uses
  PadLayout padLayout = kDefaultPadLayout;   // the gamepads' layout (`setPadLayout`)
  bool enterSwallowed = false;   // Enter switched full screen (Alt+Enter): it is not Start until it is released, whenever Alt is released
  std::unique_ptr<SdlDisplayReads> displayReads;       // made with the window
  std::unique_ptr<DisplayEventFilter> displayFilter;   // what the window's display said last, to tell a repeat from a change; reads through `displayReads`
  std::vector<DisplayEvent> displayEvents;   // seen by `pump`, taken by `takeDisplayEvents`
  int windowedWidth = 0, windowedHeight = 0;   // a window made full screen: the size it takes, centred, the first time it is switched to a window (then zero)
};

core::Outcome<std::unique_ptr<Window>> Window::create(const char* title, std::uint32_t width, std::uint32_t height, bool fullScreen) {
  using Result = core::Outcome<std::unique_ptr<Window>>;
  std::unique_ptr<Window> out(new Window());
  out->impl_ = std::make_unique<Impl>();
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return Result::failure(std::string("SDL could not start its video and gamepad systems: ") + SDL_GetError());
  out->impl_->videoStarted = true;
  // Full screen is SDL's borderless one at the desktop's mode (no fullscreen mode is set). The window is made at the desktop's size, so that the swap chain and the first pictures are made for it (a hidden window takes its
  // full-screen size only when shown), and `width` x `height`, centred, is the size it takes the first time it is switched to a window (`pump`).
  int madeWidth = static_cast<int>(width), madeHeight = static_cast<int>(height);
  if (fullScreen) {
    if (const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay()); desktop != nullptr && desktop->w > 0 && desktop->h > 0) {
      madeWidth = desktop->w;
      madeHeight = desktop->h;
    }
    out->impl_->windowedWidth = static_cast<int>(width);
    out->impl_->windowedHeight = static_cast<int>(height);
  }
  out->impl_->window = SDL_CreateWindow(title, madeWidth, madeHeight, SDL_WINDOW_HIDDEN | (fullScreen ? SDL_WINDOW_FULLSCREEN : 0));
  if (out->impl_->window == nullptr) return Result::failure(std::string("SDL could not make the window: ") + SDL_GetError());
  if (fullScreen) SDL_HideCursor();
  out->impl_->displayReads = std::make_unique<SdlDisplayReads>(out->impl_->window);
  out->impl_->displayFilter = std::make_unique<DisplayEventFilter>(*out->impl_->displayReads);   // seeded with the display as it is at the start: SDL's events at the window's creation that repeat it are not changes
  return Result::success(std::move(out));
}

Window::~Window() {
  if (!impl_) return;
  impl_->sender.stop();   // the motors are at zero before the gamepad is closed (they would keep their last level: nothing makes them lapse)
  for (SDL_Gamepad* pad : impl_->pads)
    if (pad != nullptr) SDL_CloseGamepad(pad);
  if (impl_->window != nullptr) SDL_DestroyWindow(impl_->window);
  if (impl_->videoStarted) SDL_Quit();
}

// Shown and given the focus: the launch window (launch_splash.h) held it until now, and when it closes the system would pass it to whatever window is next, often another program's.
void Window::show() {
  SDL_ShowWindow(impl_->window);
  SDL_RaiseWindow(impl_->window);
}

std::uint32_t Window::width() const {
  int w = 0, h = 0;
  SDL_GetWindowSizeInPixels(impl_->window, &w, &h);
  return static_cast<std::uint32_t>(w);
}

std::uint32_t Window::height() const {
  int w = 0, h = 0;
  SDL_GetWindowSizeInPixels(impl_->window, &w, &h);
  return static_cast<std::uint32_t>(h);
}

void Window::resize(std::uint32_t width, std::uint32_t height) {
  SDL_SetWindowSize(impl_->window, static_cast<int>(width), static_cast<int>(height));
  SDL_SyncWindow(impl_->window);
}

bool Window::hasFocus() const { return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_INPUT_FOCUS) != 0; }

void* Window::nativeHandle() const { return SDL_GetPointerProperty(SDL_GetWindowProperties(impl_->window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr); }

// Opens the gamepads in the free places: `added` (a device that was just plugged in) first, then the others still plugged in that no place holds. A place is the first or the second player's.
void Window::fillGamepadPlaces(std::uint32_t added) {
  const auto held = [&](SDL_JoystickID id) {
    return std::any_of(impl_->pads.begin(), impl_->pads.end(), [&](SDL_Gamepad* pad) { return pad != nullptr && SDL_GetGamepadID(pad) == id; });
  };
  const auto open = [&](SDL_JoystickID id) {
    if (id == 0 || held(id)) return;
    for (SDL_Gamepad*& place : impl_->pads) {
      if (place == nullptr) {
        place = SDL_OpenGamepad(id);
        return;
      }
    }
  };
  open(added);
  int count = 0;
  SDL_JoystickID* all = SDL_GetGamepads(&count);
  for (int i = 0; all != nullptr && i < count; ++i) open(all[i]);
  SDL_free(all);
  bindRumblePad();
}

// The sender's thread reaches the first player's gamepad only through `motors`; a controller newly in that place is at rest, so what the race wants is sent to it again.
void Window::bindRumblePad() {
  SDL_Gamepad* first = impl_->pads[0];
  if (first == impl_->boundPad) return;
  impl_->boundPad = first;
  impl_->motors.use(first);
  impl_->sender.forget();
}

void Window::switchFullScreen() {
  const bool toWindow = (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_FULLSCREEN) != 0;
  SDL_SetWindowFullscreen(impl_->window, !toWindow);
  SDL_SyncWindow(impl_->window);   // the system has made the change before the window is placed
  if (toWindow && impl_->windowedWidth > 0) {   // made full screen: it has no window's size or place of its own yet
    SDL_SetWindowSize(impl_->window, impl_->windowedWidth, impl_->windowedHeight);
    SDL_SetWindowPosition(impl_->window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_SyncWindow(impl_->window);
    impl_->windowedWidth = impl_->windowedHeight = 0;
  }
}

// The events that say the display under the window changed, in `Window::pump`. A display event of another display than the window's is not the window's business (a second monitor changing its mode
// while the game is on the first). An event that repeats what the display already was (SDL sends scale and mode events at a window's creation and first sync) is no change: `DisplayEventFilter` compares
// it with the last known value.
static std::optional<DisplayEvent> displayEventOf(const SDL_Event& event, SDL_Window* window, DisplayEventFilter& filter) {
  const auto ours = [&](SDL_DisplayID display) { return display == SDL_GetDisplayForWindow(window); };
  switch (event.type) {
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED: return filter.movedToOtherDisplay();
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: return filter.windowScaleEvent();
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED: return ours(event.display.displayID) ? filter.currentModeEvent() : std::nullopt;
    case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED: return ours(event.display.displayID) ? filter.desktopModeEvent() : std::nullopt;
    case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED: return ours(event.display.displayID) ? filter.contentScaleEvent() : std::nullopt;
    default: return std::nullopt;
  }
}

std::vector<DisplayEvent> Window::takeDisplayEvents() { return std::exchange(impl_->displayEvents, {}); }

bool Window::pump(bool escapeQuits) {
  bool running = true;
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) running = false;
    if (escapeQuits && event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) running = false;
    // Alt+Enter or F11 switches between full screen and a window; the run follows the new size as it follows a resize (the swap chain and the recorders are made again).
    const bool enter = (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) && (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER);
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && (event.key.key == SDLK_F11 || (enter && (event.key.mod & SDL_KMOD_ALT) != 0))) {
      if (enter) impl_->enterSwallowed = true;
      switchFullScreen();
    }
    if (event.type == SDL_EVENT_KEY_UP && enter) impl_->enterSwallowed = false;
    if (event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN) SDL_HideCursor();   // no pointer over the game in full screen
    if (event.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) SDL_ShowCursor();
    if (const auto display = displayEventOf(event, impl_->window, *impl_->displayFilter)) impl_->displayEvents.push_back(*display);
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) applyRumble();   // the focus is looked at in one place
    if (event.type == SDL_EVENT_GAMEPAD_ADDED) fillGamepadPlaces(event.gdevice.which);
    if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
      for (SDL_Gamepad*& pad : impl_->pads) {
        if (pad == nullptr || SDL_GetGamepadID(pad) != event.gdevice.which) continue;
        if (&pad == &impl_->pads[0]) {   // the rumble is the first player's: the sender's thread lets go of the handle (waiting for a call in flight) before it is closed
          impl_->boundPad = nullptr;
          impl_->motors.use(nullptr);
        }
        SDL_CloseGamepad(pad);
        pad = nullptr;
      }
      fillGamepadPlaces(0);   // another one still plugged in takes the place
    }
  }
  return running;
}

namespace {

constexpr std::uint8_t kFullPressure = 0xFF;   // a key held is a pedal fully pressed

// A gamepad's report this tick as `gamepad_mapping.h` takes it (what the game's pad makes of it is decided there).
GamepadReading readingOf(SDL_Gamepad* pad) {
  const auto button = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(pad, b); };
  GamepadReading r;
  r.dpadLeft = button(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
  r.dpadRight = button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
  r.dpadUp = button(SDL_GAMEPAD_BUTTON_DPAD_UP);
  r.dpadDown = button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
  r.south = button(SDL_GAMEPAD_BUTTON_SOUTH);
  r.east = button(SDL_GAMEPAD_BUTTON_EAST);
  r.west = button(SDL_GAMEPAD_BUTTON_WEST);
  r.north = button(SDL_GAMEPAD_BUTTON_NORTH);
  r.start = button(SDL_GAMEPAD_BUTTON_START);
  r.leftShoulder = button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
  r.rightShoulder = button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
  r.leftX = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
  r.leftY = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
  r.leftTrigger = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
  r.rightTrigger = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
  return r;
}

}  // namespace

void Window::setPadLayout(PadLayout layout) { impl_->padLayout = layout; }

ControlState Window::controls() const {
  ControlState state;
  const bool* keys = SDL_GetKeyboardState(nullptr);
  state.left = keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A];
  state.right = keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D];
  state.up = keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W];
  state.down = keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S];
  state.throttle = state.up ? kFullPressure : 0;   // the keyboard's accelerator and brake are the up and down keys
  state.brake = state.down ? kFullPressure : 0;
  // Alt+Enter switches full screen (`pump`): it is not Start, neither while Alt is held nor while the Enter that switched is held after Alt is released.
  const bool alt = keys[SDL_SCANCODE_LALT] || keys[SDL_SCANCODE_RALT];
  state.start = (!alt && !impl_->enterSwallowed && (keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER])) || keys[SDL_SCANCODE_SPACE];
  state.confirm = state.start;
  state.escape = keys[SDL_SCANCODE_ESCAPE];
  state.back = state.escape;
  state.l1 = keys[SDL_SCANCODE_Q];   // gear down
  state.r1 = keys[SDL_SCANCODE_E];   // gear up
  state.triangle = keys[SDL_SCANCODE_V];   // the view
  state.lookBack = keys[SDL_SCANCODE_C];
  state.square = keys[SDL_SCANCODE_X];   // the menus' Square
  state.devWin = keys[SDL_SCANCODE_F9];   // the developer's win key (`--dev-win-key`: host/race_stage.h)
  state.browser = {keys[SDL_SCANCODE_F1], keys[SDL_SCANCODE_F2], keys[SDL_SCANCODE_F3], keys[SDL_SCANCODE_F4], keys[SDL_SCANCODE_F5]};   // the screen browser's keys (a developer's mode)
  // The second player of a two-player race: the keyboard's second half (I J K L, U and O the gears, P Start, N the look-back) and, when a second gamepad is plugged in, that gamepad (a key or a button either way).
  SecondPad& second = state.second;
  second.left = keys[SDL_SCANCODE_J];
  second.right = keys[SDL_SCANCODE_L];
  second.up = keys[SDL_SCANCODE_I];
  second.down = keys[SDL_SCANCODE_K];
  second.accelerate = second.up;
  second.brake = second.down;
  second.start = keys[SDL_SCANCODE_P];
  second.confirm = second.start;
  second.l1 = keys[SDL_SCANCODE_U];
  second.r1 = keys[SDL_SCANCODE_O];
  second.lookBack = keys[SDL_SCANCODE_N];
  if (SDL_Gamepad* pad = impl_->pads[1]) applySecondGamepad(readingOf(pad), impl_->padLayout, second);
  if (SDL_Gamepad* pad = impl_->pads[0]) applyFirstGamepad(readingOf(pad), impl_->padLayout, state);   // the player's layout (gamepad_mapping.h): by default the game's, L2 and R2 the look back
  return state;
}

void Window::rumble(const RumbleLevels& wanted) {
  impl_->wanted = wanted;
  applyRumble();
}

void Window::applyRumble() {
  const bool focused = (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_INPUT_FOCUS) != 0;   // a window nobody looks at (hidden, behind another) never vibrates the controller
  impl_->sender.post(focused ? impl_->wanted : RumbleLevels{});   // only a change is sent, and by the sender's thread: the tick does not wait for the platform
}

}  // namespace kamata::host::live
