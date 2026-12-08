import Shader.Bindless;
import Shader.Types;
import Shader.Tonemap;

struct PushConsts
{
    // Unified push-constant header used by zero-bind compute pipelines.
    uint _ViewHdr_SwapChainIndex;
    uint _ViewHdr_CustomData0;
    uint _ViewHdr_CustomData1;
    uint _ViewHdr_CustomData2;

    uint InputIndex;
    uint InputWidth;
    uint InputHeight;
    uint OutputWidth;
    uint OutputHeight;
    int OutputOffsetX;
    int OutputOffsetY;
    uint OutputIndex;
    uint SourceIsUpscaled;
    float PaperWhiteNit;
    uint HDROutputMode;
    uint HDR;
    uint HasSky;
    uint ExposurePadding;
    uint64_t ExposureAddress;
    uint BloomIndex;
    uint BloomWidth;
    uint BloomHeight;
    float BloomIntensity;
    uint64_t PostParamsAddress;
};

struct PostProcessParams
{
    float4 CdlSlopeSaturation;     // xyz = Slope, w = Saturation
    float4 CdlOffsetSplitStrength; // xyz = Offset, w = SplitToneStrength
    float4 CdlPowerVignette;       // xyz = Power, w = Vignette
    float4 ShadowTintHalation;     // xyz = ShadowTint, w = Halation
    float4 HighlightTintGrain;     // xyz = HighlightTint, w = FilmGrain
    float4 OpticsParams;           // x = ChromaticAberration, y = AnamorphicIntensity, z = AnamorphicWidth, w = AnamorphicHeight
    uint4 FlagsAndCounts;          // x = TonemapOperator, y = FrameIndex, z = AnamorphicIndex, w = Flags
    float4 AnamorphicTint;         // xyz = AnamorphicTint, w = reserved
};

uint PcgHash(uint v)
{
    uint state = v * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float Hash01(uint2 p, uint seed)
{
    return float(PcgHash(p.x * 1973u + p.y * 9277u + seed * 26699u)) * (1.0f / 4294967296.0f);
}

// Zero-mean triangular noise in [-1, 1] approximating Gaussian silver-halide grain.
float FilmNoiseTri(uint2 p, uint seed)
{
    return Hash01(p, seed) + Hash01(p, seed ^ 0x9e3779b9u) - 1.0f;
}

[[vk::push_constant]]
ConstantBuffer<PushConsts> pushConsts;

int2 ClampPixel(int2 pixel, uint2 size)
{
    return clamp(pixel, int2(0, 0), int2(size) - int2(1, 1));
}

float4 SampleBilinear(RWTexture2D<float4> source, uint2 sourceSize, float2 uv)
{
    const float2 position = uv * float2(sourceSize) - 0.5f;
    const int2 base = int2(floor(position));
    const float2 fraction = frac(position);
    const float4 top = lerp(
        source[ClampPixel(base, sourceSize)],
        source[ClampPixel(base + int2(1, 0), sourceSize)],
        fraction.x);
    const float4 bottom = lerp(
        source[ClampPixel(base + int2(0, 1), sourceSize)],
        source[ClampPixel(base + int2(1, 1), sourceSize)],
        fraction.x);
    return lerp(top, bottom, fraction.y);
}

float3 EncodeDisplayColor(
    float3 linearColor,
    float paperWhiteNit,
    uint hdr,
    uint outputMode,
    uint tonemapOperator)
{
    if (hdr != 0u)
    {
        return EncodeHdrOutputWithOperator(
            linearColor / max(paperWhiteNit / 40000.0, 1.0e-6),
            paperWhiteNit,
            outputMode,
            tonemapOperator);
    }

    if (tonemapOperator == 1u)
    {
        return AgX_Tonemapping(linearColor);
    }
    if (tonemapOperator == 2u)
    {
        return ACES_Tonemapping_Linear(linearColor);
    }
    return GT_Tonemapping(linearColor);
}

float3 ApplyColorGrading(float3 color, PostProcessParams post)
{
    const float3 slope = post.CdlSlopeSaturation.xyz;
    const float saturation = post.CdlSlopeSaturation.w;
    const float3 offset = post.CdlOffsetSplitStrength.xyz;
    const float splitStrength = post.CdlOffsetSplitStrength.w;
    const float3 power = post.CdlPowerVignette.xyz;

    // ASC CDL in linear space; clamping at 0 keeps pure-black space strictly zero.
    float3 graded = pow(max(color * slope + offset, float3(0.0f)), power);

    if (splitStrength > 1.0e-4f)
    {
        const float y = dot(graded, float3(0.2126f, 0.7152f, 0.0722f));
        const float hiWeight = smoothstep(0.12f, 0.95f, y);
        const float loWeight = (1.0f - hiWeight) * smoothstep(0.002f, 0.04f, y);
        const float3 splitMult =
            lerp(float3(1.0f), post.ShadowTintHalation.xyz, loWeight * splitStrength) *
            lerp(float3(1.0f), post.HighlightTintGrain.xyz, hiWeight * splitStrength);
        graded *= splitMult;
    }

    if (abs(saturation - 1.0f) > 1.0e-4f)
    {
        const float luma = dot(graded, float3(0.2126f, 0.7152f, 0.0722f));
        graded = max(lerp(float3(luma), graded, saturation), float3(0.0f));
    }
    return graded;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    const uint2 outputPixel = dispatchThreadId.xy;
    if (any(outputPixel >= uint2(pushConsts.OutputWidth, pushConsts.OutputHeight)))
    {
        return;
    }

    const bool hasPostParams = pushConsts.PostParamsAddress != 0;
    PostProcessParams post;
    if (hasPostParams)
    {
        post = ((PostProcessParams*)pushConsts.PostParamsAddress)[0];
    }
    else
    {
        post.CdlSlopeSaturation = float4(1.0f, 1.0f, 1.0f, 1.0f);
        post.CdlOffsetSplitStrength = float4(0.0f, 0.0f, 0.0f, 0.0f);
        post.CdlPowerVignette = float4(1.0f, 1.0f, 1.0f, 0.0f);
        post.ShadowTintHalation = float4(1.0f, 1.0f, 1.0f, 0.0f);
        post.HighlightTintGrain = float4(1.0f, 1.0f, 1.0f, 0.0f);
        post.OpticsParams = float4(0.0f, 0.0f, 0.0f, 0.0f);
        post.FlagsAndCounts = uint4(0u, 0u, 0u, 0u);
        post.AnamorphicTint = float4(0.42f, 0.72f, 1.0f, 0.0f);
    }

    const uint2 sourceSize = uint2(pushConsts.InputWidth, pushConsts.InputHeight);
    const float2 uv = (float2(outputPixel) + 0.5f) /
        float2(pushConsts.OutputWidth, pushConsts.OutputHeight);
    const int sourceIndex = pushConsts.SourceIsUpscaled != 0u
        ? int(pushConsts.InputIndex)
        : Bindless.ViewRT(pushConsts._ViewHdr_CustomData0, int(pushConsts.InputIndex));
    let sourceTex = Bindless.GetStorageTexture<float4>(sourceIndex);

    // Outer-ring sub-pixel radial chromatic aberration (center r <= 0.45 is untouched).
    float4 sourceColor = SampleBilinear(sourceTex, sourceSize, uv);
    const float caStrength = post.OpticsParams.x;
    if (caStrength > 1.0e-4f)
    {
        const float2 centered = uv * 2.0f - 1.0f;
        const float radius = length(centered);
        if (radius > 0.45f)
        {
            const float caMask = saturate((radius - 0.45f) / 0.55f);
            const float maxPx = 1.2f * (float(pushConsts.OutputHeight) / 1080.0f);
            const float pxOffset = min(caMask * caMask * caStrength * (float(pushConsts.OutputHeight) / 1080.0f), maxPx);
            const float2 deltaUv = (centered / radius) *
                (pxOffset / float2(pushConsts.OutputWidth, pushConsts.OutputHeight));
            sourceColor.r = SampleBilinear(sourceTex, sourceSize, saturate(uv + deltaUv)).r;
            sourceColor.b = SampleBilinear(sourceTex, sourceSize, saturate(uv - deltaUv)).b;
        }
    }

    const float exposure = pushConsts.ExposureAddress != 0
        ? exp2(((float4*)pushConsts.ExposureAddress)[0].x) : 1.0f;
    float3 exposedColor = max(sourceColor.rgb, float3(0.0f)) * exposure;
    const bool hasBloom = pushConsts.BloomIntensity > 0.0f &&
        pushConsts.BloomWidth > 0u && pushConsts.BloomHeight > 0u;
    float3 bloomColor = float3(0.0f);
    if (hasBloom)
    {
        bloomColor = max(SampleBilinear(
            Bindless.GetStorageTexture<float4>(int(pushConsts.BloomIndex)),
            uint2(pushConsts.BloomWidth, pushConsts.BloomHeight), uv).rgb, float3(0.0f));
        exposedColor += bloomColor * pushConsts.BloomIntensity;
    }

    // Anamorphic wide-screen horizontal lens streak.
    const float anamorphicIntensity = post.OpticsParams.y;
    const uint2 anamorphicSize = uint2(uint(post.OpticsParams.z), uint(post.OpticsParams.w));
    if (anamorphicIntensity > 1.0e-4f && anamorphicSize.x > 0u && anamorphicSize.y > 0u)
    {
        const float3 streakRaw = max(SampleBilinear(
            Bindless.GetStorageTexture<float4>(int(post.FlagsAndCounts.z)),
            anamorphicSize, uv).rgb, float3(0.0f));
        const float streakLuma = dot(streakRaw, float3(0.2126f, 0.7152f, 0.0722f));
        const float3 tint = post.AnamorphicTint.xyz;
        const float3 tintedStreak = lerp(streakRaw * tint, float3(streakLuma) * tint, 0.45f);
        exposedColor += tintedStreak * anamorphicIntensity;
    }

    // Narrow-radius red-sensitive film emulsion halation on high-contrast highlight edges.
    const float halationStrength = post.ShadowTintHalation.w;
    if (halationStrength > 1.0e-4f && hasBloom)
    {
        const float3 edgeBloom = max(bloomColor - exposedColor * 0.35f, float3(0.0f));
        const float halationLuma = dot(edgeBloom, float3(0.55f, 0.35f, 0.10f));
        const float compressed = halationLuma / (1.0f + 0.25f * halationLuma);
        exposedColor += float3(1.0f, 0.28f, 0.08f) * (compressed * halationStrength * 2.5f);
    }

    // Physical cos^4 optical vignette in linear exposure space.
    const float vignetteStrength = post.CdlPowerVignette.w;
    if (vignetteStrength > 1.0e-4f)
    {
        const float2 vCoord = (uv * 2.0f - 1.0f) * float2(1.0f, 0.85f);
        const float theta = min(length(vCoord) * vignetteStrength * 1.45f, 1.35f);
        const float cosTheta = cos(theta);
        const float cos2 = cosTheta * cosTheta;
        exposedColor *= cos2 * cos2;
    }

    // Stage-driven ASC CDL + Split-Toning DI color grading.
    if ((post.FlagsAndCounts.w & 1u) != 0u)
    {
        exposedColor = ApplyColorGrading(exposedColor, post);
    }

    float3 displayColor = EncodeDisplayColor(
        exposedColor,
        pushConsts.PaperWhiteNit,
        pushConsts.HDR,
        pushConsts.HDROutputMode,
        post.FlagsAndCounts.x);

    // Luminance-envelope dual-frequency temporal film grain (zero in pure-black deep space).
    const float grainStrength = post.HighlightTintGrain.w;
    if (grainStrength > 1.0e-4f)
    {
        const float y = dot(saturate(displayColor), float3(0.2126f, 0.7152f, 0.0722f));
        const float blackGuard = smoothstep(0.015f, 0.06f, y);
        const float envelope = 4.0f * y * (1.0f - y) * blackGuard;
        if (envelope > 1.0e-4f)
        {
            const uint frameSeed = post.FlagsAndCounts.y;
            const float fineLuma = FilmNoiseTri(outputPixel, frameSeed * 3u + 1u);
            const float coarseLuma = FilmNoiseTri(outputPixel >> 1u, frameSeed * 3u + 2u);
            const float lumaGrain = fineLuma * 0.70f + coarseLuma * 0.30f;
            const float3 chromaGrain = float3(
                FilmNoiseTri(outputPixel, frameSeed * 7u + 11u),
                FilmNoiseTri(outputPixel, frameSeed * 7u + 23u),
                FilmNoiseTri(outputPixel, frameSeed * 7u + 37u));
            const float3 grain = lerp(float3(lumaGrain), chromaGrain, 0.15f);
            displayColor = max(displayColor + grain * (grainStrength * envelope), float3(0.0f));
            if (pushConsts.HDR == 0u)
            {
                displayColor = saturate(displayColor);
            }
        }
    }

    let output = Bindless.GetStorageTexture<float4>(
        pushConsts.OutputIndex);
    output[outputPixel + int2(pushConsts.OutputOffsetX, pushConsts.OutputOffsetY)] =
        float4(displayColor, 1.0f);
}
