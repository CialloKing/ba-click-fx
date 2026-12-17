#include "Engine.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

static void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
static void checkPayload(std::span<const uint8_t> bytes) {
  bool lit = false;
  for (size_t i = 0; i < bytes.size(); i += 4) {
    auto peak = std::max({bytes[i], bytes[i + 1], bytes[i + 2]});
    require(peak <= bytes[i + 3], "RGB exceeds premultiplied capacity");
    lit |= peak > 0;
  }
  require(lit, "empty software payload");
}
int main() try {
  auto cpu = ba::makeSoftware();
  require(!cpu->texture(), "unexpected initial image");
  ba::Options o;
  o.maxDpr = 1.5;
  o.seed = 42609;
  ba::Engine e(o);
  e.resize(361, 243, 1.5);
  std::vector<uint8_t> pixels(542 * 365 * 4, 255);
  cpu->render(e.frame(0), pixels);
  require(std::all_of(pixels.begin(), pixels.end(), [](auto x) { return x == 0; }), "uncleared pixels");
  e.down(124, 75, 1, 10);
  e.move(310, 200, 1, 30);
  e.up(1);
  auto f = e.frame(55);
  cpu->render(f, pixels);
  checkPayload(pixels);
  cpu->render(f, {});
  auto *borrowed = reinterpret_cast<const uint8_t *>(cpu->texture());
  require(borrowed && std::equal(pixels.begin(), pixels.end(), borrowed), "unstable replay");
  auto bright = pixels;
  f.intensity = 0;
  cpu->render(f, pixels);
  checkPayload(pixels);
  require(pixels != bright, "missing bloom");
  f.disk.clear();
  f.ring.clear();
  f.indices.clear();
  f.triangle.clear();
  cpu->render(f, pixels);
  checkPayload(pixels);
  f.trail.clear();
  f.width = 5;
  f.height = 3;
  f.dpr = 1;
  f.emission = {0, 0, 1, 0, 0, 1, 4, 0, 1, 0, 0, 1, 0, 2, 1, 0, 0, 1};
  pixels.resize(5 * 3 * 4);
  cpu->render(f, pixels);
  require(pixels[0] == 255 && pixels[1] == 0 && pixels[3] == 255 && pixels[40] == 0,
          "orientation or color");
  bool rejected = false;
  try {
    cpu->render(f, std::span<uint8_t>(pixels).first(12));
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  require(rejected, "short buffer accepted");
  rejected = false;
  f.indices = {0, 1, 2};
  try {
    cpu->render(f, pixels);
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  require(rejected, "invalid ring indices accepted");
  e.resize(1, 1);
  cpu->render(e.frame(999), pixels);
  require(pixels[3] == 0, "retained expired effect");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << "\n";
  return 1;
}
