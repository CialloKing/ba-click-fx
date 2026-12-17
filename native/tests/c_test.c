#include "ba_clickfx.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Always run these checks, even when NDEBUG is defined. The standalone test
   defaults to software; pass "d3d", "warp", "gl", or "auto" to test a GPU. */
#define REQUIRE(expr)                                                                                   \
  do {                                                                                                  \
    if (!(expr)) {                                                                                      \
      fprintf(stderr, "failure at line %d: %s [%s] [%s]\n", __LINE__, #expr, bafx_error(NULL),          \
              bafx_error(a));                                                                           \
      goto failed;                                                                                      \
    }                                                                                                   \
  } while (0)

enum { W = 152, H = 110, ROW = W * 4, STEP = ROW + 13, PACKED = H * ROW, USED = (H - 1) * STEP + ROW };
static uint8_t padded[STEP * H], tight[PACKED], background[STEP * H];

static int blank(const uint8_t *p, size_t n) {
  size_t i;
  for (i = 0; i < n; ++i)
    if (p[i])
      return 0;
  return 1;
}

static int replay(bafx_handle *h) {
  return bafx_pointer(h, BAFX_DOWN, 4, 41, 33, 20) == BAFX_OK &&
         bafx_pointer(h, BAFX_DOWN, 5, 35, 35, 22) == BAFX_IGNORED &&
         bafx_pointer(h, BAFX_MOVE, 4, 86, 40, 32) == BAFX_OK &&
         bafx_pointer(h, BAFX_UP, 4, 0, 0, 0) == BAFX_OK && bafx_active(h);
}

int main(int argc, char **argv) {
  bafx_handle *a = NULL, *b = NULL;
  bafx_options options;
  int backend = BAFX_BACKEND_CPU, result = EXIT_FAILURE;
  uint32_t w = 0, h = 0;
  int x, y;
  if (argc > 1) {
    if (!strcmp(argv[1], "auto"))
      backend = BAFX_BACKEND_AUTO;
    else if (!strcmp(argv[1], "d3d"))
      backend = BAFX_BACKEND_D3D11;
    else if (!strcmp(argv[1], "warp"))
      backend = BAFX_BACKEND_WARP;
    else if (!strcmp(argv[1], "gl"))
      backend = BAFX_BACKEND_OPENGL;
    else if (strcmp(argv[1], "cpu"))
      return EXIT_FAILURE;
  }

  REQUIRE(bafx_abi_version() == BAFX_ABI_VERSION);
  REQUIRE(bafx_options_init(&options, sizeof options - 1) == BAFX_INVALID);
  REQUIRE(bafx_error(NULL)[0]);
  REQUIRE(bafx_create(NULL, NULL) == BAFX_INVALID);
  REQUIRE(bafx_options_init(&options, sizeof options) == BAFX_OK);
  REQUIRE(options.theme_rgb == 0x4ca7ff && options.max_dpr == 1 && options.opacity == 1);
  options.abi_version++;
  REQUIRE(bafx_create(&options, &a) == BAFX_INVALID && a == NULL);
  options.abi_version = BAFX_ABI_VERSION;
  options.backend = 12345;
  REQUIRE(bafx_create(&options, &a) == BAFX_INVALID && a == NULL);
  options.backend = (uint32_t)backend;
  options.opacity = NAN;
  REQUIRE(bafx_create(&options, &a) == BAFX_INVALID && a == NULL);
  options.opacity = .9;
  options.max_dpr = 1.5;
  options.use_seed = 1;
  options.seed = 0;
  REQUIRE(bafx_create(&options, &a) == BAFX_OK);
  REQUIRE(bafx_create(&options, &b) == BAFX_OK);
  REQUIRE(backend == BAFX_BACKEND_AUTO || bafx_backend(a) == backend);
  REQUIRE(bafx_backend_name(a)[0] && !bafx_active(a));
  REQUIRE(bafx_resize(a, 101, 73, 2) == BAFX_OK);
  REQUIRE(bafx_resize(b, 101, 73, 2) == BAFX_OK);
  REQUIRE(bafx_resize(a, 20000, 73, 2) == BAFX_INVALID);
  REQUIRE(bafx_error(a)[0] && !bafx_error(b)[0] && !bafx_error(NULL)[0]);
  REQUIRE(bafx_pixel_size(a, &w, &h) == BAFX_OK && w == W && h == H);
  REQUIRE(!bafx_error(a)[0]);
  REQUIRE(bafx_pointer(a, BAFX_DOWN, 4, NAN, 3, 2) == BAFX_INVALID);
  REQUIRE(bafx_pointer(a, 99, 4, 0, 0, 0) == BAFX_INVALID);
  REQUIRE(replay(a) && replay(b));
  memset(padded, 0x5a, sizeof padded);
  REQUIRE(bafx_render_rgba8(a, 90, padded, USED - 1, STEP) == BAFX_INVALID);
  REQUIRE(bafx_render_rgba8(a, 90, padded, USED, ROW - 1) == BAFX_INVALID);
  REQUIRE(bafx_render_rgba8(a, 90, padded, SIZE_MAX, SIZE_MAX) == BAFX_INVALID);
  REQUIRE(bafx_render_rgba8(a, 90, NULL, USED, STEP) == BAFX_INVALID);
  REQUIRE(bafx_render_rgba8(a, 90, padded, USED, STEP) == BAFX_OK);
  REQUIRE(bafx_render_rgba8(b, 90, tight, PACKED, 0) == BAFX_OK);
  REQUIRE(!blank(tight, sizeof tight));
  for (y = 0; y < H; ++y) {
    REQUIRE(!memcmp(padded + y * STEP, tight + y * ROW, ROW));
    for (x = ROW; x < STEP; ++x)
      REQUIRE(padded[y * STEP + x] == 0x5a);
  }
  memset(background, 100, sizeof background);
  REQUIRE(bafx_screen_rgba8(a, padded, USED, STEP, padded, USED, STEP) == BAFX_INVALID);
  REQUIRE(bafx_screen_rgba8(a, background, USED, STEP, tight, PACKED - 1, 0) == BAFX_INVALID);
  REQUIRE(bafx_screen_rgba8(a, background, USED, STEP, tight, PACKED, 0) == BAFX_OK);
  for (y = 0; y < H; ++y) {
    for (x = 0; x < STEP; ++x) {
      int expected =
          (x >= ROW || x % 4 == 3) ? 100 : 255 - (155 * (255 - tight[y * ROW + x]) + 127) / 255;
      REQUIRE(background[y * STEP + x] == expected);
    }
  }
  REQUIRE(bafx_render_rgba8(b, 1200, tight, PACKED, ROW) == BAFX_OK);
  REQUIRE(!bafx_active(b) && blank(tight, sizeof tight));
  REQUIRE(bafx_set_reduced_motion(a, 1) == BAFX_OK && !bafx_active(a));
  REQUIRE(bafx_pointer(a, BAFX_DOWN, 4, 50, 42, 100) == BAFX_IGNORED);
  REQUIRE(bafx_set_reduced_motion(a, 0) == BAFX_OK);
  REQUIRE(bafx_set_enabled(a, 0) == BAFX_OK);
  REQUIRE(bafx_pointer(a, BAFX_DOWN, 4, 50, 42, 120) == BAFX_IGNORED);
  REQUIRE(bafx_set_enabled(a, 1) == BAFX_OK);
  REQUIRE(bafx_set_theme(a, 0x01000000) == BAFX_INVALID);
  REQUIRE(bafx_set_theme(a, 0xff8800) == BAFX_OK);
  REQUIRE(bafx_pointer(a, BAFX_DOWN, 4, 50, 42, 200) == BAFX_OK);
  REQUIRE(bafx_pointer(a, BAFX_CANCEL, 4, 0, 0, 0) == BAFX_OK);
  REQUIRE(bafx_pointer(a, BAFX_DOWN, 7, 50, 42, 240) == BAFX_OK);
  REQUIRE(bafx_blur(a) == BAFX_OK);
  REQUIRE(bafx_pointer(a, BAFX_UP, 7, 0, 0, 0) == BAFX_IGNORED);
  REQUIRE(bafx_clear(a) == BAFX_OK && !bafx_active(a));
  REQUIRE(bafx_render_rgba8(a, 260, tight, PACKED, 0) == BAFX_OK && blank(tight, sizeof tight));
  printf("C ABI v%u OK, %s\n", (unsigned)bafx_abi_version(), bafx_backend_name(a));
  result = EXIT_SUCCESS;
failed:
  bafx_destroy(a);
  bafx_destroy(b);
  bafx_destroy(NULL);
  return result;
}
