#pragma once

// D3D11 equivalent of ba-click-fx webgl2-effect.js, MIT (see LICENSE).
// This backend produces the independent screen / plus-lighter payload. The
// scene and bloom are linear FP16. Only the final surface is sRGB-encoded.
namespace {
constexpr char d3dShaders[] = R"hlsl(
cbuffer Params : register(b0) {
    float2 display;
    float2 texel;
    float threshold;
    float softKnee;
    float clampMax;
    float sampleScale;
    float intensity;
    float diskScale;
    float ringScale;
    float visualMax;
}
Texture2D<float4> src : register(t0);
Texture2D<float4> fine : register(t1);
SamplerState bilinear : register(s0);

struct Data {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
    float3 color : COLOR0;
    float2 opacity : TEXCOORD1;
};
Data geometryVS(float2 pos : POSITION, float2 uv : TEXCOORD0,
                float3 color : COLOR0, float2 opacity : TEXCOORD1) {
    Data o;
    float2 p = pos / display;
    // Preserve the WebGL render-target orientation until presentation.
    // Inverting earlier can change rasterization and bilinear roundoff,
    // particularly at the hard Ring3 dissolve edge.
    o.pos = float4(p.x * 2 - 1, p.y * 2 - 1, 0, 1);
    o.uv = uv;
    o.color = color;
    o.opacity = opacity;
    return o;
}
float4 diskPS(Data i) : SV_Target {
    float4 c = src.Sample(bilinear, i.uv);
    // Cross2 uses linear red as transparency. Lifetime alpha attenuates
    // the destination only; multiplying the source by it again darkens it.
    return float4(c.rgb * max(i.color, 0) * c.r * diskScale, c.r * saturate(i.opacity.x));
}
float4 ringPS(Data i) : SV_Target {
    float a = src.Sample(bilinear, i.uv).r;
    clip(a - i.opacity.x);
    return float4(max(i.color, 0) * ringScale * a, a * saturate(i.opacity.y));
}
float4 trailPS(Data i) : SV_Target {
    float4 c = src.Sample(bilinear, i.uv);
    float aa = smoothstep(0, max(0.5 * fwidth(i.uv.y), 1e-6), min(i.uv.y, 1 - i.uv.y));
    float a = saturate(i.opacity.x);
    return float4(c.rgb * max(i.color, 0) * a, c.a * a * saturate(i.opacity.y) * aa);
}
float4 emissionPS(Data i) : SV_Target {
    return float4(max(i.color, 0), saturate(i.opacity.x));
}

float triangleDistance(float2 p, float rounding) {
    if (rounding >= 1) return length(p) - 1;
    float k = max(1 - rounding, 1e-6);
    p /= k;
    const float2 vertices[3] = {
        float2(-0.9609375, -0.7265625), float2(0.9609375, -0.7265625),
        float2(0, 0.9140625)
    };
    float d2 = 1e20;
    bool inside = true;
    [unroll] for (int j = 0; j < 3; ++j) {
        float2 edge = vertices[(j+1)%3] - vertices[j];
        float2 r = p - vertices[j];
        float2 nearest = r - edge * saturate(dot(r, edge) / dot(edge, edge));
        d2 = min(d2, dot(nearest, nearest));
        inside = inside && edge.x * r.y - edge.y * r.x >= 0;
    }
    return sqrt(d2) * (inside ? -1 : 1) * k - rounding;
}
float4 trianglePS(Data i) : SV_Target {
    float rounding = saturate(i.opacity.y);
    float2 p = i.uv * 2 - 1;
    float2 uv = p / (1.0 + 1.16465 * rounding) * 0.5 + 0.5;
    float4 c = src.Sample(bilinear, uv);
    float d = triangleDistance(p, rounding);
    float footprint = max(fwidth(d), 1e-6);
    if (rounding > 0) {
        c.rgb = lerp(lerp(1.0, c.rgb, c.a), 1.0, rounding);
        c.a = 1 - smoothstep(-footprint, footprint, d);
    }
    float coverage = c.a * saturate(i.opacity.x);
    return float4(c.rgb * max(i.color, 0) * coverage, coverage);
}

struct Quad {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
};
Quad fullscreenVS(uint vid : SV_VertexID) {
    Quad o;
    o.uv = float2((vid << 1) & 2, vid & 2);
    o.pos = float4(o.uv.x * 2 - 1, 1 - o.uv.y * 2, 0, 1);
    return o;
}
float4 box4(float2 uv, float2 offset) {
    return (src.Sample(bilinear, uv + float2(-offset.x, -offset.y)) +
            src.Sample(bilinear, uv + float2( offset.x, -offset.y)) +
            src.Sample(bilinear, uv + float2(-offset.x,  offset.y)) +
            src.Sample(bilinear, uv + float2( offset.x,  offset.y))) * 0.25;
}
float maxRGB(float3 c) { return max(max(c.r, c.g), c.b); }
float4 prefilterPS(Quad i) : SV_Target {
    float3 c = min(box4(i.uv, texel).rgb, clampMax);
    float brightness = maxRGB(c);
    if (brightness <= 0) return 0;
    float knee = threshold * softKnee + 0.00001;
    float soft = clamp(brightness - threshold + knee, 0, 2 * knee);
    soft = soft * soft / (knee * 4);
    float energy = max(max(brightness - threshold, soft), 0);
    return float4(c * energy / max(brightness, 0.0001), energy);
}
float4 downPS(Quad i) : SV_Target {
    return box4(i.uv, texel);
}
float4 upPS(Quad i) : SV_Target {
    return box4(i.uv, texel * (sampleScale * 0.5)) + fine.Sample(bilinear, i.uv);
}
float toSRGB(float c) {
    c = saturate(c);
    return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1 / 2.4) - 0.055;
}
float4 finalPS(Quad i) : SV_Target {
    float4 scene = fine.Sample(bilinear, i.uv);
    float4 glow = box4(i.uv, texel * (sampleScale * 0.5)) * intensity;
    float3 c = scene.rgb + glow.rgb;
    float3 rgb = float3(toSRGB(c.r), toSRGB(c.g), toSRGB(c.b));
    float a = saturate(scene.a);
    float bloomCoverage = toSRGB(glow.a);
    float capacity = visualMax > 0 ? max(a, bloomCoverage) : a + bloomCoverage;
    float alpha = saturate(max(maxRGB(rgb), capacity));
    return alpha <= 1e-5 ? 0 : float4(rgb, alpha);
}
float4 flipPS(Quad i) : SV_Target {
    // Converting interpolated UVs with 1-y before the last bilinear sample
    // can change its weight by a subtexel step. Flip encoded texels by exact
    // integer coordinates instead, including for odd physical frame sizes.
    uint w, h;
    src.GetDimensions(w, h);
    return src.Load(int3(int(i.pos.x), int(h) - 1 - int(i.pos.y), 0));
}
float4 screenPS(Quad i) : SV_Target {
    // One texel per physical pixel. The output-merger performs Screen in
    // encoded RGB; do not apply source-over or unpremultiply by transport A.
    return src.Load(int3(int2(i.pos.xy), 0));
}
)hlsl";
}
