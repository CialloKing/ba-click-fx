#pragma once
#include "ClickFX.hpp"
#include <optional>
namespace ba {
struct Options {
  bool clickEnabled = true, trailEnabled = true, trailAlways = false;
  double scale = 1, opacity = 1, clickTimeScale = 1, trailTimeScale = 1;
  double inputSamplingRate = 0, maxDpr = 1, bloomIntensity = 1.7;
  uint32_t theme = 0x4ca7ff;
  std::optional<uint32_t> seed; // fixed LCG for deterministic replays
};
// Per-window, single-threaded. Logical coordinates, monotonic milliseconds.
// Forward primary events without consuming them. Render on the same clock.
class Engine {
  struct State;
  std::unique_ptr<State> s;

public:
  explicit Engine(Options options = {});
  ~Engine();
  void resize(int width, int height, double dpr = 1);
  bool down(double x, double y, int id, double ms);
  bool move(double x, double y, int id, double ms);
  bool up(int id);
  bool cancel(int id);
  void blur();
  void clear();
  void setEnabled(bool enabled);
  void setReducedMotion(bool reduced);
  void setTheme(uint32_t rgb);
  bool active() const;
  // The returned frame belongs to this Engine. Render once even on expiry
  // to clear a retained texture. No GPU context is needed for simulation.
  const Frame &frame(double ms);
};
// Reference Screen compositor on opaque RGBA8 sRGB, in place.
void screen(std::span<uint8_t> background, std::span<const uint8_t> fx);
} // namespace ba
