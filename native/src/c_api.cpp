#include "ba_clickfx.h"
#include "Engine.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#include <stdexcept>
#include <utility>

static_assert(sizeof(bafx_options) == 96 && offsetof(bafx_options, scale) == 40);

namespace {
struct Error {
  char text[512]{};
  int32_t set(int32_t code, const char *what) noexcept {
    // Never allocate while handling an allocation failure.
    size_t n = 0;
    while (n + 1 < sizeof text && what[n]) {
      text[n] = what[n];
      ++n;
    }
    text[n] = 0;
    return code;
  }
};
thread_local Error creationError;
struct Unavailable {};

template <class F> int32_t guard(Error &error, F &&fn) noexcept {
  error.text[0] = 0;
  try {
    return fn();
  } catch (const std::bad_alloc &) {
    return error.set(BAFX_NO_MEMORY, "out of memory");
  } catch (const Unavailable &) {
    return error.set(BAFX_UNAVAILABLE, "backend was not compiled into this library");
  } catch (const std::invalid_argument &ex) {
    return error.set(BAFX_INVALID, ex.what());
  } catch (const std::length_error &ex) {
    return error.set(BAFX_INVALID, ex.what());
  } catch (const std::exception &ex) {
    return error.set(BAFX_FAILED, ex.what());
  } catch (...) {
    return error.set(BAFX_FAILED, "unknown native error");
  }
}

int32_t nullHandle() noexcept {
  return creationError.set(BAFX_INVALID, "null handle");
}

bafx_options defaults() noexcept {
  const ba::Options o{};
  return {sizeof(bafx_options),
          BAFX_ABI_VERSION,
          BAFX_BACKEND_AUTO,
          o.theme,
          0,
          0,
          o.clickEnabled,
          o.trailEnabled,
          o.trailAlways,
          0,
          o.scale,
          o.opacity,
          o.clickTimeScale,
          o.trailTimeScale,
          o.inputSamplingRate,
          o.maxDpr,
          o.bloomIntensity};
}

ba::Options translate(const bafx_options &o) {
  if (o.struct_size != sizeof(bafx_options) || o.abi_version != BAFX_ABI_VERSION)
    throw std::invalid_argument("bafx_options size or ABI version mismatch");
  if (o.theme_rgb > 0xffffff || o.reserved != 0 || o.use_seed > 1 || o.click_enabled > 1 ||
      o.trail_enabled > 1 || o.trail_always > 1)
    throw std::invalid_argument("invalid theme, reserved field or boolean option");
  ba::Options result;
  result.clickEnabled = o.click_enabled != 0;
  result.trailEnabled = o.trail_enabled != 0;
  result.trailAlways = o.trail_always != 0;
  result.theme = o.theme_rgb;
  if (o.use_seed)
    result.seed = o.seed;
  result.scale = o.scale;
  result.opacity = o.opacity;
  result.clickTimeScale = o.click_time_scale;
  result.trailTimeScale = o.trail_time_scale;
  result.inputSamplingRate = o.input_sampling_rate;
  result.maxDpr = o.max_dpr;
  result.bloomIntensity = o.bloom_intensity;
  return result;
}

std::unique_ptr<ba::Renderer> makeRenderer(uint32_t requested, int32_t &selected) {
  if (requested == BAFX_BACKEND_AUTO) {
    // Only attempt context-owning backends. A host-owned GL context is
    // never assumed to exist or implicitly reused from a C host.
    for (uint32_t candidate : {BAFX_BACKEND_D3D11, BAFX_BACKEND_OPENGL}) {
      try {
        return makeRenderer(candidate, selected);
      } catch (const Unavailable &) {
      } catch (const std::runtime_error &) {
      }
    }
    requested = BAFX_BACKEND_CPU;
  }
  selected = static_cast<int32_t>(requested);
  switch (requested) {
  case BAFX_BACKEND_CPU:
    return ba::makeSoftware();
  case BAFX_BACKEND_D3D11:
  case BAFX_BACKEND_WARP:
#if defined(BAFX_D3D11) && BAFX_D3D11
    return ba::makeD3D(requested == BAFX_BACKEND_WARP);
#else
    throw Unavailable{};
#endif
  case BAFX_BACKEND_OPENGL:
#if defined(BAFX_WGL) && BAFX_WGL
    return ba::makeGL();
#else
    throw Unavailable{};
#endif
  default:
    throw std::invalid_argument("unknown backend");
  }
}
} // namespace

struct bafx_handle {
  Error error;
  ba::Engine engine;
  double maxDpr;
  uint32_t width, height;
  int32_t backend = BAFX_BACKEND_AUTO;
  std::unique_ptr<ba::Renderer> renderer;
  std::string name;
  std::vector<uint8_t> scratch;

  explicit bafx_handle(const bafx_options &o)
      : engine(translate(o)), maxDpr(o.max_dpr), width(ba::Frame{}.width), height(ba::Frame{}.height),
        renderer(makeRenderer(o.backend, backend)), name(renderer->name()) {}

  size_t rowBytes() const noexcept { return size_t(width) * 4; }

  // Compute the touched span, not height * stride: clients need not include
  // trailing padding on the last row. Divide before multiplying on 32-bit.
  size_t checkedSize(const uint8_t *data, size_t capacity, size_t &stride) const {
    const size_t row = rowBytes();
    if (!stride)
      stride = row;
    if (!data || stride < row || stride > PTRDIFF_MAX || capacity < row ||
        size_t(height - 1) > (std::min(capacity, size_t(PTRDIFF_MAX)) - row) / stride)
      throw std::invalid_argument("invalid RGBA8 pointer, stride or buffer size");
    return size_t(height - 1) * stride + row;
  }
};

extern "C" {
uint32_t BAFX_CALL bafx_abi_version(void) noexcept {
  return BAFX_ABI_VERSION;
}

int32_t BAFX_CALL bafx_options_init(bafx_options *out, size_t bytes) noexcept {
  if (!out || bytes != sizeof(bafx_options))
    return creationError.set(BAFX_INVALID, "expected a complete bafx_options structure");
  *out = defaults();
  creationError.text[0] = 0;
  return BAFX_OK;
}

int32_t BAFX_CALL bafx_create(const bafx_options *options, bafx_handle **out) noexcept {
  if (!out)
    return creationError.set(BAFX_INVALID, "expected an output handle pointer");
  *out = nullptr;
  return guard(creationError, [&] {
    if (options)
      *out = new bafx_handle(*options);
    else
      *out = new bafx_handle(defaults());
    return BAFX_OK;
  });
}

void BAFX_CALL bafx_destroy(bafx_handle *h) noexcept {
  delete h;
}
const char *BAFX_CALL bafx_error(const bafx_handle *h) noexcept {
  return h ? h->error.text : creationError.text;
}
const char *BAFX_CALL bafx_backend_name(const bafx_handle *h) noexcept {
  return h ? h->name.c_str() : "";
}
int32_t BAFX_CALL bafx_backend(const bafx_handle *h) noexcept {
  return h ? h->backend : BAFX_INVALID;
}
int32_t BAFX_CALL bafx_active(const bafx_handle *h) noexcept {
  if (!h)
    return 0;
  try {
    return h->engine.active() ? 1 : 0;
  } catch (...) {
    return 0;
  }
}

int32_t BAFX_CALL bafx_resize(bafx_handle *h, int32_t width, int32_t height, double dpr) noexcept {
  if (!h)
    return nullHandle();
  return guard(h->error, [&] {
    h->engine.resize(width, height, dpr);
    const double effective = std::clamp(std::min(dpr, h->maxDpr), 1., 4.);
    h->width = static_cast<uint32_t>(std::round(width * effective));
    h->height = static_cast<uint32_t>(std::round(height * effective));
    return BAFX_OK;
  });
}

int32_t BAFX_CALL bafx_pixel_size(bafx_handle *h, uint32_t *width, uint32_t *height) noexcept {
  if (!h)
    return nullHandle();
  if (!width || !height || width == height)
    return h->error.set(BAFX_INVALID, "expected distinct width and height pointers");
  *width = h->width;
  *height = h->height;
  h->error.text[0] = 0;
  return BAFX_OK;
}

int32_t BAFX_CALL bafx_pointer(bafx_handle *h, int32_t action, int32_t id, double x, double y,
                               double ms) noexcept {
  if (!h)
    return nullHandle();
  return guard(h->error, [&] {
    if ((action == BAFX_DOWN || action == BAFX_MOVE) &&
        (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(ms)))
      throw std::invalid_argument("expected finite coordinates and timestamp");
    bool accepted;
    switch (action) {
    case BAFX_DOWN:
      accepted = h->engine.down(x, y, id, ms);
      break;
    case BAFX_MOVE:
      accepted = h->engine.move(x, y, id, ms);
      break;
    case BAFX_UP:
      accepted = h->engine.up(id);
      break;
    case BAFX_CANCEL:
      accepted = h->engine.cancel(id);
      break;
    default:
      throw std::invalid_argument("unknown pointer action");
    }
    return accepted ? BAFX_OK : BAFX_IGNORED;
  });
}

int32_t BAFX_CALL bafx_blur(bafx_handle *h) noexcept {
  if (!h)
    return nullHandle();
  return guard(h->error, [&] {
    h->engine.blur();
    return BAFX_OK;
  });
}
int32_t BAFX_CALL bafx_clear(bafx_handle *h) noexcept {
  if (!h)
    return nullHandle();
  return guard(h->error, [&] {
    h->engine.clear();
    return BAFX_OK;
  });
}
int32_t BAFX_CALL bafx_set_enabled(bafx_handle *h, int32_t enabled) noexcept {
  if (!h)
    return nullHandle();
  if (enabled != 0 && enabled != 1)
    return h->error.set(BAFX_INVALID, "expected boolean enabled");
  return guard(h->error, [&] {
    h->engine.setEnabled(enabled != 0);
    return BAFX_OK;
  });
}
int32_t BAFX_CALL bafx_set_reduced_motion(bafx_handle *h, int32_t reduced) noexcept {
  if (!h)
    return nullHandle();
  if (reduced != 0 && reduced != 1)
    return h->error.set(BAFX_INVALID, "expected boolean reduced");
  return guard(h->error, [&] {
    h->engine.setReducedMotion(reduced != 0);
    return BAFX_OK;
  });
}
int32_t BAFX_CALL bafx_set_theme(bafx_handle *h, uint32_t rgb) noexcept {
  if (!h)
    return nullHandle();
  if (rgb > 0xffffff)
    return h->error.set(BAFX_INVALID, "expected 0xRRGGBB");
  return guard(h->error, [&] {
    h->engine.setTheme(rgb);
    return BAFX_OK;
  });
}

int32_t BAFX_CALL bafx_render_rgba8(bafx_handle *h, double ms, uint8_t *fx, size_t bytes,
                                    size_t stride) noexcept {
  if (!h)
    return nullHandle();
  return guard(h->error, [&] {
    h->checkedSize(fx, bytes, stride);
    const size_t row = h->rowBytes();
    const size_t packed = row * h->height;
    if (stride == row) {
      h->renderer->render(h->engine.frame(ms), {fx, packed});
    } else {
      h->scratch.resize(packed);
      h->renderer->render(h->engine.frame(ms), h->scratch);
      for (size_t y = 0; y < h->height; ++y)
        std::memcpy(fx + y * stride, h->scratch.data() + y * row, row);
    }
    return BAFX_OK;
  });
}

int32_t BAFX_CALL bafx_screen_rgba8(bafx_handle *h, uint8_t *bg, size_t bgBytes, size_t bgStride,
                                    const uint8_t *fx, size_t fxBytes, size_t fxStride) noexcept {
  if (!h)
    return nullHandle();
  return guard(h->error, [&] {
    const size_t a = h->checkedSize(bg, bgBytes, bgStride);
    const size_t b = h->checkedSize(fx, fxBytes, fxStride);
    const auto dst = reinterpret_cast<uintptr_t>(bg);
    const auto src = reinterpret_cast<uintptr_t>(fx);
    if (src >= dst ? src - dst < a : dst - src < b)
      throw std::invalid_argument("RGBA8 source and destination overlap");
    const size_t row = h->rowBytes();
    for (size_t y = 0; y < h->height; ++y)
      ba::screen({bg + y * bgStride, row}, {fx + y * fxStride, row});
    return BAFX_OK;
  });
}
} // extern "C"
