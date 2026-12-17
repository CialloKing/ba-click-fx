// Minimal Win32 host. Run with --gl or --warp to select another backend.
// This example deliberately uses RGBA8 readback + the CPU Screen reference so
// both backends share identical GDI presentation. Production GPU applications
// should sample Renderer::texture() in their own final composition pass.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <windowsx.h>
#include "Engine.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace {
constexpr wchar_t windowClass[] = L"ClickFxNativeSample";
constexpr UINT_PTR tick = 1;
constexpr int mouseId = 0;

double nowMs() {
  using Clock = std::chrono::steady_clock;
  static const auto start = Clock::now();
  return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

BITMAPINFO bitmapInfo(int width, int height) {
  BITMAPINFO info{};
  auto &header = info.bmiHeader;
  header.biSize = sizeof(header);
  header.biWidth = width;
  header.biHeight = -height;
  header.biPlanes = 1;
  header.biBitCount = 32;
  header.biCompression = BI_RGB;
  return info;
}

void text(HDC dc, RECT area, int size, COLORREF color, const wchar_t *str, int weight = FW_NORMAL) {
  HFONT font = CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                           ANTIALIASED_QUALITY, 0, L"Microsoft YaHei UI");
  auto previous = SelectObject(dc, font);
  SetTextColor(dc, color);
  DrawTextW(dc, str, -1, &area, DT_NOPREFIX | DT_END_ELLIPSIS | DT_SINGLELINE);
  SelectObject(dc, previous);
  DeleteObject(font);
}

// Cache the full page, including text, so feedback appears over all content.
void makeBackdrop(std::vector<uint8_t> &rgba, int w, int h, double dpr, int mode, bool enabled,
                  bool reduced, const std::wstring &backend) {
  rgba.resize(size_t(w) * h * 4);
  auto info = bitmapInfo(w, h);
  void *bits = nullptr;
  HDC dc = CreateCompatibleDC(nullptr);
  HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (!dc || !bitmap) {
    if (bitmap)
      DeleteObject(bitmap);
    if (dc)
      DeleteDC(dc);
    throw std::runtime_error("Failed to allocate DIB");
  }
  auto previous = SelectObject(dc, bitmap);
  const int step = int(std::round(dpr * 48));
  auto *bgra = static_cast<uint8_t *>(bits);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      auto *pixel = bgra + 4 * (size_t(y) * w + x);
      const int v = (x % step == 0 || y % step == 0) ? 8 : 0;
      const int shade = (x + 2 * y) * 22 / (w + 2 * h);
      const bool band = (x + y / 3) > w * 4 / 5 && (x + y / 3) < w * 9 / 10;
      if (mode == 1) {
        pixel[0] = uint8_t(42 + shade + v);
        pixel[1] = uint8_t(25 + shade + v);
        pixel[2] = uint8_t(14 + shade / 2);
      } else if (mode == 2) {
        pixel[0] = pixel[1] = pixel[2] = 255;
      } else {
        pixel[0] = uint8_t(255 - v / 2);
        pixel[1] = uint8_t(249 - v - shade / 3 - (band ? 4 : 0));
        pixel[2] = uint8_t(235 - v - shade - (band ? 9 : 0));
      }
      pixel[3] = 255;
    }
  }
  SetBkMode(dc, TRANSPARENT);
  const auto ink = mode == 1 ? RGB(238, 249, 255) : RGB(29, 58, 94);
  const auto blue = mode == 1 ? RGB(100, 211, 255) : RGB(0, 109, 171);
  auto px = [dpr](int n) { return int(std::round(n * dpr)); };
  const int margin = px(28);
  if (h >= px(124)) {
    text(dc, {margin, px(20), w - margin, h}, px(13), blue, backend.c_str(), FW_BOLD);
    text(dc, {margin, px(42), w - margin, h}, px(25), ink,
         reduced   ? L"已遵循系统的减少动态效果设置"
         : enabled ? L"点击或按住拖动"
                   : L"点击反馈已关闭",
         FW_BOLD);
  }
  if (h >= px(168)) {
    text(dc, {margin, h - px(75), w - margin, h}, px(14), ink,
         L"1  浅蓝      2  深色      3  纯白      空格  开关      Esc  清除");
    text(dc, {margin, h - px(47), w - margin, h}, px(13), blue,
         L"F1  Direct3D 11      F2  OpenGL      F3  WARP");
  }
  GdiFlush();
  for (size_t i = 0; i < rgba.size(); i += 4) {
    rgba[i] = bgra[i + 2];
    rgba[i + 1] = bgra[i + 1];
    rgba[i + 2] = bgra[i];
    rgba[i + 3] = 255;
  }
  SelectObject(dc, previous);
  DeleteObject(bitmap);
  DeleteDC(dc);
}

enum class Backend { D3D, GL, Warp };

struct Host {
  // Override the preset's maxDpr=1 for native pixel rendering on HiDPI.
  ba::Engine engine{ba::Options{.maxDpr = 4}};
  std::unique_ptr<ba::Renderer> renderer;
  HWND window{};
  int width{}, height{}, mode = 0, held = -1;
  double dpr = 1;
  bool enabled = true, reduced = false, animating = false;
  std::wstring label;
  std::vector<uint8_t> page, fx, output;
  std::string error;

  void refresh() {
    page.clear();
    InvalidateRect(window, nullptr, FALSE);
  }

  void select(Backend kind) {
    auto next = kind == Backend::GL ? ba::makeGL() : ba::makeD3D(kind == Backend::Warp);
    const std::string id = next->name();
    label = L"CLICK FX    /    " + std::wstring(id.begin(), id.end());
    renderer = std::move(next);
    if (window)
      refresh();
  }

  void cancel() {
    const int previous = std::exchange(held, -1);
    if (previous >= 0)
      engine.cancel(previous);
    if (previous == mouseId && GetCapture() == window)
      ReleaseCapture();
  }

  void preferences() {
    BOOL animations = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
    reduced = !animations;
    if (reduced)
      cancel();
    engine.setReducedMotion(reduced);
    refresh();
  }

  void resize() {
    RECT r{};
    GetClientRect(window, &r);
    dpr = std::clamp(GetDpiForWindow(window) / 96., 1., 4.);
    width = std::max(1, int(std::round(r.right / dpr)));
    height = std::max(1, int(std::round(r.bottom / dpr)));
    engine.resize(width, height, dpr);
    refresh();
  }

  // Observe only the primary contact. WM_POINTER handles pen/touch and the
  // mouse fallback ignores their compatibility messages to avoid two bursts.
  // Existing hosts should retain their own capture, hit-test and focus logic.
  void input(UINT msg, WPARAM wp, LPARAM lp) {
    if (!enabled || reduced)
      return;
    POINT p{};
    int id = mouseId;
    bool down = false, up = false;
    switch (msg) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE:
      if ((GetMessageExtraInfo() & 0xffffff00u) == 0xff515700u)
        return;
      p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      down = msg == WM_LBUTTONDOWN;
      up = msg == WM_LBUTTONUP;
      break;
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
      id = GET_POINTERID_WPARAM(wp);
      POINTER_INFO pi{};
      if (!GetPointerInfo(id, &pi) || !(pi.pointerFlags & POINTER_FLAG_PRIMARY))
        return;
      if (pi.pointerFlags & POINTER_FLAG_CANCELED) {
        if (id == held)
          cancel();
        return;
      }
      p = pi.ptPixelLocation;
      ScreenToClient(window, &p);
      down = msg == WM_POINTERDOWN;
      up = msg == WM_POINTERUP;
      if (down && !(pi.pointerFlags & POINTER_FLAG_FIRSTBUTTON))
        return;
      break;
    }
    default:
      return;
    }
    if (down) {
      if (held != -1)
        return;
      held = id;
      if (id == mouseId)
        SetCapture(window); // capture belongs to the host
    } else if (held != id)
      return;

    RECT client{};
    GetClientRect(window, &client);
    const double x = double(p.x) * width / std::max(1L, client.right);
    const double y = double(p.y) * height / std::max(1L, client.bottom);
    if (down)
      engine.down(x, y, id, nowMs());
    else if (up) {
      engine.up(id);
      held = -1;
      if (id == mouseId && GetCapture() == window)
        ReleaseCapture();
    } else
      engine.move(x, y, id, nowMs());
    InvalidateRect(window, nullptr, FALSE);
  }

  void paint(HDC dc) {
    RECT r{};
    GetClientRect(window, &r);
    if (r.right <= 0 || r.bottom <= 0 || !renderer)
      return;
    const auto &frame = engine.frame(nowMs());
    const int w = int(std::round(frame.width * frame.dpr));
    const int h = int(std::round(frame.height * frame.dpr));
    if (page.empty())
      makeBackdrop(page, w, h, frame.dpr, mode, enabled, reduced, label);
    output = page;
    if (engine.active() || animating) {
      fx.resize(page.size());
      renderer->render(frame, fx);
      ba::screen(output, fx);
    }
    if (animating != engine.active()) {
      animating = engine.active();
      if (animating)
        SetTimer(window, tick, 16, nullptr);
      else
        KillTimer(window, tick);
    }
    for (size_t i = 0; i < output.size(); i += 4)
      std::swap(output[i], output[i + 2]);
    const auto info = bitmapInfo(w, h);
    StretchDIBits(dc, 0, 0, r.right, r.bottom, 0, 0, w, h, output.data(), &info, DIB_RGB_COLORS,
                  SRCCOPY);
  }

  void key(WPARAM vk) {
    if (vk >= '1' && vk <= '3')
      mode = int(vk - '1');
    else if (vk == VK_SPACE) {
      cancel();
      enabled = !enabled;
      engine.setEnabled(enabled);
    } else if (vk == VK_ESCAPE) {
      cancel();
      engine.clear();
    } else if (vk == VK_F1 || vk == VK_F2 || vk == VK_F3) {
      try {
        select(vk == VK_F1 ? Backend::D3D : vk == VK_F2 ? Backend::GL : Backend::Warp);
      } catch (const std::exception &ex) {
        // Keep the previous renderer if this backend isn't supported.
        MessageBoxA(window, ex.what(), "Click FX", MB_OK | MB_ICONWARNING);
      }
    } else
      return;
    refresh();
  }
};

LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  auto *host = reinterpret_cast<Host *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    host = static_cast<Host *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
    host->window = hwnd;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(host));
  }
  if (!host)
    return DefWindowProcW(hwnd, msg, wp, lp);
  try {
    switch (msg) {
    case WM_CREATE:
      host->resize();
      host->preferences();
      return 0;
    case WM_SETTINGCHANGE:
      host->preferences();
      break;
    case WM_DPICHANGED: {
      const auto &r = *reinterpret_cast<const RECT *>(lp);
      SetWindowPos(hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                   SWP_NOACTIVATE | SWP_NOZORDER);
      host->resize();
      return 0;
    }
    case WM_SIZE:
      if (wp == SIZE_MINIMIZED) {
        host->cancel();
        host->engine.clear();
        KillTimer(hwnd, tick);
        host->animating = false;
      } else
        host->resize();
      break;
    case WM_KILLFOCUS:
    case WM_CANCELMODE:
      host->cancel();
      host->engine.blur();
      break;
    case WM_POINTERCAPTURECHANGED:
      if (host->held == GET_POINTERID_WPARAM(wp))
        host->cancel();
      break;
    case WM_CAPTURECHANGED:
      if (host->held == mouseId)
        host->cancel();
      break;
    case WM_KEYDOWN:
      if (!(lp & (1L << 30)))
        host->key(wp);
      break;
    case WM_TIMER:
      if (wp == tick)
        InvalidateRect(hwnd, nullptr, FALSE);
      break;
    case WM_PAINT: {
      PAINTSTRUCT ps{};
      HDC dc = BeginPaint(hwnd, &ps);
      try {
        host->paint(dc);
      } catch (...) {
        EndPaint(hwnd, &ps);
        throw;
      }
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_DESTROY:
      KillTimer(hwnd, tick);
      PostQuitMessage(0);
      return 0;
    default:
      host->input(msg, wp, lp);
    }
  } catch (const std::exception &ex) {
    host->error = ex.what();
    PostQuitMessage(1);
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int show) {
  try {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Host host;
    const std::wstring_view flags(args);
    host.select(flags == L"--gl" ? Backend::GL : flags == L"--warp" ? Backend::Warp : Backend::D3D);
    WNDCLASSW wc{};
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.lpszClassName = windowClass;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    if (!RegisterClassW(&wc))
      throw std::runtime_error("Could not register sample window");
    const int dpi = int(GetDpiForSystem());
    HWND window = CreateWindowExW(0, windowClass, L"Click FX   /   C++20", WS_OVERLAPPEDWINDOW,
                                  CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(960, dpi, 96),
                                  MulDiv(600, dpi, 96), nullptr, nullptr, instance, &host);
    if (!window)
      throw std::runtime_error("Could not create sample window");
    ShowWindow(window, show);
    MSG msg{};
    BOOL status;
    while ((status = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    if (IsWindow(window))
      DestroyWindow(window);
    if (!host.error.empty())
      throw std::runtime_error(host.error);
    return status < 0 ? 1 : int(msg.wParam);
  } catch (const std::exception &ex) {
    MessageBoxA(nullptr, ex.what(), "Click FX", MB_OK | MB_ICONERROR);
    return 1;
  }
}
