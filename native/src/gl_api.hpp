// Minimal typed GL dispatch table, scoped to one live context. All functions,
// including GL 1.x entry points, are resolved at initialization. No OS headers,
// linked OpenGL symbols or global loader state are required on the host path.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

#if defined(_WIN32)
#define BAFX_GL_CALL __stdcall
#else
#define BAFX_GL_CALL
#endif

namespace ba::gldetail {
using GLenum = unsigned;
using GLboolean = unsigned char;
using GLuint = unsigned;
using GLint = int;
using GLsizei = int;
using GLfloat = float;
using Resolver = std::function<void *(const char *)>;

inline constexpr GLenum GL_FALSE = 0, GL_TRUE = 1, GL_ZERO = 0, GL_ONE = 1, GL_SCISSOR_TEST = 0x0C11,
                        GL_DEPTH_TEST = 0x0B71, GL_STENCIL_TEST = 0x0B90, GL_CULL_FACE = 0x0B44,
                        GL_DITHER = 0x0BD0, GL_COLOR_LOGIC_OP = 0x0BF2, GL_PACK_ALIGNMENT = 0x0D05,
                        GL_UNPACK_ALIGNMENT = 0x0CF5, GL_PACK_ROW_LENGTH = 0x0D02,
                        GL_UNPACK_ROW_LENGTH = 0x0CF2, GL_PACK_SKIP_PIXELS = 0x0D04,
                        GL_UNPACK_SKIP_PIXELS = 0x0CF4, GL_PACK_SKIP_ROWS = 0x0D03,
                        GL_UNPACK_SKIP_ROWS = 0x0CF3, GL_VIEWPORT = 0x0BA2,
                        GL_COLOR_CLEAR_VALUE = 0x0C22, GL_COLOR_WRITEMASK = 0x0C23, GL_BLEND = 0x0BE2,
                        GL_POLYGON_MODE = 0x0B40, GL_TEXTURE_BINDING_2D = 0x8069,
                        GL_FRONT_AND_BACK = 0x0408, GL_FILL = 0x1B02, GL_FRONT = 0x0404,
                        GL_BACK = 0x0405, GL_TEXTURE_2D = 0x0DE1, GL_TEXTURE_MIN_FILTER = 0x2801,
                        GL_TEXTURE_MAG_FILTER = 0x2800, GL_LINEAR = 0x2601, GL_TEXTURE_WRAP_S = 0x2802,
                        GL_TEXTURE_WRAP_T = 0x2803, GL_REPEAT = 0x2901, GL_RED = 0x1903,
                        GL_RGBA = 0x1908, GL_RGBA8 = 0x8058, GL_FLOAT = 0x1406, GL_HALF_FLOAT = 0x140B,
                        GL_UNSIGNED_BYTE = 0x1401, GL_UNSIGNED_INT = 0x1405, GL_TRIANGLES = 0x0004,
                        GL_COLOR_BUFFER_BIT = 0x4000, GL_ONE_MINUS_SRC_ALPHA = 0x0303,
                        GL_SRC_ALPHA = 0x0302, GL_ONE_MINUS_SRC_COLOR = 0x0301, GL_VERSION = 0x1F02,
                        GL_RENDERER = 0x1F01, GL_MAX_TEXTURE_SIZE = 0x0D33,
                        GL_MAX_VIEWPORT_DIMS = 0x0D3A;

inline constexpr GLenum Texture0 = 0x84C0, ActiveTex = 0x84E0, SamplerBinding = 0x8919,
                        ArrayBuffer = 0x8892, ArrayBinding = 0x8894, ElementBuffer = 0x8893,
                        DynamicDraw = 0x88E8, VaoBinding = 0x85B5, CurrentProgram = 0x8B8D,
                        VertexShader = 0x8B31, FragmentShader = 0x8B30, CompileStatus = 0x8B81,
                        LinkStatus = 0x8B82, Framebuffer = 0x8D40, DrawFramebuffer = 0x8CA9,
                        ReadFramebuffer = 0x8CA8, DrawBinding = 0x8CA6, ReadBinding = 0x8CAA,
                        FramebufferComplete = 0x8CD5, Attachment0 = 0x8CE0, FramebufferSrgb = 0x8DB9,
                        RasterizerDiscard = 0x8C89, ClampToEdge = 0x812F, Srgb8Alpha8 = 0x8C43,
                        R8 = 0x8229, Rgba16f = 0x881A, Add = 0x8006, EquationRgb = 0x8009,
                        EquationAlpha = 0x883D, SrcRgb = 0x80C9, SrcAlpha = 0x80CB, DstRgb = 0x80C8,
                        DstAlpha = 0x80CA, PackBuffer = 0x88EB, UnpackBuffer = 0x88EC,
                        PackBinding = 0x88ED, UnpackBinding = 0x88EF;

template <class Function> Function load(const Resolver &getProc, const char *symbol) {
  auto p = getProc(symbol);
  auto n = reinterpret_cast<std::intptr_t>(p);
  if (n >= -1 && n <= 3)
    throw std::runtime_error(std::string("Missing GL entry point: ") + symbol);
  return reinterpret_cast<Function>(p);
}

struct Api {
  bool es{};
#define BA_PROC(result, name, ...)                                                                      \
  result(BAFX_GL_CALL *name)(__VA_ARGS__) {}
  BA_PROC(const unsigned char *, GetString, GLenum);
  BA_PROC(void, GetIntegerv, GLenum, GLint *);
  BA_PROC(void, GetFloatv, GLenum, GLfloat *);
  BA_PROC(void, GetBooleanv, GLenum, GLboolean *);
  BA_PROC(GLboolean, IsEnabled, GLenum);
  BA_PROC(void, Enable, GLenum);
  BA_PROC(void, Disable, GLenum);
  BA_PROC(void, ColorMask, GLboolean, GLboolean, GLboolean, GLboolean);
  BA_PROC(void, PolygonMode, GLenum, GLenum);
  BA_PROC(void, PixelStorei, GLenum, GLint);
  BA_PROC(GLenum, GetError);
  BA_PROC(void, GenTextures, GLsizei, GLuint *);
  BA_PROC(void, BindTexture, GLenum, GLuint);
  BA_PROC(void, DeleteTextures, GLsizei, const GLuint *);
  BA_PROC(GLboolean, IsTexture, GLuint);
  BA_PROC(void, TexParameteri, GLenum, GLenum, GLint);
  BA_PROC(void, TexImage2D, GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
  BA_PROC(void, Viewport, GLint, GLint, GLsizei, GLsizei);
  BA_PROC(void, Scissor, GLint, GLint, GLsizei, GLsizei);
  BA_PROC(void, DrawElements, GLenum, GLsizei, GLenum, const void *);
  BA_PROC(void, DrawArrays, GLenum, GLint, GLsizei);
  BA_PROC(void, ClearColor, GLfloat, GLfloat, GLfloat, GLfloat);
  BA_PROC(void, Clear, GLenum);
  BA_PROC(void, ReadPixels, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
  BA_PROC(GLuint, CreateShader, GLenum);
  BA_PROC(void, ShaderSource, GLuint, GLsizei, const char *const *, const GLint *);
  BA_PROC(void, CompileShader, GLuint);
  BA_PROC(void, GetShaderiv, GLuint, GLenum, GLint *);
  BA_PROC(void, GetShaderInfoLog, GLuint, GLsizei, GLsizei *, char *);
  BA_PROC(void, DeleteShader, GLuint);
  BA_PROC(GLuint, CreateProgram);
  BA_PROC(void, AttachShader, GLuint, GLuint);
  BA_PROC(void, LinkProgram, GLuint);
  BA_PROC(void, GetProgramiv, GLuint, GLenum, GLint *);
  BA_PROC(void, GetProgramInfoLog, GLuint, GLsizei, GLsizei *, char *);
  BA_PROC(void, UseProgram, GLuint);
  BA_PROC(void, DeleteProgram, GLuint);
  BA_PROC(GLint, GetUniformLocation, GLuint, const char *);
  BA_PROC(void, Uniform1i, GLint, GLint);
  BA_PROC(void, Uniform1f, GLint, GLfloat);
  BA_PROC(void, Uniform2f, GLint, GLfloat, GLfloat);
  BA_PROC(void, GenVertexArrays, GLsizei, GLuint *);
  BA_PROC(void, BindVertexArray, GLuint);
  BA_PROC(void, DeleteVertexArrays, GLsizei, const GLuint *);
  BA_PROC(void, GenBuffers, GLsizei, GLuint *);
  BA_PROC(void, BindBuffer, GLenum, GLuint);
  BA_PROC(void, BufferData, GLenum, std::ptrdiff_t, const void *, GLenum);
  BA_PROC(void, DeleteBuffers, GLsizei, const GLuint *);
  BA_PROC(void, VertexAttribPointer, GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
  BA_PROC(void, EnableVertexAttribArray, GLuint);
  BA_PROC(void, GenFramebuffers, GLsizei, GLuint *);
  BA_PROC(void, BindFramebuffer, GLenum, GLuint);
  BA_PROC(void, FramebufferTexture2D, GLenum, GLenum, GLenum, GLuint, GLint);
  BA_PROC(GLenum, CheckFramebufferStatus, GLenum);
  BA_PROC(GLboolean, IsFramebuffer, GLuint);
  BA_PROC(void, DeleteFramebuffers, GLsizei, const GLuint *);
  BA_PROC(void, ActiveTexture, GLenum);
  BA_PROC(void, BindSampler, GLuint, GLuint);
  BA_PROC(void, GetBooleani_v, GLenum, GLuint, GLboolean *);
  BA_PROC(void, ColorMaski, GLuint, GLboolean, GLboolean, GLboolean, GLboolean);
  BA_PROC(void, Enablei, GLenum, GLuint);
  BA_PROC(void, Disablei, GLenum, GLuint);
  BA_PROC(GLboolean, IsEnabledi, GLenum, GLuint);
  BA_PROC(void, BlendFuncSeparate, GLenum, GLenum, GLenum, GLenum);
  BA_PROC(void, BlendEquationSeparate, GLenum, GLenum);

  BA_PROC(void, BlendFuncSeparatei, GLuint, GLenum, GLenum, GLenum, GLenum);
  BA_PROC(void, BlendEquationSeparatei, GLuint, GLenum, GLenum);
#undef BA_PROC

  explicit Api(const Resolver &getProc) {
    if (!getProc)
      throw std::invalid_argument("Missing GL proc resolver");
#define BA_LOAD(name) name = load<decltype(name)>(getProc, "gl" #name)
    BA_LOAD(GetString);
    auto version = reinterpret_cast<const char *>(GetString(GL_VERSION));
    if (!version)
      throw std::runtime_error("Missing current OpenGL context");
    es = std::string_view(version).starts_with("OpenGL ES");
    BA_LOAD(GetIntegerv);
    const int major = query(0x821B), minor = query(0x821C);
    if (major < 3 || (!es && major == 3 && minor < 3))
      throw std::runtime_error("Requires OpenGL 3.3+ or OpenGL ES 3.0+");
    BA_LOAD(GetFloatv);
    BA_LOAD(GetBooleanv);
    BA_LOAD(IsEnabled);
    BA_LOAD(Enable);
    BA_LOAD(Disable);
    BA_LOAD(ColorMask);
    BA_LOAD(PixelStorei);
    BA_LOAD(GetError);
    BA_LOAD(GenTextures);
    BA_LOAD(BindTexture);
    BA_LOAD(DeleteTextures);
    BA_LOAD(IsTexture);
    BA_LOAD(TexParameteri);
    BA_LOAD(TexImage2D);
    BA_LOAD(Viewport);
    BA_LOAD(Scissor);
    BA_LOAD(DrawElements);
    BA_LOAD(DrawArrays);
    BA_LOAD(ClearColor);
    BA_LOAD(Clear);
    BA_LOAD(ReadPixels);
    BA_LOAD(CreateShader);
    BA_LOAD(ShaderSource);
    BA_LOAD(CompileShader);
    BA_LOAD(GetShaderiv);
    BA_LOAD(GetShaderInfoLog);
    BA_LOAD(DeleteShader);
    BA_LOAD(CreateProgram);
    BA_LOAD(AttachShader);
    BA_LOAD(LinkProgram);
    BA_LOAD(GetProgramiv);
    BA_LOAD(GetProgramInfoLog);
    BA_LOAD(UseProgram);
    BA_LOAD(DeleteProgram);
    BA_LOAD(GetUniformLocation);
    BA_LOAD(Uniform1i);
    BA_LOAD(Uniform1f);
    BA_LOAD(Uniform2f);
    BA_LOAD(GenVertexArrays);
    BA_LOAD(BindVertexArray);
    BA_LOAD(DeleteVertexArrays);
    BA_LOAD(GenBuffers);
    BA_LOAD(BindBuffer);
    BA_LOAD(BufferData);
    BA_LOAD(DeleteBuffers);
    BA_LOAD(VertexAttribPointer);
    BA_LOAD(EnableVertexAttribArray);
    BA_LOAD(GenFramebuffers);
    BA_LOAD(BindFramebuffer);
    BA_LOAD(FramebufferTexture2D);
    BA_LOAD(CheckFramebufferStatus);
    BA_LOAD(IsFramebuffer);
    BA_LOAD(DeleteFramebuffers);
    BA_LOAD(ActiveTexture);
    BA_LOAD(BindSampler);
    BA_LOAD(BlendFuncSeparate);
    BA_LOAD(BlendEquationSeparate);
    if (!es) {
      BA_LOAD(GetBooleani_v);
      BA_LOAD(ColorMaski);
      BA_LOAD(Enablei);
      BA_LOAD(Disablei);
      BA_LOAD(IsEnabledi);
      BA_LOAD(PolygonMode);
      if (major >= 4) {
        BA_LOAD(BlendFuncSeparatei);
        BA_LOAD(BlendEquationSeparatei);
      }
    }
#undef BA_LOAD
  }

  GLint query(GLenum token) const {
    GLint n{};
    GetIntegerv(token, &n);
    return n;
  }
  void setBlend(bool enabled) const {
    if (es)
      (enabled ? Enable : Disable)(GL_BLEND);
    else
      (enabled ? Enablei : Disablei)(GL_BLEND, 0);
  }
  void setMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) const {
    if (es)
      ColorMask(r, g, b, a);
    else
      ColorMaski(0, r, g, b, a);
  }
  void blend(GLenum s, GLenum d, GLenum sa, GLenum da) const {
    if (BlendFuncSeparatei)
      BlendFuncSeparatei(0, s, d, sa, da);
    else
      BlendFuncSeparate(s, d, sa, da);
  }
  void equation(GLenum rgb, GLenum alpha) const {
    if (BlendEquationSeparatei)
      BlendEquationSeparatei(0, rgb, alpha);
    else
      BlendEquationSeparate(rgb, alpha);
  }
};

#undef BAFX_GL_CALL

// Protect the application's GL state on both success and exceptions. Offscreen
// rendering can use its private context without saving unrelated host state.
struct State {
  const Api &gl;
  bool restore;
  GLint program{}, vao{}, array{}, drawFb{}, readFb{}, viewport[4]{};
  GLint srcRgb{}, dstRgb{}, srcAlpha{}, dstAlpha{}, eqRgb{}, eqAlpha{};
  GLint unit{}, bound[2]{}, sampler[2]{}, pack{}, unpack{}, polygon[2]{};
  GLfloat clearColor[4]{};
  GLboolean mask[4]{}, blend{};
  static constexpr GLenum caps[]{
      GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_CULL_FACE, GL_DITHER, RasterizerDiscard,
      0x809E /* sample alpha to coverage */,
      // The final three capabilities are desktop-only.
      GL_COLOR_LOGIC_OP, FramebufferSrgb, 0x8F9D /* primitive restart */
  };
  size_t capCount() const { return std::size(caps) - (gl.es ? 3 : 0); }
  static constexpr GLenum stores[]{GL_PACK_ALIGNMENT,    GL_UNPACK_ALIGNMENT, GL_PACK_ROW_LENGTH,
                                   GL_UNPACK_ROW_LENGTH, GL_PACK_SKIP_PIXELS, GL_UNPACK_SKIP_PIXELS,
                                   GL_PACK_SKIP_ROWS,    GL_UNPACK_SKIP_ROWS};
  GLboolean enabled[sizeof(caps) / sizeof(*caps)]{};
  GLint pixels[sizeof(stores) / sizeof(*stores)]{};

  explicit State(const Api &api, bool save) : gl(api), restore(save) {
    if (restore) {
      program = gl.query(CurrentProgram);
      vao = gl.query(VaoBinding);
      array = gl.query(ArrayBinding);
      drawFb = gl.query(DrawBinding);
      readFb = gl.query(ReadBinding);
      srcRgb = gl.query(SrcRgb);
      dstRgb = gl.query(DstRgb);
      srcAlpha = gl.query(SrcAlpha);
      dstAlpha = gl.query(DstAlpha);
      eqRgb = gl.query(EquationRgb);
      eqAlpha = gl.query(EquationAlpha);
      pack = gl.query(PackBinding);
      unpack = gl.query(UnpackBinding);
      gl.GetIntegerv(GL_VIEWPORT, viewport);
      gl.GetFloatv(GL_COLOR_CLEAR_VALUE, clearColor);
      if (gl.es)
        gl.GetBooleanv(GL_COLOR_WRITEMASK, mask);
      else
        gl.GetBooleani_v(GL_COLOR_WRITEMASK, 0, mask);
      blend = gl.es ? gl.IsEnabled(GL_BLEND) : gl.IsEnabledi(GL_BLEND, 0);
      if (!gl.es)
        gl.GetIntegerv(GL_POLYGON_MODE, polygon);
      unit = gl.query(ActiveTex);
      for (int i = 0; i < 2; ++i) {
        gl.ActiveTexture(Texture0 + i);
        bound[i] = gl.query(GL_TEXTURE_BINDING_2D);
        sampler[i] = gl.query(SamplerBinding);
        gl.BindSampler(i, 0);
      }
      for (size_t i = 0; i < capCount(); ++i)
        enabled[i] = gl.IsEnabled(caps[i]);
      for (size_t i = 0; i < std::size(stores); ++i)
        pixels[i] = gl.query(stores[i]);
      gl.BindBuffer(PackBuffer, 0);
      gl.BindBuffer(UnpackBuffer, 0);
    }
    for (size_t i = 0; i < capCount(); ++i)
      gl.Disable(caps[i]);
    for (size_t i = 0; i < std::size(stores); ++i)
      gl.PixelStorei(stores[i], i < 2 ? 1 : 0);
    if (restore)
      gl.setMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.setBlend(false);
    if (!gl.es)
      gl.PolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    gl.ActiveTexture(Texture0);
    gl.equation(Add, Add);
  }

  ~State() {
    if (!restore)
      return;
    gl.UseProgram(program);
    gl.BindVertexArray(vao);
    gl.BindBuffer(ArrayBuffer, array);
    gl.BindBuffer(PackBuffer, pack);
    gl.BindBuffer(UnpackBuffer, unpack);
    gl.BindFramebuffer(DrawFramebuffer, drawFb);
    gl.BindFramebuffer(ReadFramebuffer, readFb);
    gl.Viewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    gl.equation(eqRgb, eqAlpha);
    gl.blend(srcRgb, dstRgb, srcAlpha, dstAlpha);
    gl.setBlend(blend != 0);
    gl.ClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    gl.setMask(mask[0], mask[1], mask[2], mask[3]);
    if (!gl.es) {
      if (polygon[0] == polygon[1])
        gl.PolygonMode(GL_FRONT_AND_BACK, polygon[0]);
      else {
        gl.PolygonMode(GL_FRONT, polygon[0]);
        gl.PolygonMode(GL_BACK, polygon[1]);
      }
    }
    for (int i = 0; i < 2; ++i) {
      gl.ActiveTexture(Texture0 + i);
      // Resizing can invalidate the previously borrowed output texture.
      gl.BindTexture(GL_TEXTURE_2D, gl.IsTexture(bound[i]) ? bound[i] : 0);
      gl.BindSampler(i, sampler[i]);
    }
    gl.ActiveTexture(unit);
    for (size_t i = 0; i < std::size(stores); ++i)
      gl.PixelStorei(stores[i], pixels[i]);
    for (size_t i = 0; i < capCount(); ++i)
      if (enabled[i])
        gl.Enable(caps[i]);
      else
        gl.Disable(caps[i]);
  }
};
} // namespace ba::gldetail
