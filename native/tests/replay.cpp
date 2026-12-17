#include <Engine.hpp>
#ifdef BAFX_TEST_EGL
#include "gl_egl.hpp"
#endif
#include <Press.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
void check(bool valid) {
  if (!valid)
    throw std::runtime_error("test assertion failed");
}
void selfTest() {
  ba::Press press;
  press.set(true, 0);
  check(press.scale(0) == 1 && press.scale(167) == .95);
  double halfway = press.scale(83.5);
  check(halfway > .95 && halfway < .97);
  press.set(false, 83.5);
  check(halfway == press.scale(83.5) && press.scale(251) == 1);
  press.set(true, 260, true, true);
  check(press.scale(260) == .95);
  press.set(true, 270, false);
  check(press.scale(270) == 1);
  ba::Engine e;
  e.resize(640, 360, 2);
  check(!e.active() && !e.move(0, 0, 3, 0));
  check(e.down(20, 20, 1, 0) && !e.down(25, 25, 2, 0) && !e.up(2));
  check(e.frame(16).dpr == 1 && !e.frame(16).disk.empty());
  check(e.move(200, 120, 1, 20) && !e.frame(20).trail.empty());
  e.blur();
  check(e.frame(24).trail.empty() && !e.up(1));
  e.setEnabled(false);
  check(!e.active() && !e.down(1, 1, 1, 40) && e.frame(41).disk.empty());
  e.setEnabled(true);
  e.setReducedMotion(true);
  check(!e.down(1, 1, 1, 60));
  e.setReducedMotion(false);
  check(e.down(1, 1, 1, 80) && e.up(1));
  check(!e.frame(90).ring.empty());
  e.resize(501, 421);
  e.setTheme(0xff0011);
  check(e.frame(100).width == 501);
  check(e.frame(810).ring.empty() && !e.active());
  std::vector<uint8_t> dst = {0, 255, 128, 255}, fx = {123, 100, 128, 200};
  ba::screen(dst, fx);
  check(dst == std::vector<uint8_t>({123, 255, 192, 255}));
}
template <class V> void field(std::ofstream &out, const V &v) {
  uint32_t n = uint32_t(v.size());
  out.write((char *)&n, 4);
  if (n)
    out.write((const char *)v.data(), n * 4);
}
int main(int argc, char **argv) try {
  if (argc == 1) {
    selfTest();
    return 0;
  }
  if (argc != 4)
    throw std::runtime_error("ba_replay core|cpu|gl|gles|egl|d3d|warp sequence.txt output-directory");
  std::string mode = argv[1];
#ifdef BAFX_TEST_EGL
  std::unique_ptr<ba::test::EGL> egl;
#endif
  std::unique_ptr<ba::Renderer> gpu;
  if (mode == "cpu")
    gpu = ba::makeSoftware();
#ifdef BAFX_TEST_EGL
  if (mode == "gles" || mode == "egl") {
    const bool desktop = mode == "egl";
    egl = std::make_unique<ba::test::EGL>(desktop);
    egl->start(desktop);
    gpu = ba::makeGLFrom([&](const char *name) { return egl->resolve(name); });
  }
#endif
#ifdef BAFX_D3D11
  if (mode == "d3d" || mode == "warp")
    gpu = ba::makeD3D(mode == "warp");
#endif
#ifdef BAFX_WGL
  if (mode == "gl")
    gpu = ba::makeGL();
#endif
  if (!gpu && mode != "core")
    throw std::runtime_error("backend not built");
  if (gpu)
    std::cout << gpu->name() << "\n";
  std::ifstream input(argv[2]);
  fs::path dir = argv[3];
  fs::create_directories(dir);
  int w, h, id;
  double x, y, dpr;
  unsigned seed;
  char op;
  int ms;
  ba::Options o;
  check(bool(input >> w >> h >> dpr >> seed >> o.theme >> o.scale >> o.opacity >> o.clickTimeScale >>
             o.trailTimeScale >> o.trailAlways));
  o.seed = seed;
  o.maxDpr = dpr;
  ba::Engine engine(o);
  engine.resize(w, h, dpr);
  std::vector<uint8_t> pixels(size_t(std::round(w * dpr)) * size_t(std::round(h * dpr)) * 4);
  while (input >> ms >> op >> x >> y >> id) {
    switch (op) {
    case 'd':
      engine.down(x, y, id, ms);
      break;
    case 'm':
      engine.move(x, y, id, ms);
      break;
    case 'u':
      engine.up(id);
      break;
    case 'c':
      engine.cancel(id);
      break;
    case 'f': {
      auto &f = engine.frame(ms);
      std::ofstream geo(dir / (std::to_string(ms) + ".geom"), std::ios::binary);
      field(geo, f.disk);
      field(geo, f.ring);
      field(geo, f.triangle);
      field(geo, f.trail);
      field(geo, f.emission);
      field(geo, f.indices);
      geo.close();
      check(bool(geo));
      if (gpu) {
        gpu->render(f, pixels);
        std::ofstream out(dir / (std::to_string(ms) + ".rgba"), std::ios::binary);
        out.write((const char *)pixels.data(), pixels.size());
        out.close();
        check(bool(out));
      }
      break;
    }
    default:
      throw std::runtime_error("unknown operation");
    }
  }
  check(input.eof());
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << "\n";
  return 1;
}
