import Shader.Bindless;
import Shader.SurfaceBuffer;

// Post-upscale depth of field. Low quality gathers at half resolution and uses a depth-guided composite.
static const uint kPrefilter = 0u;
static const uint kForegroundDilation = 1u;
// Mode 2 is the full-resolution two-layer composite.
static const uint kHalfGather = 3u;
static const uint kHalfComposite = 4u;
struct PushConstants
{
    uint _ViewHdr_SwapChainIndex;
    uint _ViewHdr_CustomData0;
    uint _ViewHdr_CustomData1;
    uint _ViewHdr_CustomData2;

    uint SourceIndex;
    uint SourceWidth;
    uint SourceHeight;
    uint RenderWidth;
    uint RenderHeight;
    uint OutputWidth;
    uint OutputHeight;
    uint HalfWidth;
    uint HalfHeight;
    uint Mode;
    float FocusDistance;
    float Aperture;
    float ProjY;
    float MaxCoC;
    float AnamorphicSqueeze;
    float GuideJitterX;
    float GuideJitterY;
    float DepthZScale;
    float DepthZBias;
    float DepthWScale;
    float DepthWBias;
};

[[vk::push_constant]]
ConstantBuffer<PushConstants> pushConsts;

int2 GuidePixel(float2 uv, int2 size)
{
    const float2 position = uv * float2(size) + float2(pushConsts.GuideJitterX, pushConsts.GuideJitterY);
    return clamp(int2(floor(position)), int2(0, 0), size - 1);
}

float4 SampleBilinear(RWTexture2D<float4> tex, int2 size, float2 uv)
{
    const float2 position = uv * float2(size) - 0.5f;
    const int2 base = int2(floor(position));
    const float2 fracPos = position - float2(base);
    const int2 hi = size - 1;
    const float4 top = lerp(
        tex[clamp(base, int2(0, 0), hi)],
        tex[clamp(base + int2(1, 0), int2(0, 0), hi)],
        fracPos.x);
    const float4 bottom = lerp(
        tex[clamp(base + int2(0, 1), int2(0, 0), hi)],
        tex[clamp(base + int2(1, 1), int2(0, 0), hi)],
        fracPos.x);
    return lerp(top, bottom, fracPos.y);
}

float LinearDepth(float ndcDepth)
{
    const float z = ndcDepth * pushConsts.DepthZScale + pushConsts.DepthZBias;
    const float w = ndcDepth * pushConsts.DepthWScale + pushConsts.DepthWBias;
    return abs(z) / max(abs(w), 1.0e-8f);
}

// Signed circle-of-confusion radius in output pixels (< 0 foreground, > 0 background).
float ComputeSignedCoC(float ndcDepth)
{
    const float halfHeight = 0.5f * float(pushConsts.OutputHeight);
    const float scale = 0.5f * pushConsts.Aperture * pushConsts.ProjY * halfHeight;
    const float focus = max(pushConsts.FocusDistance, 0.05f);
    float coc;
    if (ndcDepth == Surface.kBackgroundDepth)
    {
        coc = scale / focus;
    }
    else
    {
        const float z = max(LinearDepth(ndcDepth), 0.05f);
        coc = scale * (z - focus) / (z * focus);
    }
    return clamp(coc, -pushConsts.MaxCoC, pushConsts.MaxCoC);
}

float InterleavedGradientNoise(float2 p)
{
    return frac(52.9829189f * frac(dot(p, float2(0.06711056f, 0.00583715f))));
}

float Luminance(float3 c)
{
    return dot(max(c, float3(0.0f)), float3(0.2126f, 0.7152f, 0.0722f));
}

float4 GatherHalfBlur(RWTexture2D<float4> halfTex, int2 pixel, int2 halfSize)
{
    const float4 center = halfTex[pixel];
    if (abs(center.a) < 1.25f)
    {
        return center;
    }

    // Fixed disk offsets avoid per-pixel trigonometry. CoC is measured in output pixels.
    static const float2 taps[] = {
        float2(0.40f, 0.0f), float2(-0.40f, 0.0f), float2(0.0f, 0.40f), float2(0.0f, -0.40f),
        float2(0.92f, 0.38f), float2(-0.92f, -0.38f), float2(-0.38f, 0.92f), float2(0.38f, -0.92f),
        float2(0.38f, 0.92f), float2(-0.38f, -0.92f), float2(-0.92f, 0.38f), float2(0.92f, -0.38f),
    };
    const float squeeze = sqrt(max(pushConsts.AnamorphicSqueeze, 0.5f));
    const float2 radius = 0.5f * abs(center.a) * float2(1.0f / squeeze, squeeze);
    const float depthSide = center.a < 0.0f ? -1.0f : 1.0f;
    float3 color = center.rgb;
    float weightSum = 1.0f;
    [unroll]
    for (int i = 0; i < 12; ++i)
    {
        const int2 tapPixel = clamp(pixel + int2(round(taps[i] * radius)), int2(0, 0), halfSize - 1);
        const float4 tap = halfTex[tapPixel];
        const float weight = smoothstep(0.5f, 2.5f, tap.a * depthSide);
        color += tap.rgb * weight;
        weightSum += weight;
    }
    return float4(color / weightSum, center.a);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    const int2 pixel = int2(dispatchThreadId.xy);
    const uint viewBase = pushConsts._ViewHdr_CustomData0;
    const int2 halfSize = int2(pushConsts.HalfWidth, pushConsts.HalfHeight);
    const int2 outputSize = int2(pushConsts.OutputWidth, pushConsts.OutputHeight);
    const int2 sourceSize = int2(pushConsts.SourceWidth, pushConsts.SourceHeight);
    const int2 renderSize = int2(pushConsts.RenderWidth, pushConsts.RenderHeight);

    if (pushConsts.Mode == kPrefilter)
    {
        // Mode 0: Half-res color + signed CoC prefilter.
        if (any(pixel >= halfSize))
        {
            return;
        }
        let colorTex = Bindless.GetStorageTexture<float4>(int(pushConsts.SourceIndex));
        let depthTex = Bindless.GetStorageTexture<float>(Bindless.ViewRT(viewBase, Bindless.RT_PREV_DEPTHBUFFER));
        let halfOut = Bindless.GetStorageTexture<float4>(Bindless.RT_DOF_HALF_COC);

        float3 colorSum = float3(0.0f);
        float weightSum = 0.0f;
        float minCoC = pushConsts.MaxCoC;
        float cocSum = 0.0f;
        [unroll]
        for (int dy = 0; dy <= 1; ++dy)
        {
            [unroll]
            for (int dx = 0; dx <= 1; ++dx)
            {
                const int2 tapPixel = min(pixel * 2 + int2(dx, dy), outputSize - 1);
                const float2 uv = (float2(tapPixel) + 0.5f) / float2(outputSize);
                const float3 c = max(all(sourceSize == outputSize) ? colorTex[tapPixel].rgb
                    : SampleBilinear(colorTex, sourceSize, uv).rgb, float3(0.0f));
                const float coc = ComputeSignedCoC(depthTex[GuidePixel(uv, renderSize)]);
                const float w = 1.0f / (1.0f + Luminance(c) * 0.25f);
                colorSum += c * w;
                weightSum += w;
                minCoC = min(minCoC, coc);
                cocSum += coc;
            }
        }
        // Keep the most-negative CoC if any tap is significantly foreground so foreground silhouettes
        // dilate cleanly instead of averaging away against a sharp background.
        const float avgCoC = cocSum * 0.25f;
        const float outCoC = (minCoC < -1.0f) ? minCoC : avgCoC;
        halfOut[pixel] = float4(colorSum / max(weightSum, 1.0e-5f), outCoC);
        return;
    }

    if (pushConsts.Mode == kHalfGather)
    {
        if (all(pixel < halfSize))
        {
            let halfTex = Bindless.GetStorageTexture<float4>(Bindless.RT_DOF_HALF_COC);
            let blurOut = Bindless.GetStorageTexture<float4>(Bindless.RT_DOF_NEAR_DILATE);
            blurOut[pixel] = GatherHalfBlur(halfTex, pixel, halfSize);
        }
        return;
    }

    if (pushConsts.Mode == kForegroundDilation)
    {
        // Mode 1: Foreground negative CoC dilation over a neighborhood matching MaxCoC.
        if (any(pixel >= halfSize))
        {
            return;
        }
        let halfTex = Bindless.GetStorageTexture<float4>(Bindless.RT_DOF_HALF_COC);
        let dilateOut = Bindless.GetStorageTexture<float4>(Bindless.RT_DOF_NEAR_DILATE);
        const int stride = max(1, int(ceil(pushConsts.MaxCoC / 6.0f)));
        const int2 hi = halfSize - 1;
        float minFgCoC = 0.0f;
        [unroll]
        for (int y = -2; y <= 2; ++y)
        {
            [unroll]
            for (int x = -2; x <= 2; ++x)
            {
                const int2 tap = clamp(pixel + int2(x, y) * stride, int2(0, 0), hi);
                minFgCoC = min(minFgCoC, halfTex[tap].a);
            }
        }
        dilateOut[pixel] = float4(minFgCoC, 0.0f, 0.0f, 0.0f);
        return;
    }

    // Mode 2: Full-res anamorphic Vogel spiral bokeh gather & two-layer composite.
    if (any(pixel >= outputSize))
    {
        return;
    }
    const float2 uv = (float2(pixel) + 0.5f) / float2(outputSize);
    let colorTex = Bindless.GetStorageTexture<float4>(int(pushConsts.SourceIndex));
    let depthTex = Bindless.GetStorageTexture<float>(Bindless.ViewRT(viewBase, Bindless.RT_PREV_DEPTHBUFFER));
    let halfTex = Bindless.GetStorageTexture<float4>(Bindless.RT_DOF_HALF_COC);
    let dilateTex = Bindless.GetStorageTexture<float4>(Bindless.RT_DOF_NEAR_DILATE);
    let outputTex = Bindless.GetStorageTexture<float4>(Bindless.RT_DOF_OUTPUT);

    const float4 centerFull = all(sourceSize == outputSize)
        ? colorTex[pixel]
        : SampleBilinear(colorTex, sourceSize, uv);
    const float centerCoC = ComputeSignedCoC(depthTex[GuidePixel(uv, renderSize)]);
    if (pushConsts.Mode == kHalfComposite)
    {
        // Keep in-focus edges sharp even where the half-res buffer contains blurred neighbors.
        float4 result = centerFull;
        if (abs(centerCoC) > 1.25f)
        {
            const float4 blur = SampleBilinear(dilateTex, halfSize, uv);
            const float sameSide = smoothstep(0.0f, 1.25f, centerCoC < 0.0f ? -blur.a : blur.a);
            const float mixAmount = sameSide * smoothstep(1.25f, 3.5f, abs(centerCoC));
            result.rgb = lerp(centerFull.rgb, blur.rgb, mixAmount);
        }
        outputTex[pixel] = result;
        return;
    }

    const float dilatedFgCoC = SampleBilinear(dilateTex, halfSize, uv).x;

    // In-focus zone with no nearby out-of-focus foreground: lossless full-res pass-through.
    const float maxRadiusPx = max(abs(centerCoC), abs(dilatedFgCoC));
    if (maxRadiusPx < 1.25f)
    {
        outputTex[pixel] = centerFull;
        return;
    }

    const float squeeze = max(pushConsts.AnamorphicSqueeze, 0.5f);
    const float invSqrtSqueeze = rsqrt(squeeze);
    const float sqrtSqueeze = sqrt(squeeze);
    // Anamorphic lens produces tall vertical oval bokeh discs (narrow X, tall Y).
    const float2 ovalScale = float2(invSqrtSqueeze, sqrtSqueeze);
    const float2 invOut = 1.0f / float2(outputSize);

    static const int kTapCount = 32;
    static const float kGoldenAngle = 2.39996323f;
    const float baseAngle = InterleavedGradientNoise(float2(pixel)) * 6.2831853f;

    float3 bgAccum = float3(0.0f);
    float bgWeight = 0.0f;
    float3 fgAccum = float3(0.0f);
    float fgWeight = 0.0f;
    float fgHits = 0.0f;

    const float bgRadius = max(centerCoC, 0.0f);
    const float gatherRadius = min(maxRadiusPx, pushConsts.MaxCoC);

    for (int i = 0; i < kTapCount; ++i)
    {
        const float rNorm = sqrt((float(i) + 0.5f) / float(kTapCount));
        const float theta = baseAngle + float(i) * kGoldenAngle;
        const float2 diskDir = float2(cos(theta), sin(theta));
        const float sampleDistPx = rNorm * gatherRadius;
        const float2 offsetPx = diskDir * sampleDistPx * ovalScale;
        const float2 tapUv = saturate(uv + offsetPx * invOut);
        const float4 tapHalf = SampleBilinear(halfTex, halfSize, tapUv);
        const float tapCoC = tapHalf.a;

        // Preserve luminous point-light bokeh discs (crane beacons, headlights, stars).
        const float luma = Luminance(tapHalf.rgb);
        const float bokehBoost = 1.0f + 0.35f * clamp(luma - 0.85f, 0.0f, 5.0f);

        // Background layer: only accept taps behind or near center depth so sharp foreground never bleeds out.
        if (bgRadius > 1.0f && tapCoC > 0.25f)
        {
            const float effectiveBgCoC = min(tapCoC, bgRadius * 1.35f);
            const float depthGate = smoothstep(centerCoC * 0.5f - 1.0f, centerCoC * 0.85f + 0.5f, tapCoC);
            const float radiusGate = 1.0f - smoothstep(effectiveBgCoC * 0.85f, effectiveBgCoC + 1.25f, sampleDistPx);
            const float w = depthGate * radiusGate * bokehBoost;
            bgAccum += tapHalf.rgb * w;
            bgWeight += w;
        }

        // Foreground layer: accept out-of-focus foreground taps whose CoC reaches this pixel.
        if (tapCoC < -0.5f)
        {
            const float absFgCoC = -tapCoC;
            const float reach = 1.0f - smoothstep(absFgCoC * 0.82f, absFgCoC + 1.25f, sampleDistPx);
            if (reach > 0.0f)
            {
                const float w = reach * bokehBoost;
                fgAccum += tapHalf.rgb * w;
                fgWeight += w;
                fgHits += reach;
            }
        }
    }

    float3 result = centerFull.rgb;
    if (bgWeight > 1.0e-4f)
    {
        const float3 bgColor = bgAccum / bgWeight;
        const float bgMix = smoothstep(1.25f, 3.25f, bgRadius);
        result = lerp(result, bgColor, bgMix);
    }

    if (fgWeight > 1.0e-4f)
    {
        const float3 fgColor = fgAccum / fgWeight;
        const float coverage = saturate((fgHits / float(kTapCount)) * 2.2f);
        const float fgStrength = smoothstep(1.25f, 3.5f, abs(dilatedFgCoC));
        const float fgMix = centerCoC < -1.25f
            ? max(coverage, smoothstep(1.25f, 3.25f, -centerCoC))
            : coverage * fgStrength;
        result = lerp(result, fgColor, saturate(fgMix));
    }

    outputTex[pixel] = float4(max(result, float3(0.0f)), centerFull.a);
}
