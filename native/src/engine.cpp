// ba-click-fx manual-input contract and textured TrailRenderer path.
#include "Engine.hpp"
#include "internal.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <stdexcept>

namespace ba {
namespace {
struct Vec {
  double x = 0, y = 0;
  Vec operator+(Vec b) const { return {x + b.x, y + b.y}; }
  Vec operator-(Vec b) const { return {x - b.x, y - b.y}; }
  Vec operator*(double k) const { return {x * k, y * k}; }
  double length() const { return std::hypot(x, y); }
  double cross(Vec b) const { return x * b.y - y * b.x; }
  double dot(Vec b) const { return x * b.x + y * b.y; }
};
struct Point {
  Vec pos;
  double birth;
};
using Stroke = std::vector<Point>;
// Keep one real sample before the lifetime boundary. Never use the interpolated
// render-only point as input for subsequent subdivisions or shard spawning.
Stroke clip(Stroke &p, double cutoff) {
  if (p.empty() || p.back().birth <= cutoff) {
    p.clear();
    return {};
  }
  auto it = std::lower_bound(p.begin(), p.end(), cutoff, [](auto &a, double b) { return a.birth < b; });
  if (it == p.begin())
    return p;
  p.erase(p.begin(), it - 1);
  if (p[1].birth == cutoff)
    return Stroke(p.begin() + 1, p.end());
  auto out = p;
  out[0] = {p[0].pos + (p[1].pos - p[0].pos) * ((cutoff - p[0].birth) / (p[1].birth - p[0].birth)),
            cutoff};
  return out;
}
struct Segment {
  Vec tangent, normal, aL, aR, bL, bR, inner;
  double length = 0;
  int side = 0;
  std::array<Vec, 6> arc;
};
void join(Segment &a, Segment &b, Vec p, double r) {
  constexpr double eps = 1e-6;
  double turn = a.tangent.cross(b.tangent);
  if (std::abs(turn) <= eps)
    return;
  int side = turn > 0 ? 1 : -1;
  Vec pa = p + a.normal * (r * side), pb = p + b.normal * (r * side);
  Vec inner = pa + a.tangent * ((pb - pa).cross(b.tangent) / turn);
  Vec offset = inner - p;
  double u = offset.dot(a.tangent), v = offset.dot(b.tangent);
  if (offset.length() > 4 * r || u < -a.length - eps || u > eps || v < -eps || v > b.length + eps)
    return;
  double angle = std::atan2(turn, a.tangent.dot(b.tangent));
  double start = std::atan2(a.normal.y * (-side), a.normal.x * (-side));
  for (int k = 0; k <= 5; ++k) {
    double t = start + angle * k / 5;
    a.arc[k] = p + Vec{std::cos(t), std::sin(t)} * r;
  }
  a.inner = inner;
  a.side = side;
  if (side > 0) {
    a.bL = b.aL = inner;
    a.bR = a.arc.front();
    b.aR = a.arc.back();
  } else {
    a.bR = b.aR = inner;
    a.bL = a.arc.front();
    b.aL = a.arc.back();
  }
}
struct Sample {
  double u, coverage;
  std::array<double, 3> rgb;
};
Sample material(double p, uint32_t theme) {
  double t = std::clamp((p - .248532) / (.97941558 - .248532), 0., 1.);
  double coverage = std::clamp(t * t * t * (t * (t * 6 - 15) + 10), 0., 1.);
  // Trail gradient keys are already linear. Map theme after interpolation.
  bool first = p <= .5794156;
  double f = first ? p / .5794156 : std::min(1., (p - .5794156) / (.97941558 - .5794156));
  double g = first ? 24.191827 * f : 24.191827 + (99.598249 - 24.191827) * f;
  double b = first ? 72 * f : 72 + (255 - 72) * f;
  auto color = themeLinear({0, g / 255, b / 255}, theme);
  for (double &channel : color)
    channel *= 23.968628;
  return {1 - p, coverage, color};
}
void ribbon(Frame &frame, const Stroke &points, double scale, const Options &cfg) {
  const size_t n = points.size();
  if (n < 2 || cfg.opacity <= 0)
    return;
  const double r = 2.7 * scale * .5;
  std::vector<Segment> seg(n);
  std::vector<double> d(n);
  size_t first = 0, last = 0;
  for (size_t i = 1; i < n; ++i) {
    Vec a = points[i - 1].pos, b = points[i].pos, delta = b - a;
    double length = delta.length();
    d[i] = d[i - 1] + length;
    if (length <= 1e-6)
      continue;
    if (!first)
      first = i;
    last = i;
    auto &s = seg[i];
    s.length = length;
    s.tangent = {delta.x / length, delta.y / length};
    s.normal = {-s.tangent.y, s.tangent.x};
    Vec off = s.normal * r;
    s.aL = a + off;
    s.aR = a - off;
    s.bL = b + off;
    s.bR = b - off;
    if (seg[i - 1].length > 0)
      join(seg[i - 1], s, a, r);
  }
  if (!first)
    return;
  std::vector<Sample> samples;
  samples.reserve(n);
  for (double distance : d)
    samples.push_back(material(distance / d.back(), cfg.theme));
  struct Vertex {
    Vec p;
    size_t i;
    double v;
  };
  auto triangle = [&](Vertex a, Vertex b, Vertex c) {
    if (std::max({samples[a.i].coverage, samples[b.i].coverage, samples[c.i].coverage}) <= 0)
      return;
    for (auto [pos, i, v] : {a, b, c}) {
      auto &m = samples[i];
      for (double x : {pos.x, pos.y, m.u, v, m.rgb[0], m.rgb[1], m.rgb[2], cfg.opacity, m.coverage})
        frame.trail.push_back(float(x));
    }
  };
  for (size_t i = first; i <= last; ++i) {
    auto &s = seg[i];
    if (!s.length)
      continue;
    triangle({s.aL, i - 1, 1}, {s.bL, i, 1}, {s.bR, i, 0});
    triangle({s.aL, i - 1, 1}, {s.bR, i, 0}, {s.aR, i - 1, 0});
  }
  for (size_t i = first; i < last; ++i) {
    auto &s = seg[i];
    if (!s.side)
      continue;
    double v = s.side > 0 ? 1. : 0.;
    for (size_t j = 1; j < s.arc.size(); ++j)
      triangle({s.inner, i, v}, {s.arc[j - 1], i, 1 - v}, {s.arc[j], i, 1 - v});
  }
  auto &a = seg[first];
  auto &b = seg[last];
  triangle({a.aL, first - 1, 1}, {a.aR, first - 1, 0},
           {points[first - 1].pos - a.tangent * r, first - 1, .5});
  triangle({b.bL, last, 1}, {points[last].pos + b.tangent * r, last, .5}, {b.bR, last, 0});
}
bool positive(double n) {
  return std::isfinite(n) && n > 0;
}
} // namespace
struct Engine::State {
  Options cfg;
  uint32_t rng;
  Frame out;
  std::unique_ptr<Clicks> clicks;
  bool enabled = true, reduced = false, hover = false;
  std::optional<int> pointer;
  int owner = 0;
  Vec last;
  double lastTime = 0, sample = 0, carry = 0, ct = 0, tt = 0;
  std::optional<double> previous;
  std::vector<Stroke> strokes;
  explicit State(Options opt) : cfg(opt), rng(opt.seed ? *opt.seed : std::random_device{}()) {
    if (!positive(cfg.scale) || cfg.scale > 1e6 || !positive(cfg.maxDpr) || cfg.maxDpr < 1 ||
        !(cfg.opacity >= 0 && cfg.opacity <= 1) || !positive(cfg.clickTimeScale) ||
        !positive(cfg.trailTimeScale) || !(cfg.inputSamplingRate >= 0) ||
        !std::isfinite(cfg.inputSamplingRate) || !(cfg.bloomIntensity >= 0) ||
        !std::isfinite(cfg.bloomIntensity))
      throw std::invalid_argument("invalid click effect options");
    out.intensity = cfg.bloomIntensity;
    reset();
  }
  void reset() {
    strokes.clear();
    pointer.reset();
    hover = false;
    previous.reset();
    tt = ct = 0;
    clicks = makeClicks(
        [this] {
          rng = 1664525u * rng + 1013904223u;
          return double(rng) / 4294967296.;
        },
        cfg.theme);
  }
  bool allowed() const { return enabled && !reduced; }
  double scale() const { return cfg.scale * (out.height / 1080.); }
  Vec clamp(Vec p) const {
    return {std::clamp(p.x, 0., double(out.width)), std::clamp(p.y, 0., double(out.height))};
  }
  void tick(double ms) {
    if (!std::isfinite(ms))
      throw std::invalid_argument("non-finite timestamp");
    if (previous && ms <= *previous)
      return;
    double dt = ms - previous.value_or(ms);
    ct += dt * cfg.clickTimeScale;
    tt += dt * cfg.trailTimeScale;
    previous = ms;
  }
  void start(Vec pos, int id, double ms, bool isHover) {
    pointer = id;
    hover = isHover;
    last = pos;
    lastTime = tt;
    sample = ms;
    carry = 0;
    owner = owner == std::numeric_limits<int>::max() ? 1 : owner + 1;
    if (cfg.trailEnabled) {
      strokes.push_back({{pos, tt}});
      if (hover)
        strokes.back().push_back({pos + Vec{pos.x < out.width ? .5 : -.5, 0}, tt});
    }
    if (!hover && cfg.clickEnabled)
      clicks->click(pos.x, pos.y, scale(), ct);
  }
  bool release(int id, bool discard) {
    if (pointer != id)
      return false;
    if (cfg.trailEnabled && (discard || strokes.back().size() < 2))
      strokes.pop_back();
    pointer.reset();
    hover = false;
    return true;
  }
  void append(Vec pos) {
    auto &p = strokes.back();
    if (p.empty() || (p.size() == 1 && tt - p[0].birth >= 300)) {
      lastTime = tt;
      carry = 0;
      p = {{last, tt}};
    }
    Vec delta = pos - last;
    double len = delta.length(), step = std::max(.5, 5.4 * scale());
    if (len < step)
      return;
    int count = int(std::min(512., std::floor(len / step)));
    double begin = p.size() == 1 ? tt : lastTime;
    if (p.size() == 1)
      p[0].birth = tt;
    for (int i = 1; i <= count; ++i) {
      double f = double(i) / count;
      p.push_back({last + delta * f, begin + (tt - begin) * f});
    }
    double spacing = std::max(1., 108 * scale());
    int alive = clicks->count(owner);
    for (double d = spacing - carry; d <= len && alive < 50; d += spacing, ++alive) {
      double f = d / len;
      Vec xy = last + delta * f;
      clicks->shard(xy.x, xy.y, scale(), lastTime + (tt - lastTime) * f, owner);
    }
    carry = std::fmod(carry + len, spacing);
    last = pos;
    lastTime = tt;
  }
};
Engine::Engine(Options opt) : s(std::make_unique<State>(opt)) {
}
Engine::~Engine() = default;
void Engine::resize(int w, int h, double dpr) {
  double factor = std::clamp(std::min(dpr, s->cfg.maxDpr), 1., 4.);
  if (w < 1 || h < 1 || !positive(dpr) || std::round(w * factor) < 1 || std::round(h * factor) < 1 ||
      std::round(w * factor) > 16384 || std::round(h * factor) > 16384)
    throw std::invalid_argument("invalid viewport");
  s->out.width = w;
  s->out.height = h;
  s->out.dpr = factor;
}
bool Engine::down(double x, double y, int id, double ms) {
  if (!s->allowed() || (s->pointer && !s->hover) || !std::isfinite(x) || !std::isfinite(y))
    return false;
  s->tick(ms);
  if (s->hover)
    s->release(*s->pointer, false);
  s->start(s->clamp({x, y}), id, ms, false);
  return true;
}
bool Engine::move(double x, double y, int id, double ms) {
  if (!s->allowed() || !s->cfg.trailEnabled || !std::isfinite(x) || !std::isfinite(y))
    return false;
  s->tick(ms);
  Vec p = s->clamp({x, y});
  if (!s->pointer && s->cfg.trailAlways) {
    s->start(p, id, ms, true);
    return true;
  }
  if (s->pointer != id)
    return false;
  if (s->cfg.inputSamplingRate > 0 && ms - s->sample < 1000 / s->cfg.inputSamplingRate)
    return true;
  s->sample = ms;
  s->append(p);
  return true;
}
bool Engine::up(int id) {
  return s->release(id, false);
}
bool Engine::cancel(int id) {
  return s->release(id, true);
}
void Engine::blur() {
  if (s->pointer)
    cancel(*s->pointer);
}
void Engine::clear() {
  s->reset();
}
void Engine::setEnabled(bool e) {
  if (s->enabled != e) {
    s->enabled = e;
    if (!e)
      clear();
  }
}
void Engine::setReducedMotion(bool r) {
  if (s->reduced != r) {
    s->reduced = r;
    if (r)
      clear();
  }
}
void Engine::setTheme(uint32_t rgb) {
  s->cfg.theme = rgb;
  s->clicks->setTheme(rgb);
}
bool Engine::active() const {
  return s->clicks->active() ||
         std::any_of(s->strokes.begin(), s->strokes.end(), [](auto &p) { return p.size() > 1; });
}
const Frame &Engine::frame(double ms) {
  s->tick(ms);
  auto &f = s->out;
  f.disk.clear();
  f.ring.clear();
  f.triangle.clear();
  f.trail.clear();
  f.indices.clear();
  f.emission.clear();
  auto &strokes = s->strokes;
  for (auto it = strokes.begin(); it != strokes.end();) {
    auto render = clip(*it, s->tt - 300);
    if (render.size() < 2 && (!s->pointer || it + 1 != strokes.end()))
      it = strokes.erase(it);
    else {
      ribbon(f, render, s->scale(), s->cfg);
      ++it;
    }
  }
  s->clicks->append(f, s->scale(), s->cfg.opacity, s->ct, s->tt);
  return f;
}
void screen(std::span<uint8_t> bg, std::span<const uint8_t> fx) {
  if (bg.size() != fx.size() || bg.size() % 4)
    throw std::invalid_argument("expected equal RGBA8 buffers");
  for (size_t i = 0; i < bg.size(); i += 4)
    for (size_t c = i; c < i + 3; ++c)
      bg[c] = uint8_t(255 - ((255 - bg[c]) * (255 - fx[c]) + 127) / 255);
}
} // namespace ba
