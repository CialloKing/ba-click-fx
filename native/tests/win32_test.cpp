#include "../examples/win32.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main() {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSW wc{};
  wc.lpfnWndProc = proc;
  wc.hInstance = instance;
  wc.lpszClassName = windowClass;
  assert(RegisterClassW(&wc));
  for (auto kind : {Backend::D3D, Backend::GL, Backend::Warp}) {
    Host host;
    host.select(kind);
    HWND window = CreateWindowExW(0, windowClass, L"", WS_POPUP, 0, 0, 960, 540, nullptr, nullptr,
                                  instance, &host);
    assert(window);
    auto dispatch = [window](UINT msg, WPARAM wp = 0, LPARAM lp = 0) {
      SendMessageW(window, msg, wp, lp);
    };
    HDC dc = GetDC(window);
    auto paint = [&]() {
      host.paint(dc);
      assert(host.error.empty());
    };
    host.reduced = false;
    host.engine.setReducedMotion(false);
    paint();
    auto orig = host.output;
    dispatch(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(420, 230));
    assert(host.engine.active() && host.held == 0);
    dispatch(WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(720, 290));
    dispatch(WM_LBUTTONUP, 0, MAKELPARAM(720, 290));
    assert(host.held == -1);
    Sleep(40);
    paint();
    assert(orig != host.output);
    dispatch(WM_KEYDOWN, VK_ESCAPE);
    paint();
    assert(host.output == orig);
    dispatch(WM_KEYDOWN, VK_SPACE);
    dispatch(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(550, 372));
    assert(host.held == -1 && !host.engine.active());
    dispatch(WM_KEYDOWN, VK_SPACE);
    dispatch(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(550, 372));
    assert(host.held == 0 && host.engine.active());
    dispatch(WM_CANCELMODE);
    assert(host.held == -1);
    dispatch(WM_KEYDOWN, '2');
    paint();
    assert(host.mode == 1 && !host.page.empty());
    dispatch(WM_KEYDOWN, '3');
    paint();
    assert(host.mode == 2 && !host.page.empty());
    SetWindowPos(window, nullptr, 0, 0, 528, 289, SWP_NOZORDER | SWP_NOACTIVATE);
    paint();
    assert(host.page.size() <= size_t(530) * 291 * 4);
    ReleaseDC(window, dc);
    DestroyWindow(window);
    printf("%s OK\n", host.renderer->name().c_str());
  }
}
