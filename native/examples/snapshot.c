/* Windowless C example. Writes a 640x360 RGB image to the supplied path. */
#include "ba_clickfx.h"
#include <stdio.h>
#include <string.h>

enum { width = 640, height = 360, stride = 4 * width };
static uint8_t effect[height * stride], page[height * stride];

int main(int argc, char **argv) {
  bafx_options options;
  bafx_handle *handle = NULL;
  if (argc != 2) {
    fprintf(stderr, "usage: ba_snapshot output.ppm\n");
    return 2;
  }
  if (bafx_options_init(&options, sizeof options) != BAFX_OK)
    return 1;
  options.backend = BAFX_BACKEND_CPU;
  options.use_seed = 1;
  options.seed = 42609;
  memset(page, 24, sizeof page);
  for (size_t i = 3; i < sizeof page; i += 4)
    page[i] = 255;
  if (bafx_create(&options, &handle) != BAFX_OK || bafx_resize(handle, width, height, 1) != BAFX_OK ||
      bafx_pointer(handle, BAFX_DOWN, 1, 216, 185, 0) != BAFX_OK ||
      bafx_pointer(handle, BAFX_MOVE, 1, 320, 120, 24) != BAFX_OK ||
      bafx_pointer(handle, BAFX_MOVE, 1, 428, 195, 52) != BAFX_OK ||
      bafx_pointer(handle, BAFX_UP, 1, 0, 0, 55) != BAFX_OK ||
      bafx_render_rgba8(handle, 86, effect, sizeof effect, stride) != BAFX_OK ||
      bafx_screen_rgba8(handle, page, sizeof page, stride, effect, sizeof effect, stride) != BAFX_OK) {
    fprintf(stderr, "%s\n", bafx_error(handle));
    bafx_destroy(handle);
    return 1;
  }
  bafx_destroy(handle);
  FILE *out = fopen(argv[1], "wb");
  if (!out)
    return 1;
  fprintf(out, "P6\n%d %d\n255\n", width, height);
  for (size_t i = 0; i < sizeof page; i += 4) {
    if (fwrite(page + i, 1, 3, out) != 3) {
      fclose(out);
      return 1;
    }
  }
  return fclose(out) != 0;
}
