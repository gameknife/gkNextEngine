import Shader.Bindless;
import Shader.SurfaceBuffer;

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
    float ShutterScale;
    float MaxPixels;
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

float4 SampleColor(RWTexture2D<float4> color, int2 size, float2 uv)
{
    const float2 position = uv * float2(size) - 0.5f;
    const int2 pixel = int2(floor(position));
    const float2 fraction = position - float2(pixel);
    const int2 hi = size - 1;
    const float4 top = lerp(color[clamp(pixel, 0, hi)], color[clamp(pixel + int2(1, 0), 0, hi)], fraction.x);
    const float4 bottom = lerp(color[clamp(pixel + int2(0, 1), 0, hi)],
                               color[clamp(pixel + int2(1, 1), 0, hi)], fraction.x);
    return lerp(top, bottom, fraction.y);
}

float LinearDepth(float ndcDepth)
{
    const float z = ndcDepth * pushConsts.DepthZScale + pushConsts.DepthZBias;
    const float w = ndcDepth * pushConsts.DepthWScale + pushConsts.DepthWBias;
    return abs(z) / max(abs(w), 1e-8f);
}

float ForegroundCoverage(float2 tapDisplacement, float2 offsetPixels)
{
    const float span = length(tapDisplacement);
    if (!isfinite(span) || span < 0.5f)
    {
        return 0.0f;
    }
    const float2 axis = tapDisplacement / span;
    const float along = abs(dot(offsetPixels, axis));
    const float across = abs(dot(offsetPixels, float2(-axis.y, axis.x)));
    const float halfSpan = 0.5f * min(span, pushConsts.MaxPixels);
    return (1.0f - smoothstep(max(halfSpan - 0.5f, 0.0f), halfSpan + 0.5f, along)) *
           (1.0f - smoothstep(0.75f, 1.75f, across));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    const int2 pixel = int2(dispatchThreadId.xy);
    const int2 outputSize = int2(pushConsts.OutputWidth, pushConsts.OutputHeight);
    if (any(pixel >= outputSize))
    {
        return;
    }

    const int2 sourceSize = int2(pushConsts.SourceWidth, pushConsts.SourceHeight);
    const int2 renderSize = int2(pushConsts.RenderWidth, pushConsts.RenderHeight);
    const float2 uv = (float2(pixel) + 0.5f) / float2(outputSize);
    const int2 guide = GuidePixel(uv, renderSize);
    const uint viewBase = pushConsts._ViewHdr_CustomData0;
    let color = Bindless.GetStorageTexture<float4>(int(pushConsts.SourceIndex));
    let output = Bindless.GetStorageTexture<float4>(Bindless.RT_MOTION_BLUR_OUTPUT);
    const float4 centerColor = all(sourceSize == outputSize) ? color[pixel] : SampleColor(color, sourceSize, uv);

    // The guide is current-to-previous displacement in render pixels. A centered shutter samples
    // both sides of the pixel, so either sign covers the same line for constant screen velocity.
    let motion = Bindless.GetStorageTexture<float4>(Bindless.ViewRT(viewBase, Bindless.RT_MOTIONVECTOR));
    const float2 motionScale = (float2(outputSize) / float2(renderSize)) * pushConsts.ShutterScale;
    const float2 displacement = motion[guide].xy * motionScale;
    const float span = length(displacement);
    if (!isfinite(span) || span < 0.5f)
    {
        output[pixel] = centerColor;
        return;
    }

    const float blurSpan = min(span, pushConsts.MaxPixels);
    const float2 blurDirection = displacement * (blurSpan / span);
    // Keep the taps dense enough for long HDR streaks, with a single center sample.
    const int tapsPerSide = int(clamp(ceil(blurSpan / 4.0f), 1.0f, 12.0f));
    const float tapSpacing = 1.0f / float(2 * tapsPerSide + 1);
    let depth = Bindless.GetStorageTexture<float>(Bindless.ViewRT(viewBase, Bindless.RT_PREV_DEPTHBUFFER));
    const float centerNdcDepth = depth[guide];
    const bool centerIsSky = centerNdcDepth == Surface.kBackgroundDepth;
    const float centerDepth = centerIsSky ? 0.0f : LinearDepth(centerNdcDepth);
    const float depthTolerance = max(0.03f, centerDepth * 0.035f);
    // A moving surface can uncover its background during part of the exposure.
    const float uncoveredWeight = 0.3f * smoothstep(1.0f, 6.0f, blurSpan);

    float4 sum = centerColor;
    float totalWeight = 1.0f;
    for (int tap = -tapsPerSide; tap <= tapsPerSide; ++tap)
    {
        if (tap == 0)
        {
            continue;
        }
        const float offset = float(tap) * tapSpacing;
        const float2 offsetPixels = offset * blurDirection;
        const float2 tapUv = uv + offsetPixels / float2(outputSize);
        if (any(tapUv < 0.0f) || any(tapUv >= 1.0f))
        {
            continue;
        }
        const int2 tapGuide = GuidePixel(tapUv, renderSize);
        const float tapNdcDepth = depth[tapGuide];
        const bool tapIsSky = tapNdcDepth == Surface.kBackgroundDepth;
        const float tapDepth = tapIsSky ? 0.0f : LinearDepth(tapNdcDepth);
        float sameDepthWeight = centerIsSky == tapIsSky ? 1.0f : 0.0f;
        if (!centerIsSky && !tapIsSky)
        {
            sameDepthWeight = 1.0f - smoothstep(depthTolerance * 0.5f, depthTolerance, abs(tapDepth - centerDepth));
        }

        float weight = sameDepthWeight;
        if (sameDepthWeight < 1.0f)
        {
            const bool tapIsForeground = !tapIsSky && (centerIsSky || tapDepth < centerDepth);
            const float edgeWeight = tapIsForeground
                ? ForegroundCoverage(motion[tapGuide].xy * motionScale, offsetPixels)
                : uncoveredWeight;
            weight = lerp(edgeWeight, 1.0f, sameDepthWeight);
        }
        if (weight > 0.0f)
        {
            // Taper the ends of the exposure so bright details form a soft streak.
            weight *= 1.0f - smoothstep(0.38f, 0.5f, abs(offset));
            sum += weight * SampleColor(color, sourceSize, tapUv);
            totalWeight += weight;
        }
    }
    output[pixel] = sum / totalWeight;
}
