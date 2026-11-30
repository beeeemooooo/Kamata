#include "host/live/launch_splash.h"

#if defined(_WIN32)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cwchar>
#include <future>
#include <iterator>
#include <thread>

#include "host/live/kamata_resources.h"

namespace kamata::host::live {

namespace {

// The design, in pixels at 96 dpi (scaled to the window's monitor).
constexpr int kWidth = 560, kHeight = 300;
constexpr int kIconSize = 128, kIconLeft = 44;
constexpr int kTextLeft = 204, kTitleTop = 92, kTitleSize = 60, kLineTop = 166, kLineSize = 19;
constexpr int kBarLeft = 44, kBarRight = kWidth - 44, kBarTop = 248, kBarHeight = 4, kPercentSize = 15, kPercentAbove = 22;
// The bar eases toward the part done (this share of the gap each frame) and, once there, creeps on at this rate a second, at most this far past it (a long step, as the course and cars: 3 s in one report).
constexpr float kEase = 0.12f, kCreepPerSecond = 0.025f, kCreepAhead = 0.06f;
constexpr UINT kFrameMs = 16;
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kCloseMessage = WM_APP + 1;
constexpr int kTop[3] = {14, 20, 44}, kBottom[3] = {4, 6, 14};   // the background's gradient, as the icon's
constexpr COLORREF kTrack = RGB(30, 36, 62), kRunner = RGB(255, 112, 32), kTitle = RGB(246, 248, 255), kLine = RGB(150, 160, 190);
constexpr wchar_t kClassName[] = L"KamataLaunchSplash";

struct Painter {
  HICON icon = nullptr;
  HFONT title = nullptr, line = nullptr, percent = nullptr;
  int dpi = 96;
  const std::atomic<float>* target = nullptr;   // the part done, as the run last said
  float shown = 0.0f;                           // the bar's length, 0 to 1
  ULONGLONG last = 0;

  int px(int design) const { return MulDiv(design, dpi, 96); }

  void make(HWND window) {
    dpi = static_cast<int>(GetDpiForWindow(window));
    if (dpi <= 0) dpi = 96;
    icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(KAMATA_ICON_ID), IMAGE_ICON, px(kIconSize), px(kIconSize), LR_DEFAULTCOLOR));
    title = CreateFontW(-px(kTitleSize), 0, 0, 0, FW_HEAVY, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    line = CreateFontW(-px(kLineSize), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    percent = CreateFontW(-px(kPercentSize), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    last = GetTickCount64();
  }

  // One frame of the bar: toward the part done, then creeping on.
  void step() {
    const ULONGLONG now = GetTickCount64();
    const float seconds = static_cast<float>(now - last) / 1000.0f;
    last = now;
    const float goal = target != nullptr ? std::clamp(target->load(), 0.0f, 1.0f) : 0.0f;
    if (shown < goal) shown = std::min(goal, shown + std::max((goal - shown) * kEase, 0.002f));
    else shown = std::max(shown, std::min({shown + kCreepPerSecond * seconds, goal + kCreepAhead, 0.99f}));   // never back
  }

  void release() {
    if (icon != nullptr) DestroyIcon(icon);
    if (title != nullptr) DeleteObject(title);
    if (line != nullptr) DeleteObject(line);
    if (percent != nullptr) DeleteObject(percent);
    icon = nullptr;
    title = line = percent = nullptr;
  }

  static void fill(HDC dc, const RECT& r, COLORREF colour) {
    HBRUSH brush = CreateSolidBrush(colour);
    FillRect(dc, &r, brush);
    DeleteObject(brush);
  }

  void paint(HDC dc, int width, int height) const {
    // the background: the icon's night, top to bottom
    const int band = std::max(1, px(4));
    for (int y = 0; y < height; y += band) {
      const int t = height > 1 ? MulDiv(y, 255, height - 1) : 0;
      const auto mix = [t](int top, int bottom) { return static_cast<BYTE>((top * (255 - t) + bottom * t) / 255); };
      const COLORREF c = RGB(mix(kTop[0], kBottom[0]), mix(kTop[1], kBottom[1]), mix(kTop[2], kBottom[2]));
      fill(dc, RECT{0, y, width, std::min(height, y + band)}, c);
    }
    if (icon != nullptr) DrawIconEx(dc, px(kIconLeft), (height - px(kIconSize)) / 2 - px(14), icon, px(kIconSize), px(kIconSize), 0, nullptr, DI_NORMAL);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old = SelectObject(dc, title);
    SetTextColor(dc, kTitle);
    TextOutW(dc, px(kTextLeft), px(kTitleTop), L"KAMATA", 6);
    SelectObject(dc, line);
    SetTextColor(dc, kLine);
    constexpr wchar_t kLoading[] = L"Loading\x2026";
    TextOutW(dc, px(kTextLeft) + px(3), px(kLineTop), kLoading, static_cast<int>(std::size(kLoading) - 1));
    // the bar: the part done in the accent colour along its track, and the part as a number above its end
    const int left = px(kBarLeft), right = px(kBarRight), top = px(kBarTop), bottom = top + px(kBarHeight);
    fill(dc, RECT{left, top, right, bottom}, kTrack);
    const int lit = left + static_cast<int>(static_cast<float>(right - left) * shown);
    if (lit > left) fill(dc, RECT{left, top, lit, bottom}, kRunner);
    SelectObject(dc, percent);
    wchar_t number[8];
    const int length = swprintf(number, std::size(number), L"%d%%", static_cast<int>(shown * 100.0f));
    SetTextAlign(dc, TA_RIGHT | TA_TOP);
    TextOutW(dc, right, top - px(kPercentAbove), number, length);
    SetTextAlign(dc, TA_LEFT | TA_TOP);
    SelectObject(dc, old);
  }
};

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  auto* painter = reinterpret_cast<Painter*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  switch (message) {
    case WM_NCCREATE: {
      const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
      SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
      break;
    }
    case WM_TIMER:
      if (painter != nullptr) painter->step();
      InvalidateRect(window, nullptr, FALSE);
      return 0;
    case WM_ERASEBKGND:
      return 1;   // all of it is painted in WM_PAINT, through a bitmap: no flicker
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(window, &ps);
      RECT client;
      GetClientRect(window, &client);
      HDC memory = CreateCompatibleDC(dc);
      HBITMAP bitmap = CreateCompatibleBitmap(dc, client.right, client.bottom);
      HGDIOBJ old = SelectObject(memory, bitmap);
      if (painter != nullptr) painter->paint(memory, client.right, client.bottom);
      BitBlt(dc, 0, 0, client.right, client.bottom, memory, 0, 0, SRCCOPY);
      SelectObject(memory, old);
      DeleteObject(bitmap);
      DeleteDC(memory);
      EndPaint(window, &ps);
      return 0;
    }
    case kCloseMessage:
      DestroyWindow(window);
      return 0;
    case WM_CLOSE:
      return 0;   // the run closes it, not the player (Alt+F4 here would leave the run loading with nothing on the screen)
    case WM_DESTROY:
      KillTimer(window, kTimerId);
      PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace

struct LaunchSplash::Impl {
  std::thread thread;
  std::atomic<HWND> window{nullptr};
  std::atomic<float> done{0.0f};   // the part of the launch done (setProgress)
};

std::unique_ptr<LaunchSplash> LaunchSplash::open() {
  std::unique_ptr<LaunchSplash> out(new LaunchSplash());
  out->impl_ = std::make_unique<Impl>();
  Impl* impl = out->impl_.get();
  std::promise<bool> shown;
  std::future<bool> ready = shown.get_future();
  impl->thread = std::thread([impl, shown = std::move(shown)]() mutable {   // the promise moves into the thread: it outlives the set_value whatever `open` does after
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);   // sharp on a scaled display; the run's own window sets its awareness with SDL
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32650));   // IDC_APPSTARTING (the arrow with the hourglass), named by number: this build has no UNICODE, so the macro is the narrow one
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(KAMATA_ICON_ID));
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);   // a second launch window in the same process finds the class registered already
    Painter painter;
    painter.target = &impl->done;
    // made at the design's size on the primary monitor, then sized for that monitor's scale and centred on its work area
    HWND window = CreateWindowExW(WS_EX_APPWINDOW, kClassName, L"Kamata", WS_POPUP, 0, 0, kWidth, kHeight, nullptr, nullptr, instance, &painter);
    if (window == nullptr) {
      shown.set_value(false);
      return;
    }
    painter.make(window);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const RECT& area = monitor.rcWork;
    const int w = painter.px(kWidth), h = painter.px(kHeight);
    SetWindowPos(window, nullptr, area.left + (area.right - area.left - w) / 2, area.top + (area.bottom - area.top - h) / 2, w, h, SWP_NOZORDER);
    SetTimer(window, kTimerId, kFrameMs, nullptr);
    ShowWindow(window, SW_SHOWNORMAL);
    UpdateWindow(window);
    impl->window.store(window);
    shown.set_value(true);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    painter.release();
  });
  if (!ready.get()) {
    impl->thread.join();
    return nullptr;
  }
  return out;
}

void LaunchSplash::setProgress(float done) {
  float seen = impl_->done.load();
  while (done > seen && !impl_->done.compare_exchange_weak(seen, done)) {
  }
}

LaunchSplash::~LaunchSplash() {
  if (!impl_) return;
  if (HWND window = impl_->window.load(); window != nullptr) PostMessageW(window, kCloseMessage, 0, 0);
  if (impl_->thread.joinable()) impl_->thread.join();
}

}  // namespace kamata::host::live

#else

namespace kamata::host::live {

struct LaunchSplash::Impl {};

std::unique_ptr<LaunchSplash> LaunchSplash::open() { return nullptr; }

void LaunchSplash::setProgress(float) {}

LaunchSplash::~LaunchSplash() = default;

}  // namespace kamata::host::live

#endif
