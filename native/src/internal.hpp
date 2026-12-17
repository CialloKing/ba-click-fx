#pragma once
#include "ClickFX.hpp"
#include <functional>
#include <array>
namespace ba {
struct Image {
  int width, height;
  const uint8_t *data;
};
extern const Image circleTex, ringTex, triangleTex, overlayTex, trailTex;
struct Clicks {
  virtual ~Clicks() = default;
  virtual void click(double x, double y, double scale, double time) = 0;
  virtual void shard(double x, double y, double scale, double time, int owner) = 0;
  virtual int count(int owner) const = 0;
  virtual void append(Frame &, double scale, double opacity, double clickTime, double trailTime) = 0;
  virtual bool active() const = 0;
  virtual void setTheme(uint32_t rgb) = 0;
};
std::array<double, 3> themeLinear(std::array<double, 3> linearRGB, uint32_t theme);
std::unique_ptr<Clicks> makeClicks(std::function<double()> random, uint32_t theme = 0x4ca7ff);
} // namespace ba
