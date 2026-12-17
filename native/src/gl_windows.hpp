#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "gl_api.hpp"

namespace ba::gldetail {

inline void *wglProc(const char *name) {
  // The ICD only resolves modern functions. GL 1.1 lives in opengl32.
  auto fn = GetProcAddress(GetModuleHandleW(L"opengl32.dll"), name);
  if (!fn)
    fn = wglGetProcAddress(name);
  return reinterpret_cast<void *>(fn);
}

// Isolated offscreen target for CPU readback. Never display or focus a window.
struct Offscreen {
  HWND window{};
  HDC dc{};
  HGLRC rc{};
  void create() {
    window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr,
                             GetModuleHandleW(nullptr), nullptr);
    if (!window || !(dc = GetDC(window)))
      throw std::runtime_error("WGL hidden surface creation failed");
    PIXELFORMATDESCRIPTOR format{};
    format.nSize = sizeof(format);
    format.nVersion = 1;
    format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    format.iPixelType = PFD_TYPE_RGBA;
    format.cColorBits = 32;
    format.cAlphaBits = 8;
    const int index = ChoosePixelFormat(dc, &format);
    if (!index || !SetPixelFormat(dc, index, &format) || !(rc = wglCreateContext(dc)))
      throw std::runtime_error("WGL context creation failed");
  }
  ~Offscreen() {
    if (rc)
      wglDeleteContext(rc);
    if (dc)
      ReleaseDC(window, dc);
    if (window)
      DestroyWindow(window);
  }
};

struct Current {
  HDC savedDc{};
  HGLRC savedRc{};
  bool switched{};
  explicit Current(const Offscreen &off, HGLRC owner) {
    if (!owner)
      return; // A host resolver may use EGL, not WGL.
    savedDc = wglGetCurrentDC();
    savedRc = wglGetCurrentContext();
    if (owner == savedRc)
      return;
    if (!off.rc || !wglMakeCurrent(off.dc, off.rc))
      throw std::runtime_error("Wrong WGL context or thread");
    switched = true;
  }
  ~Current() {
    if (switched)
      wglMakeCurrent(savedDc, savedRc);
  }
};

} // namespace ba::gldetail
