#pragma once
#include <algorithm>
namespace ba {
// Optional local .ba-button transform. The hit rectangle never changes.
// Each control owns its state, entirely separate from the window-wide particles.
class Press {
  double from = 0, to = 0, start = 0, duration = 0;
  static double bezier(double u, double a, double b) {
    double v = 1 - u;
    return 3 * v * v * u * a + 3 * v * u * u * b + u * u * u;
  }
  double progress(double ms) const {
    if (duration <= 0 || ms >= start + duration)
      return to;
    if (ms <= start)
      return from;
    double t = (ms - start) / duration, lo = 0, hi = 1;
    for (int k = 0; k < 36; ++k) {
      double u = (lo + hi) * .5;
      if (bezier(u, .42, .12) < t)
        lo = u;
      else
        hi = u;
    }
    return from + (to - from) * bezier((lo + hi) * .5, .34, 1.);
  }

public:
  // Set pressed=false on release, pointer cancellation or focus loss.
  void set(bool pressed, double ms, bool enabled = true, bool reduced = false) {
    double next = pressed && enabled ? 1. : 0.;
    if (reduced || !enabled) {
      from = to = next;
      duration = 0;
      return;
    }
    if (to == next)
      return;
    from = progress(ms);
    start = ms;
    to = next;
    // CSS reversing-shortening for an interrupted two-state transition.
    duration = 167. * (next ? 1. - from : from);
  }
  double scale(double ms) const { return 1. - .05 * progress(ms); }
};
} // namespace ba
