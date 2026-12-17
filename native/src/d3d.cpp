// Native D3D11 port of ba-click-fx's independent WebGL2 effect path.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "internal.hpp"
#include "d3d_shaders.hpp"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <stdexcept>

#ifdef _MSC_VER
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#endif

namespace ba {
namespace {
using Microsoft::WRL::ComPtr;
using SRV = ID3D11ShaderResourceView;
using Shader = ComPtr<ID3D11PixelShader>;

void check(HRESULT hr, const char *action) {
  if (SUCCEEDED(hr))
    return;
  char code[32];
  std::snprintf(code, sizeof code, " (HRESULT 0x%08X)", unsigned(hr));
  throw std::runtime_error(std::string("ClickFX D3D11 ") + action + code);
}

ComPtr<ID3DBlob> compile(const char *entry, const char *profile) {
  ComPtr<ID3DBlob> binary, errors;
  auto hr = D3DCompile(d3dShaders, sizeof(d3dShaders) - 1, "ClickFX", nullptr, nullptr, entry, profile,
                       D3DCOMPILE_ENABLE_STRICTNESS, 0, &binary, &errors);
  if (FAILED(hr) && errors)
    throw std::runtime_error(std::string(entry) + ": " +
                             static_cast<char *>(errors->GetBufferPointer()));
  check(hr, entry);
  return binary;
}

struct Surface {
  UINT w = 0, h = 0;
  ComPtr<ID3D11Texture2D> texture;
  ComPtr<ID3D11RenderTargetView> rtv;
  ComPtr<SRV> srv;
};
struct Level {
  Surface down, up;
};
struct Params {
  float width, height, dx, dy;
  float threshold, knee, clampMax, sampleScale;
  float intensity, diskScale, ringScale, visualMax;
};
static_assert(sizeof(Params) == 48);

struct Upload {
  ComPtr<ID3D11Buffer> buffer;
  UINT capacity = 0;
  ID3D11Buffer *put(ID3D11Device *dev, ID3D11DeviceContext *ctx, UINT bind, const void *data,
                    size_t bytes) {
    if (bytes > UINT_MAX)
      throw std::length_error("ClickFX buffer too large");
    if (capacity < bytes) {
      D3D11_BUFFER_DESC b{};
      b.ByteWidth = UINT(bytes);
      b.Usage = D3D11_USAGE_DYNAMIC;
      b.BindFlags = bind;
      b.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
      ComPtr<ID3D11Buffer> replacement;
      check(dev->CreateBuffer(&b, nullptr, &replacement), "CreateBuffer");
      buffer = std::move(replacement);
      capacity = b.ByteWidth;
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check(ctx->Map(buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Map upload");
    std::memcpy(mapped.pData, data, bytes);
    ctx->Unmap(buffer.Get(), 0);
    return buffer.Get();
  }
};

double gammaToLinear(double v) {
  v = std::max(0., v);
  if (v <= .04045)
    return v / 12.92;
  if (v < 1)
    return std::pow((v + .055) / 1.055, 2.4);
  return std::pow(v, 2.2);
}

class D3D final : public Renderer {
  ComPtr<ID3D11Device> dev;
  ComPtr<ID3D11DeviceContext> immediate, ctx;
  ComPtr<ID3D11VertexShader> geometry, fullscreen;
  ComPtr<ID3D11InputLayout> commonLayout, diskLayout, emissionLayout;
  ComPtr<ID3D11BlendState> additive, sourceOver, screen;
  ComPtr<ID3D11RasterizerState> raster;
  ComPtr<ID3D11SamplerState> clampUV, repeatUV;
  ComPtr<SRV> circle, ring, shard, trail;
  Shader diskPS, ringPS, trianglePS, emissionPS, trailPS;
  Shader prefilterPS, downPS, upPS, finalPS, flipPS, screenPS;
  Upload constants, diskVB, trailVB, emissionVB, ringVB, shardVB, ringIB;
  Surface scene, encoded, output;
  std::vector<Level> levels;
  ComPtr<ID3D11Texture2D> staging;
  std::string label;
  bool ready = false;

  Shader pixel(const char *entry) {
    auto code = compile(entry, "ps_5_0");
    Shader result;
    check(dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &result),
          entry);
    return result;
  }
  ComPtr<SRV> asset(Image img, bool alphaOnly = false) {
    D3D11_TEXTURE2D_DESC d{};
    d.Width = img.width;
    d.Height = img.height;
    d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
    d.Format = alphaOnly ? DXGI_FORMAT_R8_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initial{img.data, d.Width * (alphaOnly ? 1u : 4u), 0};
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<SRV> view;
    check(dev->CreateTexture2D(&d, &initial, &tex), "CreateTexture2D asset");
    check(dev->CreateShaderResourceView(tex.Get(), nullptr, &view), "CreateShaderResourceView asset");
    return view;
  }
  Surface target(UINT w, UINT h, DXGI_FORMAT format = DXGI_FORMAT_R16G16B16A16_FLOAT) {
    D3D11_TEXTURE2D_DESC d{};
    d.Width = w;
    d.Height = h;
    d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
    d.Format = format;
    d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Surface s;
    s.w = w;
    s.h = h;
    check(dev->CreateTexture2D(&d, nullptr, &s.texture), "CreateTexture2D target");
    check(dev->CreateRenderTargetView(s.texture.Get(), nullptr, &s.rtv), "CreateRenderTargetView");
    check(dev->CreateShaderResourceView(s.texture.Get(), nullptr, &s.srv), "CreateShaderResourceView");
    return s;
  }
  void resize(UINT w, UINT h, UINT bw, UINT bh, size_t count) {
    if (scene.w == w && scene.h == h && levels.size() == count && levels[0].down.w == bw &&
        levels[0].down.h == bh)
      return;
    staging.Reset();
    levels.clear();
    scene = {};
    encoded = {};
    output = {};
    scene = target(w, h);
    encoded = target(w, h, DXGI_FORMAT_R8G8B8A8_UNORM);
    output = target(w, h, DXGI_FORMAT_R8G8B8A8_UNORM);
    std::vector<Level> next(count);
    for (size_t j = 0; j < count; ++j) {
      next[j].down = target(bw, bh);
      if (j + 1 < count)
        next[j].up = target(bw, bh);
      bw = std::max(1u, bw / 2);
      bh = std::max(1u, bh / 2);
    }
    levels = std::move(next);
  }
  void bind(const Surface &s, const Params &p) {
    D3D11_VIEWPORT viewport{0, 0, float(s.w), float(s.h), 0, 1};
    ctx->RSSetViewports(1, &viewport);
    ctx->OMSetRenderTargets(1, s.rtv.GetAddressOf(), nullptr);
    auto *cb = constants.put(dev.Get(), ctx.Get(), D3D11_BIND_CONSTANT_BUFFER, &p, sizeof p);
    ctx->VSSetConstantBuffers(0, 1, &cb);
    ctx->PSSetConstantBuffers(0, 1, &cb);
  }
  void batch(const std::vector<float> &vertices, UINT strideFloats, Upload &vb, const Shader &ps,
             SRV *texture, bool repeat = false, const std::vector<uint32_t> *indices = nullptr) {
    if (vertices.empty() || (indices && indices->empty()))
      return;
    if (vertices.size() % strideFloats ||
        (indices ? indices->size() : vertices.size() / strideFloats) % 3)
      throw std::invalid_argument("ClickFX incomplete vertex batch");
    auto *v = vb.put(dev.Get(), ctx.Get(), D3D11_BIND_VERTEX_BUFFER, vertices.data(),
                     vertices.size() * sizeof(float));
    UINT stride = strideFloats * sizeof(float), offset = 0;
    ctx->IASetVertexBuffers(0, 1, &v, &stride, &offset);
    ctx->IASetInputLayout(strideFloats == 8   ? diskLayout.Get()
                          : strideFloats == 6 ? emissionLayout.Get()
                                              : commonLayout.Get());
    ctx->PSSetSamplers(0, 1, (repeat ? repeatUV : clampUV).GetAddressOf());
    ctx->PSSetShaderResources(0, 1, &texture);
    ctx->PSSetShader(ps.Get(), nullptr, 0);
    if (indices) {
      auto *ib = ringIB.put(dev.Get(), ctx.Get(), D3D11_BIND_INDEX_BUFFER, indices->data(),
                            indices->size() * sizeof(uint32_t));
      ctx->IASetIndexBuffer(ib, DXGI_FORMAT_R32_UINT, 0);
      ctx->DrawIndexed(UINT(indices->size()), 0, 0);
    } else {
      ctx->Draw(UINT(vertices.size() / strideFloats), 0);
    }
  }
  void post(const Surface &dst, const Shader &ps, Params p, const Surface &src,
            const Surface *fine = nullptr) {
    p.dx = 1.f / src.w;
    p.dy = 1.f / src.h;
    bind(dst, p);
    SRV *views[] = {src.srv.Get(), fine ? fine->srv.Get() : nullptr};
    ctx->PSSetShaderResources(0, 2, views);
    ctx->PSSetShader(ps.Get(), nullptr, 0);
    ctx->Draw(3, 0);
  }
  void draw(const Frame &f, const Params &p) {
    ctx->RSSetState(raster.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(geometry.Get(), nullptr, 0);
    bind(scene, p);
    const float clear[4]{};
    ctx->ClearRenderTargetView(scene.rtv.Get(), clear);
    ctx->OMSetBlendState(sourceOver.Get(), nullptr, ~0u);
    batch(f.disk, 8, diskVB, diskPS, circle.Get(), true);
    ctx->OMSetBlendState(additive.Get(), nullptr, ~0u);
    batch(f.trail, 9, trailVB, trailPS, trail.Get(), true);
    batch(f.emission, 6, emissionVB, emissionPS, nullptr);
    batch(f.ring, 9, ringVB, ringPS, ring.Get(), false, &f.indices);
    batch(f.triangle, 9, shardVB, trianglePS, shard.Get());
    ctx->IASetInputLayout(nullptr);
    ctx->OMSetBlendState(nullptr, nullptr, ~0u);
    ctx->PSSetSamplers(0, 1, clampUV.GetAddressOf());
    ctx->VSSetShader(fullscreen.Get(), nullptr, 0);
    post(levels[0].down, prefilterPS, p, scene);
    for (size_t j = 1; j < levels.size(); ++j)
      post(levels[j].down, downPS, p, levels[j - 1].down);
    const Surface *coarse = &levels.back().down;
    for (size_t j = levels.size() - 1; j > 0; --j) {
      auto &fine = levels[j - 1];
      post(fine.up, upPS, p, *coarse, &fine.down);
      coarse = &fine.up;
    }
    post(encoded, finalPS, p, *coarse, &scene);
    post(output, flipPS, p, encoded);
  }
  void read(std::span<uint8_t> rgba) {
    if (!staging) {
      D3D11_TEXTURE2D_DESC d{};
      output.texture->GetDesc(&d);
      d.Usage = D3D11_USAGE_STAGING;
      d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
      d.BindFlags = 0;
      check(dev->CreateTexture2D(&d, nullptr, &staging), "CreateTexture2D readback");
    }
    immediate->CopyResource(staging.Get(), output.texture.Get());
    D3D11_MAPPED_SUBRESOURCE m{};
    check(immediate->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m), "Map readback");
    for (UINT row = 0; row < output.h; ++row)
      std::memcpy(rgba.data() + row * output.w * 4,
                  static_cast<const uint8_t *>(m.pData) + row * m.RowPitch, output.w * 4);
    immediate->Unmap(staging.Get(), 0);
  }

public:
  D3D(bool warp, ID3D11Device *device) {
    if (device) {
      dev = device;
      dev->GetImmediateContext(&immediate);
      label = "Direct3D 11 (host)";
    } else {
      const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
      check(D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr,
                              0, &fl, 1, D3D11_SDK_VERSION, &dev, nullptr, &immediate),
            "D3D11CreateDevice");
      label = warp ? "Direct3D 11 (WARP)" : "Direct3D 11 (hardware)";
    }
    if (dev->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0)
      throw std::invalid_argument("ClickFX requires D3D feature level 11.0");
    // Keep particle state and the caller's state separate. Deferred
    // recording also avoids binding any active host render targets here.
    check(dev->CreateDeferredContext(0, &ctx), "CreateDeferredContext");
    auto vs = compile("geometryVS", "vs_5_0");
    check(dev->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &geometry),
          "CreateVertexShader geometry");
    D3D11_INPUT_ELEMENT_DESC fields[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0}};
    auto layout = [&](ComPtr<ID3D11InputLayout> &dst) {
      check(dev->CreateInputLayout(fields, 4, vs->GetBufferPointer(), vs->GetBufferSize(), &dst),
            "CreateInputLayout");
    };
    layout(commonLayout);
    fields[3].Format = DXGI_FORMAT_R32_FLOAT;
    layout(diskLayout);
    fields[2].AlignedByteOffset = 8;
    fields[3].AlignedByteOffset = 20;
    layout(emissionLayout); // unused UV aliases first two color channels
    vs = compile("fullscreenVS", "vs_5_0");
    check(dev->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &fullscreen),
          "CreateVertexShader fullscreen");
    diskPS = pixel("diskPS");
    ringPS = pixel("ringPS");
    trailPS = pixel("trailPS");
    trianglePS = pixel("trianglePS");
    emissionPS = pixel("emissionPS");
    prefilterPS = pixel("prefilterPS");
    downPS = pixel("downPS");
    upPS = pixel("upPS");
    finalPS = pixel("finalPS");
    flipPS = pixel("flipPS");
    screenPS = pixel("screenPS");
    circle = asset(circleTex);
    ring = asset(ringTex, true);
    shard = asset(overlayTex);
    trail = asset(trailTex);
    D3D11_BLEND_DESC blend{};
    auto &b = blend.RenderTarget[0];
    b.BlendEnable = TRUE;
    b.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    b.SrcBlend = b.SrcBlendAlpha = D3D11_BLEND_ONE;
    b.DestBlend = b.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    b.BlendOp = b.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    check(dev->CreateBlendState(&blend, &sourceOver), "CreateBlendState over");
    b.DestBlend = D3D11_BLEND_ONE;
    check(dev->CreateBlendState(&blend, &additive), "CreateBlendState add");
    b.DestBlend = D3D11_BLEND_INV_SRC_COLOR;
    b.RenderTargetWriteMask =
        D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    check(dev->CreateBlendState(&blend, &screen), "CreateBlendState screen");
    D3D11_RASTERIZER_DESC r{};
    r.FillMode = D3D11_FILL_SOLID;
    r.CullMode = D3D11_CULL_NONE;
    r.DepthClipEnable = TRUE;
    check(dev->CreateRasterizerState(&r, &raster), "CreateRasterizerState");
    D3D11_SAMPLER_DESC s{};
    s.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    s.ComparisonFunc = D3D11_COMPARISON_NEVER;
    s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    check(dev->CreateSamplerState(&s, &clampUV), "CreateSamplerState clamp");
    s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    check(dev->CreateSamplerState(&s, &repeatUV), "CreateSamplerState wrap");
  }
  std::string name() const override { return label; }
  uintptr_t texture() const override {
    return ready ? reinterpret_cast<uintptr_t>(output.srv.Get()) : 0;
  }
  void composite(uintptr_t targetView) override {
    if (!ready)
      throw std::logic_error("ClickFX composite requires a rendered frame");
    auto *view = reinterpret_cast<ID3D11RenderTargetView *>(targetView);
    if (!view)
      throw std::invalid_argument("ClickFX expected ID3D11RenderTargetView*");
    ComPtr<ID3D11Device> owner;
    view->GetDevice(&owner);
    if (owner.Get() != dev.Get())
      throw std::invalid_argument("ClickFX target must use the renderer's device");
    D3D11_RENDER_TARGET_VIEW_DESC rt{};
    view->GetDesc(&rt);
    if (rt.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D ||
        (rt.Format != DXGI_FORMAT_R8G8B8A8_UNORM && rt.Format != DXGI_FORMAT_B8G8R8A8_UNORM &&
         rt.Format != DXGI_FORMAT_B8G8R8X8_UNORM))
      throw std::invalid_argument("ClickFX requires non-sRGB RGBA8/BGRA8 Texture2D RTV");
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> tex;
    view->GetResource(&resource);
    check(resource.As(&tex), "Get composite target texture");
    D3D11_TEXTURE2D_DESC desc{};
    tex->GetDesc(&desc);
    UINT mip = rt.Texture2D.MipSlice;
    if (tex.Get() == output.texture.Get() || std::max(1u, desc.Width >> mip) != output.w ||
        std::max(1u, desc.Height >> mip) != output.h)
      throw std::invalid_argument("ClickFX requires a separate target of matching size");
    D3D11_VIEWPORT viewport{0, 0, float(output.w), float(output.h), 0, 1};
    ctx->RSSetViewports(1, &viewport);
    ctx->RSSetState(raster.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(fullscreen.Get(), nullptr, 0);
    ctx->PSSetShader(screenPS.Get(), nullptr, 0);
    ctx->PSSetShaderResources(0, 1, output.srv.GetAddressOf());
    ctx->OMSetRenderTargets(1, &view, nullptr);
    ctx->OMSetBlendState(screen.Get(), nullptr, ~0u);
    ctx->Draw(3, 0);
    ComPtr<ID3D11CommandList> list;
    check(ctx->FinishCommandList(FALSE, &list), "Finish composite command list");
    immediate->ExecuteCommandList(list.Get(), TRUE);
    check(dev->GetDeviceRemovedReason(), "Device removed");
  }
  void render(const Frame &f, std::span<uint8_t> rgba) override {
    if (f.width < 1 || f.height < 1 || !std::isfinite(f.dpr) || !std::isfinite(f.diffusion) ||
        !std::isfinite(f.resolutionScale) || !std::isfinite(f.softKnee) || !std::isfinite(f.threshold) ||
        !std::isfinite(f.intensity))
      throw std::invalid_argument("ClickFX invalid frame");
    const double dpr = std::clamp(f.dpr, 1., 4.);
    auto dimension = [&](int extent) {
      double n = std::round(extent * dpr);
      if (n > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
        throw std::length_error("ClickFX D3D texture dimension exceeded");
      return UINT(n);
    };
    UINT w = dimension(f.width), h = dimension(f.height);
    if (!rgba.empty() && rgba.size() < size_t(w) * h * 4)
      throw std::invalid_argument("ClickFX short readback buffer");
    double scale = std::clamp(f.resolutionScale, .1, .75);
    UINT bw = std::max(1u, UINT(w * scale)), bh = std::max(1u, UINT(h * scale));
    double logCount = std::log2(double(std::max(bw, bh))) + std::clamp(f.diffusion, 0., 10.) - 10;
    size_t count = size_t(std::clamp(std::floor(logCount), 1., 16.));
    ready = false;
    resize(w, h, bw, bh, count);
    Params p{float(f.width),
             float(f.height),
             0,
             0,
             float(gammaToLinear(f.threshold)),
             float(std::clamp(f.softKnee, 0., 1.)),
             65504.f,
             float(.5 + logCount - std::floor(logCount)),
             float(std::expm1(std::max(0., f.intensity) / 10 * std::log(2.))),
             1,
             1,
             0};
    ComPtr<ID3D11CommandList> list;
    try {
      draw(f, p);
    } catch (...) {
      ctx->FinishCommandList(FALSE, &list); // discard partially recorded frame
      throw;
    }
    check(ctx->FinishCommandList(FALSE, &list), "FinishCommandList");
    immediate->ExecuteCommandList(list.Get(), TRUE);
    if (!rgba.empty())
      read(rgba);
    check(dev->GetDeviceRemovedReason(), "Device removed");
    ready = true;
  }
};
} // namespace
std::unique_ptr<Renderer> makeD3D(bool warp, void *device) {
  return std::make_unique<D3D>(warp, static_cast<ID3D11Device *>(device));
}
} // namespace ba
