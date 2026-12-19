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
    uint4 FlagsAndCounts;          // x = TonemapOperator, y = FrameIndex, z = AnamorphicIndex, w = Flags (bit0=Grading, bit1=Dither)
    float4 AnamorphicTint;         // xyz = AnamorphicTint, w = SharpenStrength
    float4 LensDirtParams;         // x = LensDirtStrength, y = LensDirtIndex, z = LensDirtWidth, w = LensDirtHeight
    float4 WideBloomParams;        // x = WideBloomIndex, y = WideBloomWidth, z = WideBloomHeight, w = reserved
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

// Variance-preserving smooth bilinear lattice noise. At integer coordinates (e.g. 720p native),
// it reduces identically to FilmNoiseTri; at higher resolutions (1080p/1440p/4K) it preserves
// the same angular grain size and RMS without square-block aliasing or bilinear variance loss.
float FilmNoiseBilinear(float2 coord, uint seed)
{
    const float2 baseF = floor(coord);
    const float2 f = coord - baseF;
    const float2 s = f * f * (3.0f - 2.0f * f);
    const uint2 i0 = uint2(max(baseF, float2(0.0f)));
    const float n00 = FilmNoiseTri(i0, seed);
    const float n10 = FilmNoiseTri(i0 + uint2(1u, 0u), seed);
    const float n01 = FilmNoiseTri(i0 + uint2(0u, 1u), seed);
    const float n11 = FilmNoiseTri(i0 + uint2(1u, 1u), seed);
    const float val = lerp(lerp(n00, n10, s.x), lerp(n01, n11, s.x), s.y);
    const float wx = (1.0f - s.x) * (1.0f - s.x) + s.x * s.x;
    const float wy = (1.0f - s.y) * (1.0f - s.y) + s.y * s.y;
    return val * rsqrt(max(wx * wy, 0.25f));
}

// High-frequency blue-noise-like screen-space hash (Jorge Jimenez IGN) for 8-bit SDR dithering.
float InterleavedGradientNoise(float2 pixel, uint frameSeed)
{
    const float2 jittered = pixel + float2(float(frameSeed & 63u) * 5.588238f,
                                           float((frameSeed >> 6u) & 63u) * 5.588238f);
    return frac(52.9829189f * frac(dot(jittered, float2(0.06711056f, 0.00583715f))));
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
        post.LensDirtParams = float4(0.0f, 0.0f, 0.0f, 0.0f);
        post.WideBloomParams = float4(0.0f, 0.0f, 0.0f, 0.0f);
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

    // Anti-ringing perceptual luma RCAS sharpening before bloom and grain: restores upscaler
    // mid-frequency detail without creating HDR halos, color fringes, or amplifying grain.
    const float sharpenStrength = post.AnamorphicTint.w;
    if (sharpenStrength > 1.0e-4f)
    {
        const float2 invOutput = 1.0f / float2(pushConsts.OutputWidth, pushConsts.OutputHeight);
        const float3 bCol = max(SampleBilinear(sourceTex, sourceSize, saturate(uv + float2(0.0f, -invOutput.y))).rgb, float3(0.0f)) * exposure;
        const float3 dCol = max(SampleBilinear(sourceTex, sourceSize, saturate(uv + float2(-invOutput.x, 0.0f))).rgb, float3(0.0f)) * exposure;
        const float3 fCol = max(SampleBilinear(sourceTex, sourceSize, saturate(uv + float2(invOutput.x, 0.0f))).rgb, float3(0.0f)) * exposure;
        const float3 hCol = max(SampleBilinear(sourceTex, sourceSize, saturate(uv + float2(0.0f, invOutput.y))).rgb, float3(0.0f)) * exposure;

        const float3 lumaW = float3(0.2126f, 0.7152f, 0.0722f);
        const float le = dot(exposedColor, lumaW);
        const float lb = dot(bCol, lumaW);
        const float ld = dot(dCol, lumaW);
        const float lf = dot(fCol, lumaW);
        const float lh = dot(hCol, lumaW);

        const float pe = le / (1.0f + le);
        const float pb = lb / (1.0f + lb);
        const float pd = ld / (1.0f + ld);
        const float pf = lf / (1.0f + lf);
        const float ph = lh / (1.0f + lh);

        const float mn4 = min(min(pb, pd), min(pf, ph));
        const float mx4 = max(max(pb, pd), max(pf, ph));
        const float mn = min(mn4, pe);
        const float mx = max(mx4, pe);

        const float hitMin = mn / max(4.0f * mx, 1.0e-5f);
        const float hitMax = (1.0f - mx) / max(4.0f * (1.0f - mn), 1.0e-5f);
        const float maxLobe = min(min(hitMin, hitMax), 0.1875f);
        const float noiseGuard = smoothstep(0.008f, 0.035f, mx - mn);
        const float lobe = -maxLobe * saturate(sharpenStrength) * noiseGuard;

        const float sharpenedP = clamp((pe + lobe * (pb + pd + pf + ph)) / max(1.0f + 4.0f * lobe, 0.25f), 0.0f, 0.9999f);
        const float sharpenedL = sharpenedP / max(1.0f - sharpenedP, 1.0e-4f);
        const float gain = le > 1.0e-5f ? clamp(sharpenedL / le, 0.5f, 1.85f) : 1.0f;
        exposedColor *= gain;
    }

    const bool hasBloom = pushConsts.BloomIntensity > 0.0f &&
        pushConsts.BloomWidth > 0u && pushConsts.BloomHeight > 0u;
    float4 bloom = float4(0.0f);
    if (hasBloom)
    {
        bloom = max(SampleBilinear(
            Bindless.GetStorageTexture<float4>(int(pushConsts.BloomIndex)),
            uint2(pushConsts.BloomWidth, pushConsts.BloomHeight), uv), float4(0.0f));
        exposedColor += bloom.rgb * pushConsts.BloomIntensity;
    }
    const float3 bloomColor = bloom.rgb;

    // Procedural optical lens dirt / frost diffraction mask, driven primarily by wide-radius
    // bloom mip (veiling glare across the front glass element) so bright headlights, light masts,
    // sun limb and nozzle ignition illuminate distinct out-of-focus dust bokeh discs and frost.
    const float lensDirtStrength = post.LensDirtParams.x;
    const uint2 lensDirtSize = uint2(uint(post.LensDirtParams.z), uint(post.LensDirtParams.w));
    if (lensDirtStrength > 1.0e-4f && hasBloom && lensDirtSize.x > 0u && lensDirtSize.y > 0u)
    {
        float4 dirtLight = bloom;
        const uint2 wideBloomSize = uint2(uint(post.WideBloomParams.y), uint(post.WideBloomParams.z));
        if (wideBloomSize.x > 0u && wideBloomSize.y > 0u)
        {
            const float4 wideBloom = max(SampleBilinear(
                Bindless.GetStorageTexture<float4>(int(post.WideBloomParams.x)),
                wideBloomSize, uv), float4(0.0f));
            dirtLight = lerp(bloom, wideBloom, 0.80f);
        }
        // Gate on the unaccumulated highlight signal in units of display white.
        // Broad, additive glare can tint the dust but cannot light it across the frame.
        const float whiteLevel = pushConsts.HDR != 0u
            ? 230.0f * max(pushConsts.PaperWhiteNit / 40000.0f, 1.0e-6f) : 1.0f;
        const float dirtGate = smoothstep(0.50f, 1.25f, dirtLight.a / whiteLevel);
        if (dirtGate > 1.0e-4f)
        {
            const float3 dirtSample = SampleBilinear(
                Bindless.GetStorageTexture<float4>(int(post.LensDirtParams.y)),
                lensDirtSize, uv).rgb;
            const float3 compressedLight = dirtLight.rgb / (float3(1.0f) + dirtLight.rgb * 0.65f);
            exposedColor += compressedLight * dirtSample * (lensDirtStrength * dirtGate * 2.4f);
        }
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
    // Anchor lattice size to 720p output height so 1080p/1440p/4K preserve the original
    // silver-halide grain scale instead of shrinking into invisible sub-pixel static.
    const float grainStrength = post.HighlightTintGrain.w;
    if (grainStrength > 1.0e-4f)
    {
        float y = dot(max(displayColor, float3(0.0f)), float3(0.2126f, 0.7152f, 0.0722f));
        if (pushConsts.HDR != 0u && pushConsts.HDROutputMode == HDR_OUTPUT_MODE_EXTENDED_SRGB_LINEAR)
        {
            y = y / (1.0f + y);
        }
        else
        {
            y = saturate(y);
        }
        const float blackGuard = smoothstep(0.015f, 0.06f, y);
        const float envelope = 4.0f * y * (1.0f - y) * blackGuard;
        if (envelope > 1.0e-4f)
        {
            const uint frameSeed = post.FlagsAndCounts.y;
            const float grainPixelScale = max(float(pushConsts.OutputHeight) / 720.0f, 1.0f);
            const float2 fineCoord = float2(outputPixel) / grainPixelScale;
            const float2 coarseCoord = fineCoord * 0.5f;
            const float fineLuma = FilmNoiseBilinear(fineCoord, frameSeed * 3u + 1u);
            const float coarseLuma = FilmNoiseBilinear(coarseCoord, frameSeed * 3u + 2u);
            const float lumaGrain = fineLuma * 0.70f + coarseLuma * 0.30f;
            const float3 chromaGrain = float3(
                FilmNoiseBilinear(fineCoord, frameSeed * 7u + 11u),
                FilmNoiseBilinear(fineCoord, frameSeed * 7u + 23u),
                FilmNoiseBilinear(fineCoord, frameSeed * 7u + 37u));
            const float3 grain = lerp(float3(lumaGrain), chromaGrain, 0.15f);
            displayColor = max(displayColor + grain * (grainStrength * envelope), float3(0.0f));
            if (pushConsts.HDR == 0u)
            {
                displayColor = saturate(displayColor);
            }
        }
    }

    // Triangular blue-noise-like dithering for 8-bit SDR output (eliminates fog/sky banding
    // when film grain is off or subtle; preserves pure-black deep space strictly at zero).
    if (pushConsts.HDR == 0u && (post.FlagsAndCounts.w & 2u) != 0u)
    {
        const float ditherMask = step(1.0e-4f, dot(displayColor, float3(1.0f)));
        const float n = InterleavedGradientNoise(float2(outputPixel), post.FlagsAndCounts.y);
        const float orig = n * 2.0f - 1.0f;
        const float tri = sign(orig) * (1.0f - sqrt(max(1.0f - abs(orig), 0.0f)));
        displayColor = saturate(displayColor + (tri / 255.0f) * ditherMask);
    }

    let output = Bindless.GetStorageTexture<float4>(
        pushConsts.OutputIndex);
    output[outputPixel + int2(pushConsts.OutputOffsetX, pushConsts.OutputOffsetY)] =
        float4(displayColor, 1.0f);
}
