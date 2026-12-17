// Run without arguments for WARP. Pass --hardware to exercise the local adapter.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Engine.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string_view>

using Microsoft::WRL::ComPtr;
static void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}

int main(int argc, char **argv) try {
  const bool hardware = argc > 1 && std::string_view(argv[1]) == "--hardware";
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  auto driver = hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
  require(SUCCEEDED(D3D11CreateDevice(nullptr, driver, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                                      &device, nullptr, &context)),
          "create device");
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
  auto renderer = ba::makeD3D(false, device.Get());
  require(!renderer->texture(), "unexpected initial texture");
  ba::Options options;
  options.maxDpr = 1.5;
  options.seed = 42609;
  ba::Engine engine(options);
  engine.resize(361, 243, 1.5);
  constexpr UINT w = 542, h = 365;
  std::vector<uint8_t> effect(w * h * 4, 255);
  renderer->render(engine.frame(0), effect);
  require(std::all_of(effect.begin(), effect.end(), [](uint8_t n) { return !n; }), "uncleared frame");
  engine.down(138, 82, 1, 10);
  engine.move(265, 175, 1, 30);
  engine.up(1);
  const auto &frame = engine.frame(55);
  renderer->render(frame, effect);
  require(renderer->texture() != 0, "missing SRV");
  require(std::any_of(effect.begin(), effect.end(), [](uint8_t n) { return n != 0; }), "empty effect");
  std::vector<uint8_t> bg(w * h * 4);
  for (UINT y = 0; y < h; ++y)
    for (UINT x = 0; x < w; ++x) {
      size_t p = (y * w + x) * 4;
      bg[p] = uint8_t(3 * x + y);
      bg[p + 1] = uint8_t(x + 7 * y);
      bg[p + 2] = uint8_t(123 + x * y);
      bg[p + 3] = 255;
    }
  D3D11_TEXTURE2D_DESC d{};
  d.Width = w;
  d.Height = h;
  d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
  d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  d.BindFlags = D3D11_BIND_RENDER_TARGET;
  D3D11_SUBRESOURCE_DATA initial{bg.data(), 4 * w, 0};
  ComPtr<ID3D11Texture2D> target, staging;
  ComPtr<ID3D11RenderTargetView> rtv;
  require(SUCCEEDED(device->CreateTexture2D(&d, &initial, &target)), "target");
  require(SUCCEEDED(device->CreateRenderTargetView(target.Get(), nullptr, &rtv)), "RTV");
  context->OMSetRenderTargets(1, rtv.GetAddressOf(), nullptr);
  renderer->render(frame, {}); // native rendering with no readback
  renderer->composite(reinterpret_cast<uintptr_t>(rtv.Get()));
  D3D11_PRIMITIVE_TOPOLOGY topology{};
  context->IAGetPrimitiveTopology(&topology);
  require(topology == D3D11_PRIMITIVE_TOPOLOGY_LINELIST, "host topology changed");
  ComPtr<ID3D11RenderTargetView> bound;
  context->OMGetRenderTargets(1, &bound, nullptr);
  require(bound.Get() == rtv.Get(), "host RTV changed");
  context->OMSetRenderTargets(0, nullptr, nullptr);
  ba::screen(bg, effect);
  d.Usage = D3D11_USAGE_STAGING;
  d.BindFlags = 0;
  d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  require(SUCCEEDED(device->CreateTexture2D(&d, nullptr, &staging)), "staging");
  context->CopyResource(staging.Get(), target.Get());
  D3D11_MAPPED_SUBRESOURCE m{};
  require(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m)), "readback");
  int maxError = 0, changedAlpha = 0, differences = 0;
  for (UINT y = 0; y < h; ++y) {
    auto *row = static_cast<const uint8_t *>(m.pData) + m.RowPitch * y;
    for (UINT x = 0; x < w * 4; ++x) {
      int e = std::abs(int(row[x]) - bg[y * w * 4 + x]);
      differences += e != 0;
      maxError = std::max(maxError, e);
      changedAlpha += (x % 4 == 3 && e != 0);
    }
  }
  context->Unmap(staging.Get(), 0);
  std::cout << (hardware ? "Hardware" : "WARP") << " Screen: " << differences
            << " channel differences, max " << maxError << "\n";
  require(changedAlpha == 0, "modified host alpha");
  require(maxError <= 1, "screen blend exceeds one UNORM quantization step");
  engine.resize(1, 1);
  renderer->render(engine.frame(999), effect);
  bool rejected = false;
  try {
    renderer->composite(reinterpret_cast<uintptr_t>(rtv.Get()));
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  require(rejected, "mismatched target accepted");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << "\n";
  return 1;
}
