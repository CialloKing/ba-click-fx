#include "gl_egl.hpp"
#include "../src/gl_api.hpp"
#include "Engine.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

using namespace ba::test;
using namespace ba::gldetail;

int main(int argc, char **argv) try {
  bool desktop = argc > 1 && std::string_view(argv[1]) == "--desktop";
  EGL egl(desktop);
  egl.start(desktop);
  auto resolve = [&egl](const char *name) { return egl.resolve(name); };
  Api gl(resolve);
  if (gl.es == desktop)
    throw std::runtime_error("Incorrect EGL API");
  auto gpu = ba::makeGLFrom(resolve);
  std::printf("%s\n", gpu->name().c_str());
  ba::Options options;
  options.seed = 42609;
  ba::Engine engine(options);
  engine.resize(256, 144);
  engine.down(90, 50, 1, 0);
  engine.move(160, 100, 1, 15);
  engine.up(1);
  std::vector<uint8_t> pixels(256 * 144 * 4), bg(pixels.size(), 0), result(pixels.size());
  gl.ClearColor(.2f, .4f, .6f, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  gl.ReadPixels(0, 0, 256, 144, GL_RGBA, GL_UNSIGNED_BYTE, bg.data());
  gl.Enable(GL_SCISSOR_TEST);
  gl.Scissor(0, 0, 1, 1);
  gpu->render(engine.frame(16), pixels);
  if (!std::any_of(pixels.begin(), pixels.end(), [](auto v) { return v > 0; }))
    throw std::runtime_error("Empty click frame");
  gpu->composite(0);
  gl.ReadPixels(0, 0, 256, 144, GL_RGBA, GL_UNSIGNED_BYTE, result.data());
  if (!gl.IsEnabled(GL_SCISSOR_TEST) || gl.GetError())
    throw std::runtime_error("GL state not restored");
  int worst = 0;
  for (int y = 0; y < 144; ++y)
    for (int x = 0; x < 256 * 4; ++x) {
      int i = y * 256 * 4 + x;
      int src = pixels[(143 - y) * 256 * 4 + x];
      int expected = src + (bg[i] * (255 - src) + 127) / 255;
      worst = std::max(worst, std::abs(expected - int(result[i])));
    }
  std::printf("Screen max error %d\n", worst);
  if (worst > 1)
    throw std::runtime_error("Screen blend");
  gpu->render(engine.frame(1024), pixels);
  if (std::any_of(pixels.begin(), pixels.end(), [](auto v) { return v != 0; }))
    throw std::runtime_error("Expired frame not cleared");
} catch (const Unavailable &error) {
  std::fprintf(stderr, "%s\n", error.what());
  return 77;
} catch (const std::exception &error) {
  std::fprintf(stderr, "%s\n", error.what());
  return 1;
}
