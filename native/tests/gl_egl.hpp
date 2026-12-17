#pragma once
// Optional borrowed-context integration test. No EGL development package needed.
// On Windows, BAFX_EGL_DIR must be an absolute path to trusted ANGLE DLLs.
// On Linux try a surfaceless Mesa display, then the native EGL display.
#include <cstdint>
#include <stdexcept>
#include <string>
#include <filesystem>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#define EGL_CALL __stdcall
#else
#include <dlfcn.h>
#define EGL_CALL
#endif

namespace ba::test {
struct Unavailable : std::runtime_error {
  using std::runtime_error::runtime_error;
};
struct Library {
  Library(const Library &) = delete;
  Library &operator=(const Library &) = delete;
#ifdef _WIN32
  HMODULE handle{};
  explicit Library(const char *name) {
    wchar_t root[32768]{};
    auto size = GetEnvironmentVariableW(L"BAFX_EGL_DIR", root, 32768);
    if (!size || size >= 32768 || !std::filesystem::path(root).is_absolute())
      throw Unavailable("Set BAFX_EGL_DIR to an absolute ANGLE directory");
    auto path = std::filesystem::path(root) / name;
    handle = LoadLibraryExW(path.c_str(), nullptr,
                            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
  }
  void *symbol(const char *name) const {
    return handle ? reinterpret_cast<void *>(GetProcAddress(handle, name)) : nullptr;
  }
  ~Library() {
    if (handle)
      FreeLibrary(handle);
  }
#else
  void *handle{};
  explicit Library(const char *name) : handle(dlopen(name, RTLD_NOW | RTLD_LOCAL)) {}
  void *symbol(const char *name) const { return handle ? dlsym(handle, name) : nullptr; }
  ~Library() {
    if (handle)
      dlclose(handle);
  }
#endif
};

struct EGL {
#ifdef _WIN32
  Library client{"libGLESv2.dll"}, egl{"libEGL.dll"};
#else
  Library client;
  Library egl{"libEGL.so.1"};
#endif
  template <class P> P get(const char *name) {
    auto p = egl.symbol(name);
    if (!p)
      throw Unavailable(std::string("EGL unavailable: ") + name);
    return reinterpret_cast<P>(p);
  }
  using Handle = void *;
  using Proc = void(EGL_CALL *)();
#define EGL_FN(result, name, ...) result(EGL_CALL *name)(__VA_ARGS__) = get<decltype(name)>("egl" #name)
  EGL_FN(Handle, GetDisplay, Handle);
  EGL_FN(unsigned, Initialize, Handle, int *, int *);
  EGL_FN(unsigned, BindAPI, unsigned);
  EGL_FN(unsigned, ChooseConfig, Handle, const int *, Handle *, int, int *);
  EGL_FN(Handle, CreatePbufferSurface, Handle, Handle, const int *);
  EGL_FN(Handle, CreateContext, Handle, Handle, Handle, const int *);
  EGL_FN(unsigned, MakeCurrent, Handle, Handle, Handle, Handle);
  EGL_FN(Proc, GetProcAddress, const char *);
  EGL_FN(unsigned, DestroySurface, Handle, Handle);
  EGL_FN(unsigned, DestroyContext, Handle, Handle);
  EGL_FN(unsigned, Terminate, Handle);
#undef EGL_FN
  Handle display{}, surface{}, context{};

  explicit EGL(bool desktop)
#ifndef _WIN32
      : client(desktop ? "libGL.so.1" : "libGLESv2.so.2")
#endif
  {
    (void)desktop;
  }

  void start(bool desktop) {
#if defined(__linux__)
    using Platform = Handle (*)(unsigned, Handle, const std::intptr_t *);
    if (auto platform = reinterpret_cast<Platform>(egl.symbol("eglGetPlatformDisplay"))) {
      display = platform(0x31DD, nullptr, nullptr); // EGL_PLATFORM_SURFACELESS_MESA
      if (display && !Initialize(display, nullptr, nullptr))
        display = nullptr;
    }
#endif
    if (!display) {
      display = GetDisplay(nullptr);
      if (!display || !Initialize(display, nullptr, nullptr))
        throw Unavailable("No EGL display");
    }
    if (!BindAPI(desktop ? 0x30A2 : 0x30A0))
      throw Unavailable("EGL API not supported");
    constexpr int end = 0x3038;
    const int cfg[]{0x3033, 1,                // EGL_SURFACE_TYPE, EGL_PBUFFER_BIT
                    0x3040, desktop ? 8 : 64, // GL or GLES3
                    0x3024, 8,
                    0x3023, 8,
                    0x3022, 8,
                    0x3021, 8,
                    end};
    int count{};
    Handle config{};
    if (!ChooseConfig(display, cfg, &config, 1, &count) || !count)
      throw Unavailable("No EGL RGBA8 pbuffer config");
    const int pbuffer[]{0x3057, 256, 0x3056, 144, end};
    surface = CreatePbufferSurface(display, config, pbuffer);
    const int gl[]{0x3098, 3, 0x30FB, 3, 0x30FD, 1, end}; // 3.3 core
    const int es[]{0x3098, 3, end};
    context = CreateContext(display, config, nullptr, desktop ? gl : es);
    if (!surface || !context || !MakeCurrent(display, surface, surface, context))
      throw Unavailable("Cannot create requested EGL GL context");
  }
  void *resolve(const char *name) const {
    auto symbol = client.symbol(name);
    return symbol ? symbol : reinterpret_cast<void *>(GetProcAddress(name));
  }
  ~EGL() {
    if (!display)
      return;
    MakeCurrent(display, nullptr, nullptr, nullptr);
    if (context)
      DestroyContext(display, context);
    if (surface)
      DestroySurface(display, surface);
    Terminate(display);
  }
};
} // namespace ba::test

#undef EGL_CALL
