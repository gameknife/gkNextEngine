import Shader.Bindless;

// Multi-mip Jimenez / Dual-Filter HDR Bloom compute pass.
//   Mode 0: Karis-weighted 13-tap prefilter + downsample (linear HDR source -> mip 0)
//   Mode 1: 13-tap Jimenez downsample (mip i -> mip i+1)
//   Mode 2: 9-tap tent upsample + additive accumulate (mip i+1 -> mip i)
//   Mode 3: 9-tap horizontal anamorphic streak downsample
//   Mode 4: 9-tap horizontal anamorphic streak upsample + additive accumulate
struct PushConsts
{
    // Unified push-constant header used by zero-bind compute pipelines.
    uint _ViewHdr_SwapChainIndex;
    uint _ViewHdr_CustomData0;
    uint _ViewHdr_CustomData1;
    uint _ViewHdr_CustomData2;

    uint SrcIndex;
    uint DstIndex;
    uint SrcWidth;
    uint SrcHeight;
    uint DstWidth;
    uint DstHeight;
    uint Mode;
    float Threshold;
    float Knee;
    float MaxRadiance;
    uint64_t ExposureAddress;
};

[[vk::push_constant]]
ConstantBuffer<PushConsts> pushConsts;

int2 ClampPixel(int2 pixel, uint2 size)
{
    return clamp(pixel, int2(0, 0), int2(size) - int2(1, 1));
}

float3 SampleBilinear(RWTexture2D<float4> source, uint2 sourceSize, float2 uv)
{
    const float2 position = uv * float2(sourceSize) - 0.5f;
    const int2 base = int2(floor(position));
    const float2 fraction = frac(position);
    const float3 top = lerp(
        source[ClampPixel(base, sourceSize)].rgb,
        source[ClampPixel(base + int2(1, 0), sourceSize)].rgb,
        fraction.x);
    const float3 bottom = lerp(
        source[ClampPixel(base + int2(0, 1), sourceSize)].rgb,
        source[ClampPixel(base + int2(1, 1), sourceSize)].rgb,
        fraction.x);
    return max(lerp(top, bottom, fraction.y), float3(0.0f));
}

float Luminance(float3 color)
{
    return dot(max(color, float3(0.0f)), float3(0.2126f, 0.7152f, 0.0722f));
}

float3 Prefilter(float3 color, float threshold, float knee, float maxRadiance)
{
    const float3 safe = clamp(color, float3(0.0f), float3(maxRadiance));
    const float brightness = max(safe.r, max(safe.g, safe.b));
    const float soft = clamp(brightness - threshold + knee, 0.0f, 2.0f * knee);
    const float softContribution = (soft * soft) / max(4.0f * knee, 1.0e-5f);
    const float contribution = max(softContribution, brightness - threshold);
    const float scale = brightness > 1.0e-5f ? (contribution / brightness) : 0.0f;
    return safe * scale;
}

float KarisWeight(float3 color)
{
    return 1.0f / (1.0f + Luminance(color));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    const uint2 dstPixel = dispatchThreadId.xy;
    if (any(dstPixel >= uint2(pushConsts.DstWidth, pushConsts.DstHeight)))
    {
        return;
    }

    const uint2 srcSize = uint2(pushConsts.SrcWidth, pushConsts.SrcHeight);
    const float2 invSrc = 1.0f / float2(max(srcSize, uint2(1u, 1u)));
    const float2 uv = (float2(dstPixel) + 0.5f) / float2(pushConsts.DstWidth, pushConsts.DstHeight);
    let src = Bindless.GetStorageTexture<float4>(int(pushConsts.SrcIndex));
    let dst = Bindless.GetStorageTexture<float4>(int(pushConsts.DstIndex));

    if (pushConsts.Mode == 0u || pushConsts.Mode == 1u)
    {
        // 13-tap Jimenez downsample kernel.
        const float2 dx = float2(invSrc.x, 0.0f);
        const float2 dy = float2(0.0f, invSrc.y);

        float3 a = SampleBilinear(src, srcSize, uv - 2.0f * dx - 2.0f * dy);
        float3 b = SampleBilinear(src, srcSize, uv - 2.0f * dy);
        float3 c = SampleBilinear(src, srcSize, uv + 2.0f * dx - 2.0f * dy);
        float3 d = SampleBilinear(src, srcSize, uv - dx - dy);
        float3 e = SampleBilinear(src, srcSize, uv + dx - dy);
        float3 f = SampleBilinear(src, srcSize, uv - 2.0f * dx);
        float3 g = SampleBilinear(src, srcSize, uv);
        float3 h = SampleBilinear(src, srcSize, uv + 2.0f * dx);
        float3 i = SampleBilinear(src, srcSize, uv - dx + dy);
        float3 j = SampleBilinear(src, srcSize, uv + dx + dy);
        float3 k = SampleBilinear(src, srcSize, uv - 2.0f * dx + 2.0f * dy);
        float3 l = SampleBilinear(src, srcSize, uv + 2.0f * dy);
        float3 m = SampleBilinear(src, srcSize, uv + 2.0f * dx + 2.0f * dy);

        if (pushConsts.Mode == 0u)
        {
            const float exposure = pushConsts.ExposureAddress != 0
                ? exp2(((float4*)pushConsts.ExposureAddress)[0].x) : 1.0f;
            const float th = pushConsts.Threshold;
            const float kn = pushConsts.Knee;
            const float mx = pushConsts.MaxRadiance;

            a = Prefilter(a * exposure, th, kn, mx);
            b = Prefilter(b * exposure, th, kn, mx);
            c = Prefilter(c * exposure, th, kn, mx);
            d = Prefilter(d * exposure, th, kn, mx);
            e = Prefilter(e * exposure, th, kn, mx);
            f = Prefilter(f * exposure, th, kn, mx);
            g = Prefilter(g * exposure, th, kn, mx);
            h = Prefilter(h * exposure, th, kn, mx);
            i = Prefilter(i * exposure, th, kn, mx);
            j = Prefilter(j * exposure, th, kn, mx);
            k = Prefilter(k * exposure, th, kn, mx);
            l = Prefilter(l * exposure, th, kn, mx);
            m = Prefilter(m * exposure, th, kn, mx);

            // Karis average over the 5 overlapping 2x2 groups suppresses firefly pulsing.
            const float3 g0 = (d + e + i + j) * 0.25f;
            const float3 g1 = (a + b + f + g) * 0.25f;
            const float3 g2 = (b + c + g + h) * 0.25f;
            const float3 g3 = (f + g + k + l) * 0.25f;
            const float3 g4 = (g + h + l + m) * 0.25f;

            const float w0 = KarisWeight(g0) * 0.5f;
            const float w1 = KarisWeight(g1) * 0.125f;
            const float w2 = KarisWeight(g2) * 0.125f;
            const float w3 = KarisWeight(g3) * 0.125f;
            const float w4 = KarisWeight(g4) * 0.125f;
            const float wSum = max(w0 + w1 + w2 + w3 + w4, 1.0e-5f);
            const float3 result = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / wSum;
            // Alpha keeps this level's local highlight energy for the lens dirt mask.
            dst[dstPixel] = float4(result, Luminance(result));
            return;
        }

        const float3 result =
            (d + e + i + j) * 0.125f +
            (a + c + k + m) * 0.03125f +
            (b + f + h + l) * 0.0625f +
            g * 0.125f;
        dst[dstPixel] = float4(result, Luminance(result));
        return;
    }

    if (pushConsts.Mode == 3u || pushConsts.Mode == 4u)
    {
        // Horizontal-only 9-tap Gaussian for anamorphic wide-screen lens streaks.
        static const float kWeights[9] = { 0.04f, 0.08f, 0.12f, 0.16f, 0.20f, 0.16f, 0.12f, 0.08f, 0.04f };
        const float stepScale = (pushConsts.Mode == 4u) ? 1.5f : 1.0f;
        const float2 dx = float2(invSrc.x * stepScale, 0.0f);
        float3 sum = float3(0.0f);
        [unroll]
        for (int k = -4; k <= 4; ++k)
        {
            const float2 tapUv = saturate(uv + float(k) * dx);
            float3 tap;
            if (pushConsts.Mode == 3u && pushConsts.Threshold > 0.0f)
            {
                // 3-tap vertical AA on the first h/2 -> h/4 pass eliminates horizontal scanline banding.
                const float2 dy = float2(0.0f, invSrc.y);
                tap = SampleBilinear(src, srcSize, saturate(tapUv - dy)) * 0.25f +
                      SampleBilinear(src, srcSize, tapUv) * 0.50f +
                      SampleBilinear(src, srcSize, saturate(tapUv + dy)) * 0.25f;
                const float peak = max(tap.r, max(tap.g, tap.b));
                tap *= smoothstep(pushConsts.Threshold * 0.25f, pushConsts.Threshold * 1.10f, peak);
            }
            else
            {
                tap = SampleBilinear(src, srcSize, tapUv);
            }
            sum += tap * kWeights[k + 4];
        }
        if (pushConsts.Mode == 4u)
        {
            const float3 existing = max(dst[dstPixel].rgb, float3(0.0f));
            dst[dstPixel] = float4(existing + sum, 1.0f);
        }
        else
        {
            dst[dstPixel] = float4(sum, 1.0f);
        }
        return;
    }

    // Mode 2: 3x3 tent upsample additively blended into destination mip.
    const float2 dx = float2(invSrc.x, 0.0f);
    const float2 dy = float2(0.0f, invSrc.y);
    float3 tent = float3(0.0f);
    tent += SampleBilinear(src, srcSize, uv - dx - dy) * 1.0f;
    tent += SampleBilinear(src, srcSize, uv - dy)      * 2.0f;
    tent += SampleBilinear(src, srcSize, uv + dx - dy) * 1.0f;
    tent += SampleBilinear(src, srcSize, uv - dx)      * 2.0f;
    tent += SampleBilinear(src, srcSize, uv)           * 4.0f;
    tent += SampleBilinear(src, srcSize, uv + dx)      * 2.0f;
    tent += SampleBilinear(src, srcSize, uv - dx + dy) * 1.0f;
    tent += SampleBilinear(src, srcSize, uv + dy)      * 2.0f;
    tent += SampleBilinear(src, srcSize, uv + dx + dy) * 1.0f;
    tent *= (1.0f / 16.0f);

    const float4 existing = dst[dstPixel];
    dst[dstPixel] = float4(max(existing.rgb, float3(0.0f)) + tent, existing.a);
}
