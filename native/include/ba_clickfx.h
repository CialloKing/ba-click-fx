#ifndef BA_CLICKFX_C_H
#define BA_CLICKFX_C_H

#include <stdint.h>
#include <stddef.h>

#if defined(_WIN32) && defined(BAFX_SHARED)
#if defined(BAFX_EXPORTS)
#define BAFX_API __declspec(dllexport)
#else
#define BAFX_API __declspec(dllimport)
#endif
#elif defined(BAFX_SHARED) && (defined(__GNUC__) || defined(__clang__))
#define BAFX_API __attribute__((visibility("default")))
#else
#define BAFX_API
#endif
#ifdef _WIN32
#define BAFX_CALL __cdecl
#else
#define BAFX_CALL
#endif
#ifdef __cplusplus
#define BAFX_NOEXCEPT noexcept
extern "C" {
#else
#define BAFX_NOEXCEPT
#endif

#define BAFX_ABI_VERSION 1u

/* One handle per window. Keep all its operations (including destruction)
   on the creating thread. No callbacks, no ownership of the host window.
   Functions returning status use 0 for success and negative values for error.
   BAFX_IGNORED is a normal input outcome; never consume a host event for FX. */
typedef struct bafx_handle bafx_handle;
enum {
  BAFX_OK = 0,
  BAFX_IGNORED = 1,
  BAFX_INVALID = -1,
  BAFX_UNAVAILABLE = -2,
  BAFX_NO_MEMORY = -3,
  BAFX_FAILED = -4
};
enum {
  BAFX_BACKEND_AUTO = 0, /* creation only: D3D11 hardware, WGL, CPU */
  BAFX_BACKEND_CPU = 1,
  BAFX_BACKEND_D3D11 = 2,
  BAFX_BACKEND_WARP = 3,
  BAFX_BACKEND_OPENGL = 4 /* offscreen WGL */
};
enum { BAFX_DOWN = 0, BAFX_MOVE = 1, BAFX_UP = 2, BAFX_CANCEL = 3 };

/* Initialize via bafx_options_init(&o, sizeof o). Use 0/1 for all switches.
   Native alignment, fixed-width fields, no C++ layout or allocator requirements. */
typedef struct bafx_options {
  uint32_t struct_size;
  uint32_t abi_version;
  uint32_t backend;
  uint32_t theme_rgb; /* 0xRRGGBB, default 0x4ca7ff */
  uint32_t use_seed;  /* 1 for deterministic replays, including seed=0 */
  uint32_t seed;
  uint32_t click_enabled;
  uint32_t trail_enabled;
  uint32_t trail_always;
  uint32_t reserved; /* keep zero */
  double scale;
  double opacity;
  double click_time_scale;
  double trail_time_scale;
  double input_sampling_rate;
  double max_dpr; /* 1 by default, effective range [1,4] */
  double bloom_intensity;
} bafx_options;

BAFX_API uint32_t BAFX_CALL bafx_abi_version(void) BAFX_NOEXCEPT;
BAFX_API int32_t BAFX_CALL bafx_options_init(bafx_options *out, size_t bytes) BAFX_NOEXCEPT;
/* NULL options use defaults. On failure *out is NULL; see bafx_error(NULL).
   An explicit backend never silently changes to a different renderer. */
BAFX_API int32_t BAFX_CALL bafx_create(const bafx_options *options, bafx_handle **out) BAFX_NOEXCEPT;
BAFX_API void BAFX_CALL bafx_destroy(bafx_handle *h) BAFX_NOEXCEPT;

/* Borrowed strings. NULL selects the calling thread's initialization error.
   An error is replaced by the next status-returning call on the same handle. */
BAFX_API const char *BAFX_CALL bafx_error(const bafx_handle *h) BAFX_NOEXCEPT;
BAFX_API const char *BAFX_CALL bafx_backend_name(const bafx_handle *h) BAFX_NOEXCEPT;
BAFX_API int32_t BAFX_CALL bafx_backend(const bafx_handle *h) BAFX_NOEXCEPT;
BAFX_API int32_t BAFX_CALL bafx_active(const bafx_handle *h) BAFX_NOEXCEPT;

/* Viewport and input positions are logical pixels. Default viewport 640x360.
   Query physical buffer dimensions after resize, including fractional DPR. */
BAFX_API int32_t BAFX_CALL bafx_resize(bafx_handle *h, int32_t width, int32_t height,
                                       double dpr) BAFX_NOEXCEPT;
BAFX_API int32_t BAFX_CALL bafx_pixel_size(bafx_handle *h, uint32_t *width,
                                           uint32_t *height) BAFX_NOEXCEPT;
/* Use one monotonic millisecond clock. UP and CANCEL only need pointer_id. */
BAFX_API int32_t BAFX_CALL bafx_pointer(bafx_handle *h, int32_t action, int32_t pointer_id, double x,
                                        double y, double ms) BAFX_NOEXCEPT;
BAFX_API int32_t BAFX_CALL bafx_blur(bafx_handle *h) BAFX_NOEXCEPT;
BAFX_API int32_t BAFX_CALL bafx_clear(bafx_handle *h) BAFX_NOEXCEPT;
BAFX_API int32_t BAFX_CALL bafx_set_enabled(bafx_handle *h, int32_t enabled) BAFX_NOEXCEPT;
BAFX_API int32_t BAFX_CALL bafx_set_reduced_motion(bafx_handle *h, int32_t reduced) BAFX_NOEXCEPT;
BAFX_API int32_t BAFX_CALL bafx_set_theme(bafx_handle *h, uint32_t rgb) BAFX_NOEXCEPT;

/* Top-down RGBA8. Strides and capacities are bytes, stride 0 means width*4.
   Minimum capacity = (height-1)*stride + width*4. Padding remains untouched.
   Render once at expiry or after clear to replace a retained effect buffer. */
BAFX_API int32_t BAFX_CALL bafx_render_rgba8(bafx_handle *h, double ms, uint8_t *fx, size_t bytes,
                                             size_t stride) BAFX_NOEXCEPT;
/* Screen blend an effect into a separate opaque sRGB background in place.
   Preserve the background alpha. The two buffers must not overlap. */
BAFX_API int32_t BAFX_CALL bafx_screen_rgba8(bafx_handle *h, uint8_t *background, size_t bg_bytes,
                                             size_t bg_stride, const uint8_t *fx, size_t fx_bytes,
                                             size_t fx_stride) BAFX_NOEXCEPT;

#ifdef __cplusplus
}
#endif
#undef BAFX_NOEXCEPT
#endif
