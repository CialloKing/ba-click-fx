// Pure C++ port of ba-click-fx's ClickWave, ShardParticle, WebGL2
// batch geometry and relative-oklch. See LICENSE and THIRD_PARTY_NOTICES.md.
#include "internal.hpp"
#include "click-data.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace ba {
namespace {
using namespace preset;
using RGB = std::array<double, 3>;
constexpr double tau = 2 * std::numbers::pi;
constexpr uint32_t defaultTheme = 0x4ca7ff;
constexpr double unit(double n) {
  return std::clamp(n, 0., 1.);
}
constexpr double mix(double a, double b, double t) {
  return a + (b - a) * t;
}
double linear(double gamma) {
  return gamma <= .04045 ? gamma / 12.92 : std::pow((gamma + .055) / 1.055, 2.4);
}

struct LCH {
  double L, C, h;
};
LCH toLCH(RGB c) {
  const auto [r, g, b] = c;
  const double l = std::cbrt(.4122214708 * r + .5363325363 * g + .0514459929 * b);
  const double m = std::cbrt(.2119034982 * r + .6806995451 * g + .1073969566 * b);
  const double s = std::cbrt(.0883024619 * r + .2817188376 * g + .6299787005 * b);
  const double u = 1.9779984951 * l - 2.428592205 * m + .4505937099 * s;
  const double v = .0259040371 * l + .7827717662 * m - .808675766 * s;
  const double C = std::hypot(u, v);
  return {.2104542553 * l + .793617785 * m - .0040720468 * s, C, C <= 1e-5 ? 0 : std::atan2(v, u)};
}

LCH colorLCH(uint32_t rgb) {
  auto channel = [rgb](int shift) { return linear(((rgb >> shift) & 255) / 255.); };
  return toLCH({channel(16), channel(8), channel(0)});
}
double cube(double v) {
  return v * v * v;
}
RGB toRGB(double L, double C, double hue) {
  const double a = C * std::cos(hue), b = C * std::sin(hue);
  const double l = cube(L + .3963377774 * a + .2158037573 * b);
  const double m = cube(L - .1055613458 * a - .0638541728 * b);
  const double s = cube(L - .0894841775 * a - 1.291485548 * b);
  return {4.0767416621 * l - 3.3077115913 * m + .2309699292 * s,
          -1.2684380046 * l + 2.6097574011 * m - .3413193965 * s,
          -.0041960863 * l - .7034186147 * m + 1.707614701 * s};
}
double normHue(double h) {
  return h - std::floor(h / tau) * tau;
}
bool inGamut(RGB c) {
  return std::all_of(c.begin(), c.end(), [](double v) { return v >= -1e-7 && v <= 1.0000001; });
}
} // namespace

// Both ends are *linear*, so avoid the intermediate sRGB encode/decode roundtrip.
std::array<double, 3> themeLinear(std::array<double, 3> src, uint32_t theme) {
  theme &= 0xffffff;
  if (theme == defaultTheme)
    return src;
  static const auto base = colorLCH(defaultTheme);
  const auto target = colorLCH(theme);
  const auto color = toLCH(src);
  if (target.L <= 1e-7 || color.L <= 1e-7)
    return {};
  const double L = target.L <= base.L || color.L <= base.L
                       ? color.L * target.L / base.L
                       : target.L + (color.L - base.L) * (1 - target.L) / (1 - base.L);
  const double h = normHue(color.h + (target.C <= 1e-5 ? 0 : normHue(target.h - base.h)));
  const double C = target.C <= 1e-5 || color.C <= 1e-5 ? 0 : color.C * (target.C / base.C);
  auto rgb = toRGB(L, C, h);
  if (!inGamut(rgb)) {
    double lo = 0, hi = C;
    for (int step = 0; step < 28; ++step) {
      const double mid = (lo + hi) / 2;
      if (inGamut(toRGB(L, mid, h)))
        lo = mid;
      else
        hi = mid;
    }
    rgb = toRGB(L, lo, h);
  }
  for (double &channel : rgb)
    channel = unit(channel);
  return rgb;
}

namespace {
enum class Interpolation { Linear, Smooth, Hermite };
double sample(std::span<const CurveKey> keys, double time, Interpolation mode = Interpolation::Hermite) {
  time = unit(time);
  if (time <= keys.front().time)
    return keys.front().value;
  for (size_t i = 1; i < keys.size(); ++i) {
    const auto &a = keys[i - 1];
    const auto &b = keys[i];
    if (time > b.time)
      continue;
    const double span = b.time - a.time;
    const double t = span > 0 ? (time - a.time) / span : 1;
    if (mode == Interpolation::Linear)
      return mix(a.value, b.value, t);
    const double t2 = t * t;
    if (mode == Interpolation::Smooth)
      return mix(a.value, b.value, t2 * (3 - 2 * t));
    const double t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * a.value + (t3 - 2 * t2 + t) * a.outSlope * span +
           (-2 * t3 + 3 * t2) * b.value + (t3 - t2) * b.inSlope * span;
  }
  return keys.back().value;
}

// The color keys are linearized and themed *before* interpolation.
struct Gradient {
  std::vector<ColorKey> keys;
  void set(std::span<const ColorKey> source, uint32_t theme) {
    keys.assign(source.begin(), source.end());
    for (auto &k : keys) {
      for (double &val : k.rgb)
        val = linear(val / 255.);
      k.rgb = themeLinear(k.rgb, theme);
    }
  }
  RGB get(double time) const {
    if (time <= keys.front().time)
      return keys.front().rgb;
    for (size_t i = 1; i < keys.size(); ++i) {
      const auto &a = keys[i - 1];
      const auto &b = keys[i];
      if (time > b.time)
        continue;
      const double t = (time - a.time) / (b.time - a.time);
      RGB rgb{};
      for (int j = 0; j < 3; ++j)
        rgb[j] = mix(a.rgb[j], b.rgb[j], t);
      return rgb;
    }
    return keys.back().rgb;
  }
};

struct Ring {
  double blend, radius, angle;
};
struct Wave {
  double x, y, last, age, diskAngle;
  std::array<Ring, rings::count> rings;
};
struct Particle {
  double x, y, vx, vy, last, age, lifetime, size;
  int frame, owner;
};

void advance(Wave &w, double now) {
  if (now <= w.last)
    return;
  const double dt = now - w.last;
  const double prev = w.age;
  w.last = now;
  w.age += dt;
  const double t = (prev + w.age) * .5 / rings::lifetimeMs;
  const double lo = sample(rings::angularVelocityMinKeys, t, Interpolation::Smooth);
  const double hi = sample(rings::angularVelocityMaxKeys, t, Interpolation::Smooth);
  for (auto &r : w.rings) {
    const double velocity =
        mix(lo, hi, r.blend) * rings::angularVelocityMultiplier * rings::rotationDirection;
    r.angle += velocity * (dt / 1000.);
  }
}

void advance(Particle &p, double now) {
  if (now <= p.last)
    return;
  const double dt = now - p.last;
  p.last = now;
  p.age += dt;
  p.x += p.vx * (dt / 1000.);
  p.y += p.vy * (dt / 1000.);
}

bool visible(const RGB &rgb) {
  return std::max({rgb[0], rgb[1], rgb[2]}) > 0;
}

// The original texture is top-down. Frame 1 only flips V, not the geometry.
constexpr int corners[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};

void appendDisk(Frame &f, const Wave &w, const Gradient &colors, double scale, double opacity) {
  const double t = w.age / disk::lifetimeMs;
  if (t >= 1)
    return;
  const double radius = disk::radius * sample(disk::sizeKeys, t) * scale;
  RGB rgb = colors.get(t);
  for (double &val : rgb)
    val = val * diskEmission * opacity;
  if (radius <= 0 || !visible(rgb))
    return;
  const auto [r, g, b] = rgb;
  const double a = unit(opacity * sample(disk::alphaKeys, t, Interpolation::Linear));
  const double cs = std::cos(w.diskAngle), sn = std::sin(w.diskAngle);
  for (const auto &[u, v] : corners) {
    const double x = u ? radius : -radius;
    const double y = v ? radius : -radius;
    f.disk.insert(f.disk.end(), {float(w.x + x * cs - y * sn), float(w.y + x * sn + y * cs), float(u),
                                 float(v), float(r), float(g), float(b), float(a)});
  }
}

void appendRings(Frame &f, const Wave &w, const Gradient &colors, double scale, double opacity) {
  const double t = w.age / rings::lifetimeMs;
  if (t >= 1)
    return;
  RGB rgb = colors.get(t);
  for (double &val : rgb)
    val = val * rings::hdrIntensity * opacity;
  if (!visible(rgb))
    return;
  const auto [r, g, b] = rgb;
  const double size = sample(rings::sizeKeys, t);
  const double threshold = unit(sample(rings::dissolveKeys, t));
  const double widthScale = mix(rings::widthStart, rings::widthEnd, t);
  const double uvSpan = rings::textureUvMax - rings::textureUvMin;
  // Preserve the original mesh seam, diagonal split, and single-precision
  // source vertex data. Rounding earlier shifts thresholded edge pixels.
  static const double seam = std::hypot(vertices[129][0], vertices[129][1]);
  static const double seamCos = vertices[129][0] / seam;
  static const double seamSin = vertices[129][1] / seam;
  for (const auto &ring : w.rings) {
    const double outer = ring.radius * size * scale;
    const double width = outer * rings::bandToOuterRadius * widthScale;
    const double radius = outer - width * .5;
    if (radius <= 0 || width <= 0)
      continue;
    const double inner = std::max(0., radius - width * .5);
    const double cs = std::cos(ring.angle), sn = std::sin(ring.angle);
    const auto base = static_cast<uint32_t>(f.ring.size() / 9);
    for (const auto &p : vertices) {
      const double u = (p[3] - UV_MIN) / (UV_MAX - UV_MIN);
      const double v = (p[4] - UV_MIN) / (UV_MAX - UV_MIN);
      const double s = (inner + width * v) / (v > .5 ? OUTER_RADIUS : 1.);
      const double x = (p[0] * seamCos + p[1] * seamSin) * s;
      const double y = (p[0] * seamSin - p[1] * seamCos) * s;
      const double texU = rings::textureUvMin + uvSpan * (rings::dissolveDirection >= 0 ? u : 1 - u);
      const double texV = rings::textureUvMin + uvSpan * v;
      f.ring.insert(f.ring.end(),
                    {float(w.x + x * cs - y * sn), float(w.y + x * sn + y * cs), float(texU),
                     float(texV), float(r), float(g), float(b), float(threshold), float(unit(opacity))});
    }
    for (auto i : indices)
      f.indices.push_back(base + i);
  }
}

void appendParticle(Frame &f, const Particle &p, const Gradient &colors, double scale, double opacity) {
  const double t = unit(p.age / p.lifetime);
  const double size = p.size * sample(shards::sizeKeys, t) * scale;
  const double a = unit(sample(shards::alphaKeys, t, Interpolation::Linear) * opacity);
  if (size <= 0 || a <= 0)
    return;
  RGB rgb = colors.get(t);
  static const RGB start = {linear(shards::startColor[0]), linear(shards::startColor[1]),
                            linear(shards::startColor[2])};
  for (int i = 0; i < 3; ++i)
    rgb[i] = rgb[i] * start[i] * shards::hdrIntensity;
  if (!visible(rgb))
    return;
  const auto [r, g, b] = rgb;
  for (const auto &[u, v] : corners) {
    const double x = p.x + (u ? size * .5 : -size * .5);
    const double y = p.y + (v ? size * .5 : -size * .5);
    f.triangle.insert(f.triangle.end(), {float(x), float(y), float(u), float(v ^ p.frame), float(r),
                                         float(g), float(b), float(a), float(shards::roundness)});
  }
}

class Simulation final : public Clicks {
  std::vector<Wave> waves;
  std::vector<Particle> particles;
  std::function<double()> random;
  Gradient diskColors, ringColors, shardColors;

  double uniform(double lo, double hi) { return mix(lo, hi, random()); }

  // Calls to the PRNG must stay in this order for deterministic playback.
  void spawn(double x, double y, double scale, double time, int owner) {
    const bool click = owner < 0;
    const double angle = random() * tau;
    const double radius = (click ? shards::clickRadius : shards::trailRadius) * scale;
    const double speed = (click ? uniform(shards::clickSpeedMin, shards::clickSpeedMax)
                                : uniform(shards::trailSpeedMin, shards::trailSpeedMax)) *
                         scale;
    const double lifetime = click ? uniform(shards::clickLifetimeMinMs, shards::clickLifetimeMaxMs)
                                  : uniform(shards::trailLifetimeMinMs, shards::trailLifetimeMaxMs);
    const int frame = random() < .5 ? 0 : 1;
    const double size = uniform(shards::sizeMin, shards::sizeMax);
    const double cs = std::cos(angle), sn = std::sin(angle);
    particles.push_back({x + cs * radius, y + sn * radius, cs * speed, sn * speed, time, 0, lifetime,
                         size, frame, owner});
  }

public:
  Simulation(std::function<double()> rng, uint32_t theme) : random(std::move(rng)) { setTheme(theme); }
  void setTheme(uint32_t rgb) override {
    diskColors.set(disk::colorKeys, rgb);
    ringColors.set(rings::colorKeys, rgb);
    shardColors.set(shards::colorKeys, rgb);
  }
  void click(double x, double y, double scale, double time) override {
    Wave w{x, y, time, 0, random() * tau, {}};
    for (auto &r : w.rings) {
      r.blend = random();
      r.radius = uniform(rings::radiusMin, rings::radiusMax);
      r.angle = random() * tau;
    }
    waves.push_back(w);
    for (int i = 0; i < shards::clickCount; ++i)
      spawn(x, y, scale, time, -1);
  }
  int count(int owner) const override {
    return static_cast<int>(std::count_if(particles.begin(), particles.end(),
                                          [owner](const Particle &p) { return p.owner == owner; }));
  }
  void shard(double x, double y, double scale, double time, int owner) override {
    if (owner >= 0 && count(owner) < shards::maxCount)
      spawn(x, y, scale, time, owner);
  }
  bool active() const override { return !waves.empty() || !particles.empty(); }
  void append(Frame &f, double scale, double opacity, double clickTime, double trailTime) override {
    for (auto &w : waves)
      advance(w, clickTime);
    for (auto &p : particles)
      advance(p, p.owner < 0 ? clickTime : trailTime);
    std::erase_if(waves,
                  [](const Wave &w) { return w.age >= std::max(rings::lifetimeMs, disk::lifetimeMs); });
    std::erase_if(particles, [](const Particle &p) { return p.age >= p.lifetime; });
    for (const auto &w : waves) {
      appendDisk(f, w, diskColors, scale, opacity);
      appendRings(f, w, ringColors, scale, opacity);
    }
    for (const auto &p : particles)
      appendParticle(f, p, shardColors, scale, opacity);
  }
};
} // namespace

std::unique_ptr<Clicks> makeClicks(std::function<double()> random, uint32_t theme) {
  return std::make_unique<Simulation>(std::move(random), theme);
}
} // namespace ba
