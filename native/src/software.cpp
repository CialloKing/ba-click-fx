// Portable CPU implementation of ba-click-fx's independent WebGL2
// payload. Models a single-sample GPU with 8-bit subpixel precision. Hardware
// interpolation, rasterization, FP16 rounding and sRGB tables can vary.
#include "internal.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace ba {
namespace {
float unit(float x) {
  return std::clamp(x, 0.f, 1.f);
}
float smooth(float t) {
  t = unit(t);
  return t * t * (3 - 2 * t);
}
float linear(double v) {
  if (v <= .04045)
    return float(std::max(0., v) / 12.92);
  return float(v < 1 ? std::pow((v + .055) / 1.055, 2.4) : std::pow(v, 2.2));
}
float srgb(float v) {
  if (v <= .0031308f)
    return std::max(v, 0.f) * 12.92f;
  if (v >= 1)
    return 1;
  return 1.055f * std::pow(v, 1.f / 2.4f) - .055f;
}
// Emulate an RGBA16F store. All radiance and coverage terms are non-negative.
float half(float v) {
  v = std::min(65504.f, std::max(0.f, v));
  if constexpr (sizeof(float) == 4 && std::numeric_limits<float>::is_iec559) {
    if (v < 0x1p-14f)
      return (v + .5f) - .5f;
    auto bits = std::bit_cast<uint32_t>(v);
    return std::bit_cast<float>((bits + 4095u + ((bits >> 13) & 1u)) & ~8191u);
  }
  return v;
}
struct Color {
  float r = 0, g = 0, b = 0, a = 0;
  Color operator+(Color o) const { return {r + o.r, g + o.g, b + o.b, a + o.a}; }
  Color operator-(Color o) const { return {r - o.r, g - o.g, b - o.b, a - o.a}; }
  Color operator*(float k) const { return {r * k, g * k, b * k, a * k}; }
  Color store() const { return {half(r), half(g), half(b), half(a)}; }
  float peak() const { return std::max({r, g, b}); }
};
Color mix(Color x, Color y, float t) {
  return x + (y - x) * t;
}
struct Axis {
  int i, j;
  float t;
};
Axis sampleCoords(float uv, int size, bool wrap) {
  uv = wrap ? uv - std::floor(uv) : unit(uv);
  // Round the fractional texel address to the nearest 1/256.
  float x = uv * size - .5f;
  int i = int(std::floor(x));
  float t = std::nearbyint((x - i) * 256.f) / 256.f;
  if (wrap)
    return {i < 0 ? size - 1 : i, i + 1 >= size ? 0 : i + 1, t};
  return {std::max(0, i), std::min(size - 1, i + 1), t};
}
Color texture(const Image &img, float u, float v, bool wrap) {
  static const auto lut = [] {
    std::array<float, 256> a{};
    for (int i = 0; i < 256; ++i)
      a[i] = linear(i / 255.);
    return a;
  }();
  auto x = sampleCoords(u, img.width, wrap), y = sampleCoords(v, img.height, wrap);
  auto read = [&](int col, int row) {
    auto *p = img.data + 4 * (row * img.width + col);
    return Color{lut[p[0]], lut[p[1]], lut[p[2]], p[3] / 255.f};
  };
  return mix(mix(read(x.i, y.i), read(x.j, y.i), x.t), mix(read(x.i, y.j), read(x.j, y.j), x.t), y.t);
}
float ringAlpha(float u, float v) {
  auto x = sampleCoords(u, ringTex.width, false), y = sampleCoords(v, ringTex.height, false);
  // Fixed-point UNORM filtering, with the original hard dissolve threshold.
  auto column = [&](int i) {
    int a = ringTex.data[ringTex.width * y.i + i], b = ringTex.data[ringTex.width * y.j + i];
    return std::floor((a + (b - a) * y.t) * 257.f);
  };
  return std::floor(column(x.i) * (1 - x.t) + column(x.j) * x.t) / 65535.f;
}

struct Rect {
  int l, t, r, b;
  bool empty() const { return l >= r || t >= b; }
  Rect unite(Rect o) const {
    if (o.empty())
      return *this;
    if (empty())
      return o;
    return {std::min(l, o.l), std::min(t, o.t), std::max(r, o.r), std::max(b, o.b)};
  }
  Rect clip(int w, int h) const {
    return {std::max(l, 0), std::max(t, 0), std::min(r, w), std::min(b, h)};
  }
};
// Each pass keeps full-window UV coordinates but allocates only a conservative
// nonzero rectangle with a one-texel transparent border for bilinear filtering.
struct Surface {
  int w = 0, h = 0, pitch = 0;
  Rect area{};
  std::vector<Color> data;
  void reset(int width, int height, Rect bounds) {
    w = width;
    h = height;
    area = bounds.clip(w, h);
    if (area.empty()) {
      area = {};
      data.clear();
      return;
    }
    pitch = area.r - area.l + 2;
    data.assign(size_t(pitch) * (area.b - area.t + 2), {});
  }
  Color &at(int x, int y) { return data[size_t(y - area.t + 1) * pitch + x - area.l + 1]; }
  Color read(int x, int y) const {
    if (x < area.l || y < area.t || x >= area.r || y >= area.b)
      return {};
    return data[size_t(y - area.t + 1) * pitch + x - area.l + 1];
  }
  Rect support(int width, int height, float offset) const {
    if (area.empty())
      return {};
    float dx = float(width) / w, dy = float(height) / h;
    return Rect{int(std::floor((area.l - 1 - offset) * dx)), int(std::floor((area.t - 1 - offset) * dy)),
                int(std::ceil((area.r + 1 + offset) * dx)), int(std::ceil((area.b + 1 + offset) * dy))}
        .clip(width, height);
  }
};
struct Taps {
  Axis a, b;
};
Taps taps(int i, int output, int input, float offset, int start, int end, int step) {
  float u = (i + .5f) / output;
  auto local = [&](float addr) {
    Axis axis = sampleCoords(addr, input, false);
    axis.i = (std::clamp(axis.i, start - 1, end) - start + 1) * step;
    axis.j = (std::clamp(axis.j, start - 1, end) - start + 1) * step;
    return axis;
  };
  return {local(u - offset / input), local(u + offset / input)};
}
template <class Fn> void box(const Surface &src, int w, int h, float offset, Rect bounds, Fn write) {
  if (bounds.empty())
    return;
  if (src.area.empty()) {
    for (int y = bounds.t; y < bounds.b; ++y)
      for (int x = bounds.l; x < bounds.r; ++x)
        write(x, y, Color{});
    return;
  }
  std::vector<Taps> columns;
  columns.reserve(bounds.r - bounds.l);
  for (int x = bounds.l; x < bounds.r; ++x)
    columns.push_back(taps(x, w, src.w, offset, src.area.l, src.area.r, 1));
  for (int y = bounds.t; y < bounds.b; ++y) {
    Taps ys = taps(y, h, src.h, offset, src.area.t, src.area.b, src.pitch);
    for (int x = bounds.l; x < bounds.r; ++x) {
      auto xs = columns[x - bounds.l];
      auto pair = [&](int j) {
        auto *row = src.data.data() + j;
        return mix(row[xs.a.i], row[xs.a.j], xs.a.t) + mix(row[xs.b.i], row[xs.b.j], xs.b.t);
      };
      Color top = mix(pair(ys.a.i), pair(ys.a.j), ys.a.t);
      Color bottom = mix(pair(ys.b.i), pair(ys.b.j), ys.b.t);
      write(x, y, (top + bottom) * .25f);
    }
  }
}

struct Point {
  float x, y;
  Point operator-(Point b) const { return {x - b.x, y - b.y}; }
  Point operator*(float k) const { return {x * k, y * k}; }
  float cross(Point b) const { return x * b.y - y * b.x; }
  float dot(Point b) const { return x * b.x + y * b.y; }
};
float distance(Point p, float rounding) {
  float k = 1 - rounding;
  if (k <= 0)
    return std::sqrt(p.dot(p)) - 1;
  k = std::max(k, 1e-6f);
  p = p * (1 / k);
  constexpr Point vertices[] = {{-.9609375f, -.7265625f}, {.9609375f, -.7265625f}, {0, .9140625f}};
  float d = 1e20f;
  bool inside = true;
  for (int i = 0; i < 3; ++i) {
    Point edge = vertices[(i + 1) % 3] - vertices[i], r = p - vertices[i];
    Point nearest = r - edge * unit(r.dot(edge) / edge.dot(edge));
    d = std::min(d, nearest.dot(nearest));
    inside &= edge.cross(r) >= 0;
  }
  return std::sqrt(d) * (inside ? -k : k) - rounding;
}
enum class Kind { Disk, Trail, Emission, Ring, Shard };
struct Attr {
  float u = 0, v = 0, r = 0, g = 0, b = 0, a = 0, k = 0;
  Attr operator-(Attr o) const {
    return {u - o.u, v - o.v, r - o.r, g - o.g, b - o.b, a - o.a, k - o.k};
  }
  Attr operator+(Attr o) const {
    return {u + o.u, v + o.v, r + o.r, g + o.g, b + o.b, a + o.a, k + o.k};
  }
  Attr operator*(float s) const { return {u * s, v * s, r * s, g * s, b * s, a * s, k * s}; }
};
struct Vertex {
  Point pos;
  Attr data;
};
struct Fixed {
  int64_t x, y;
  explicit Fixed(Point p)
      : x(int64_t(std::nearbyint(p.x * 256))), y(int64_t(std::nearbyint(p.y * 256))) {}
};
struct Edge {
  int64_t dx, dy, c;
  Edge(Fixed a, Fixed b) : dx(b.x - a.x), dy(b.y - a.y), c(dy * a.x - dx * a.y) {}
  int64_t eval(int64_t x, int64_t y) const { return y * dx - x * dy + c; }
  int64_t coverage(int x, int y) const {
    return eval(256 * x + 128, 256 * y + 128) - int(dy > 0 || (dy == 0 && dx < 0));
  }
};
Rect bounds(Point a, Point b, Point c) {
  return {int(std::floor(std::min({a.x, b.x, c.x}))), int(std::floor(std::min({a.y, b.y, c.y}))),
          int(std::ceil(std::max({a.x, b.x, c.x}))), int(std::ceil(std::max({a.y, b.y, c.y})))};
}
Color shade(Kind kind, Attr p, Attr dx, Attr dy, int x, int y) {
  float alpha = unit(p.a);
  Color c{std::max(p.r, 0.f), std::max(p.g, 0.f), std::max(p.b, 0.f), alpha};
  if (kind == Kind::Emission)
    return c;
  if (kind == Kind::Ring) {
    float t = ringAlpha(p.u, p.v);
    if (t < p.a)
      return {};
    return {c.r * t, c.g * t, c.b * t, t * unit(p.k)};
  }
  if (kind == Kind::Disk) {
    Color t = texture(circleTex, p.u, p.v, true);
    return {t.r * c.r * t.r, t.g * c.g * t.r, t.b * c.b * t.r, t.r * alpha};
  }
  if (kind == Kind::Trail) {
    Color t = texture(trailTex, p.u, p.v, true);
    float halfPixel = std::max(1e-6f, .5f * (std::abs(dx.v) + std::abs(dy.v)));
    float aa = smooth(std::min(p.v, 1 - p.v) / halfPixel);
    return {t.r * c.r * alpha, t.g * c.g * alpha, t.b * c.b * alpha, t.a * alpha * unit(p.k) * aa};
  }
  float rounding = unit(p.k);
  Point uv{p.u * 2 - 1, p.v * 2 - 1};
  float s = .5f / (1 + 1.16465f * rounding);
  Color t = texture(overlayTex, uv.x * s + .5f, uv.y * s + .5f, false);
  if (rounding > 0) {
    float d = distance(uv, rounding);
    float ddx = distance(uv - Point{dx.u, dx.v} * (x % 2 ? 2.f : -2.f), rounding);
    float ddy = distance(uv - Point{dy.u, dy.v} * (y % 2 ? 2.f : -2.f), rounding);
    float foot = std::max(1e-6f, std::abs(ddx - d) + std::abs(ddy - d));
    t = mix({1, 1, 1, 1}, t, t.a * (1 - rounding));
    t.a = 1 - smooth(.5f + .5f * d / foot);
  }
  float coverage = t.a * alpha;
  return {t.r * c.r * coverage, t.g * c.g * coverage, t.b * c.b * coverage, coverage};
}
void triangle(Surface &scene, Kind kind, Vertex a, Vertex b, Vertex c) {
  auto rect = bounds(a.pos, b.pos, c.pos).clip(scene.w, scene.h);
  if (rect.empty())
    return;
  Fixed A(a.pos), B(b.pos), C(c.pos);
  int64_t area = Edge(A, B).eval(C.x, C.y);
  if (!area)
    return;
  if (area < 0) {
    std::swap(b, c);
    std::swap(B, C);
  }
  Edge e0(A, B), e1(B, C), e2(C, A);
  // Coverage and interpolants share the snapped triangle. Using original
  // floating-point positions here moves the narrow ring's dissolve edge.
  a.pos = {float(A.x) / 256, float(A.y) / 256};
  b.pos = {float(B.x) / 256, float(B.y) / 256};
  c.pos = {float(C.x) / 256, float(C.y) / 256};
  Point ab = b.pos - a.pos, ac = c.pos - a.pos;
  float det = ab.cross(ac);
  if (std::abs(det) < 1e-12f)
    return;
  auto f = b.data - a.data, g = c.data - a.data;
  Attr dx = (f * ac.y - g * ab.y) * (1 / det), dy = (g * ab.x - f * ac.x) * (1 / det);
  for (int y = rect.t; y < rect.b; ++y) {
    int64_t u = e0.coverage(rect.l, y), v = e1.coverage(rect.l, y), w = e2.coverage(rect.l, y);
    for (int x = rect.l; x < rect.r; ++x, u -= 256 * e0.dy, v -= 256 * e1.dy, w -= 256 * e2.dy) {
      if ((u | v | w) < 0)
        continue;
      Attr data = a.data + dx * (x + .5f - a.pos.x) + dy * (y + .5f - a.pos.y);
      Color src = shade(kind, data, dx, dy, x, y);
      Color &out = scene.at(x, y);
      Color dst = out * (kind == Kind::Disk ? 1 - src.a : 1);
      dst.a = out.a * (1 - src.a);
      out = (dst + src).store();
    }
  }
}

void rasterize(Surface &scene, const Frame &f, int w, int h) {
  struct Batch {
    Kind kind;
    const std::vector<float> &data;
    size_t stride;
  };
  Batch batches[] = {{Kind::Disk, f.disk, 8},
                     {Kind::Trail, f.trail, 9},
                     {Kind::Emission, f.emission, 6},
                     {Kind::Ring, f.ring, 9},
                     {Kind::Shard, f.triangle, 9}};
  // Keep GL's bottom-left framebuffer origin through the last bloom sample.
  auto position = [&](const float *p) {
    float x = std::fma(p[0] * (1.f / f.width) * 2 - 1, w * .5f, w * .5f);
    float y = std::fma(1 - p[1] * (1.f / f.height) * 2, h * .5f, h * .5f);
    if (!(std::abs(x) <= 1000000 && std::abs(y) <= 1000000))
      throw std::invalid_argument("ClickFX invalid vertex position");
    return Point{x, y};
  };
  Rect all{};
  for (const auto &b : batches) {
    auto &data = b.data;
    if (data.size() % b.stride || (b.kind == Kind::Ring ? f.indices.size() : data.size() / b.stride) % 3)
      throw std::invalid_argument("ClickFX incomplete triangles");
    if (!std::all_of(data.begin(), data.end(), [](float v) { return std::abs(v) < 1e12f; }))
      throw std::invalid_argument("ClickFX invalid vertex");
    for (size_t i = 0; i < data.size(); i += b.stride) {
      auto p = position(data.data() + i);
      int x = int(std::floor(p.x)), y = int(std::floor(p.y));
      all = all.unite({x, y, x + 1, y + 1});
    }
  }
  scene.reset(w, h, all);
  for (const auto &b : batches) {
    size_t count = b.data.size() / b.stride;
    auto get = [&](size_t i) {
      if (b.kind == Kind::Ring)
        i = f.indices[i];
      if (i >= count)
        throw std::invalid_argument("ClickFX ring index out of range");
      const float *p = b.data.data() + i * b.stride;
      if (b.kind == Kind::Emission)
        return Vertex{position(p), {0, 0, p[2], p[3], p[4], p[5], 0}};
      return Vertex{position(p), {p[2], p[3], p[4], p[5], p[6], p[7], b.stride == 9 ? p[8] : 0.f}};
    };
    size_t n = b.kind == Kind::Ring ? f.indices.size() : count;
    for (size_t i = 0; i < n; i += 3)
      triangle(scene, b.kind, get(i), get(i + 1), get(i + 2));
  }
}

struct Software final : Renderer {
  Surface scene, scratch;
  std::vector<Surface> levels;
  std::vector<uint8_t> pixels;
  bool ready = false;
  std::string name() const override { return "Portable CPU"; }
  uintptr_t texture() const override { return ready ? reinterpret_cast<uintptr_t>(pixels.data()) : 0; }
  void composite(uintptr_t) override {
    throw std::logic_error("Use ba::screen with two equal-sized RGBA8 spans for CPU composition");
  }
  void render(const Frame &f, std::span<uint8_t> rgba) override {
    ready = false;
    if (f.width <= 0 || f.height <= 0 || !std::isfinite(f.dpr) || !std::isfinite(f.diffusion) ||
        !std::isfinite(f.intensity) || !std::isfinite(f.threshold) || !std::isfinite(f.softKnee) ||
        !std::isfinite(f.resolutionScale))
      throw std::invalid_argument("ClickFX invalid software frame");
    const double dpr = std::clamp(f.dpr, 1., 4.);
    if (std::round(f.width * dpr) > 16384 || std::round(f.height * dpr) > 16384)
      throw std::length_error("ClickFX viewport too large");
    const int w = int(std::round(f.width * dpr)), h = int(std::round(f.height * dpr));
    const size_t size = size_t(w) * h * 4;
    if (!rgba.empty() && rgba.size() < size)
      throw std::invalid_argument("ClickFX short readback buffer");
    pixels.assign(size, 0);
    rasterize(scene, f, w, h);
    if (!scene.area.empty())
      present(f, w, h);
    if (!rgba.empty())
      std::copy(pixels.begin(), pixels.end(), rgba.begin());
    ready = true;
  }
  void present(const Frame &f, int w, int h) {
    double scale = std::clamp(f.resolutionScale, .1, .75);
    int bw = std::max(1, int(w * scale)), bh = std::max(1, int(h * scale));
    double logCount = std::log2(double(std::max(bw, bh))) + std::clamp(f.diffusion, 0., 10.) - 10;
    size_t count = size_t(std::clamp(std::floor(logCount), 1., 16.));
    float offset = float(.5 + logCount - std::floor(logCount)) * .5f;
    float intensity = float(std::expm1(std::clamp(f.intensity, 0., 100.) / 10 * std::log(2.)));
    float threshold = linear(std::min(f.threshold, 65504.));
    float knee = threshold * unit(float(f.softKnee)) + 1e-5f;
    levels.resize(count);
    const Surface *src = &scene;
    for (size_t j = 0; j < count; ++j) {
      Surface &dst = levels[j];
      dst.reset(bw, bh, intensity > 0 ? src->support(bw, bh, 1) : Rect{});
      bool any = false;
      box(*src, bw, bh, 1, dst.area, [&](int x, int y, Color c) {
        if (!j) {
          float bright = c.peak();
          if (bright <= 0)
            return;
          float soft = std::clamp(bright - threshold + knee, 0.f, 2 * knee);
          float energy = std::max(bright - threshold, soft * soft / (4 * knee));
          c = c * (energy / std::max(bright, 1e-4f));
          c.a = energy;
        }
        c = c.store();
        if (c.a > 0) {
          dst.at(x, y) = c;
          any = true;
        }
      });
      if (!any)
        dst.area = {};
      src = &dst;
      bw = std::max(1, bw / 2);
      bh = std::max(1, bh / 2);
    }
    for (size_t j = count - 1; j > 0; --j) {
      Surface &fine = levels[j - 1];
      if (!src->area.empty()) {
        scratch.reset(fine.w, fine.h, src->support(fine.w, fine.h, offset).unite(fine.area));
        box(*src, fine.w, fine.h, offset, scratch.area,
            [&](int x, int y, Color c) { scratch.at(x, y) = (c + fine.read(x, y)).store(); });
        std::swap(fine, scratch);
      }
      src = &fine;
    }
    Rect active = src->support(w, h, offset).unite(scene.area);
    box(*src, w, h, offset, active, [&](int x, int y, Color bloom) {
      Color direct = scene.read(x, y), glow = bloom * intensity, c = direct + glow;
      if (c.a == 0 && c.peak() == 0)
        return;
      float r = srgb(c.r), g = srgb(c.g), b = srgb(c.b);
      float a = unit(std::max({r, g, b, unit(direct.a) + srgb(glow.a)}));
      // Simulate the reference GPU's fixed-point conversion to UNORM8.
      auto byte = [](float v) { return uint8_t((uint32_t(v * 4096) * 255u + 2047u) >> 12); };
      auto *p = pixels.data() + (size_t(h - 1 - y) * w + x) * 4;
      p[0] = byte(r);
      p[1] = byte(g);
      p[2] = byte(b);
      p[3] = byte(a);
    });
  }
};
} // namespace
std::unique_ptr<Renderer> makeSoftware() {
  return std::make_unique<Software>();
}
} // namespace ba
