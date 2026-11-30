#include "host/live/progress_window.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <commctrl.h>

namespace kamata::host::live {

namespace {

constexpr wchar_t kClass[] = L"KamataProgressWindow";
constexpr int kCancelId = 1001;

std::wstring widen(const std::string& text) {
  if (text.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  std::wstring out(static_cast<std::size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
  return out;
}

}  // namespace

struct ProgressWindow::Impl {
  HWND window = nullptr, bar = nullptr;
  bool cancelled = false;

  static LRESULT CALLBACK proc(HWND h, UINT message, WPARAM w, LPARAM l) {
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (message == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    if (self != nullptr && ((message == WM_COMMAND && LOWORD(w) == kCancelId) || message == WM_CLOSE)) {
      self->cancelled = true;
      return 0;
    }
    return DefWindowProcW(h, message, w, l);
  }
};

ProgressWindow::ProgressWindow(const std::string& title, const std::string& text) : impl_(std::make_unique<Impl>()) {
  INITCOMMONCONTROLSEX controls{sizeof controls, ICC_PROGRESS_CLASS};
  InitCommonControlsEx(&controls);
  WNDCLASSW cls{};
  cls.lpfnWndProc = Impl::proc;
  cls.hInstance = GetModuleHandleW(nullptr);
  cls.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
  cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
  cls.lpszClassName = kClass;
  RegisterClassW(&cls);   // already registered: the same class again is refused, and the first one serves
  const int width = 420, height = 150;
  const int x = (GetSystemMetrics(SM_CXSCREEN) - width) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;
  Impl& m = *impl_;
  m.window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, kClass, widen(title).c_str(), WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, width, height, nullptr, nullptr, cls.hInstance, &m);
  if (!m.window) return;
  CreateWindowExW(0, L"STATIC", widen(text).c_str(), WS_CHILD | WS_VISIBLE, 14, 12, width - 44, 22, m.window, nullptr, cls.hInstance, nullptr);
  m.bar = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD | WS_VISIBLE, 14, 44, width - 44, 20, m.window, nullptr, cls.hInstance, nullptr);
  CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, (width - 96) / 2 - 8, 78, 96, 26, m.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCancelId)), cls.hInstance, nullptr);
  SendMessageW(m.bar, PBM_SETRANGE32, 0, 1000);
  const HFONT font = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));   // the system's dialog font, not the bitmap one
  EnumChildWindows(m.window, [](HWND child, LPARAM f) -> BOOL { SendMessageW(child, WM_SETFONT, static_cast<WPARAM>(f), TRUE); return TRUE; }, reinterpret_cast<LPARAM>(font));
  UpdateWindow(m.window);
}

ProgressWindow::~ProgressWindow() {
  if (impl_->window) DestroyWindow(impl_->window);
}

bool ProgressWindow::update(std::uint64_t done, std::uint64_t total) {
  Impl& m = *impl_;
  if (!m.window) return true;
  if (m.bar && total != 0) SendMessageW(m.bar, PBM_SETPOS, static_cast<WPARAM>(done * 1000 / total), 0);
  MSG message;
  while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  return !m.cancelled;
}

}  // namespace kamata::host::live
