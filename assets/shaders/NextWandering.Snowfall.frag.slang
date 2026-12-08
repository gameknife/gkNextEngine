import Shader.Types;

#include "common/NextWanderingSnowfall.slang"

[[vk::binding(0, 0)]] Texture2D<float> sceneDepth;

[shader("fragment")]
float4 main(SnowVertex input) : SV_Target0
{
    const UniformBufferObject camera = ((UniformBufferObject*)push.CameraAddress)[0];
    const float2 depthSize = push.ColorAndDepthExtent.zw;
    const float2 toDepth = input.Position.xy * (depthSize / push.ColorAndDepthExtent.xy) +
        (push.Weather.z > 0.0f ? camera.Jitter.xy : float2(0.0f));
    const int2 depthPixel = clamp(int2(floor(toDepth)), int2(0), int2(depthSize) - 1);
    const float depth = sceneDepth.Load(int3(depthPixel, 0));
    const bool isSprayPuff = input.Shape.w > 1.5f;
    float occlusion = 1.0f;
    if (depth >= 0.0f && depth <= 1.0f)
    {
        const float4 view = mul(camera.ProjectionInverse, float4(0.0f, 0.0f, depth, 1.0f));
        const float surface = abs(view.z) / max(abs(view.w), 1.0e-8f);
        const float softMargin = isSprayPuff ? max(0.45f, 0.045f * input.ViewDepth) : max(0.05f, 0.008f * input.ViewDepth);
        occlusion = smoothstep(0.0f, softMargin, surface - input.ViewDepth);
    }

    const float radius = input.Shape.x;
    const float halfTrail = input.Shape.y;
    const float2 flake = float2(input.Local.x - clamp(input.Local.x, -halfTrail, halfTrail), input.Local.y) / radius;
    const float phase = input.Shape.z;
    const float2 axis = float2(cos(phase), sin(phase));
    const float2 profile = float2(dot(flake, axis), dot(flake, float2(-axis.y, axis.x)));
    if (isSprayPuff)
    {
        const float d0 = length(profile * float2(0.95f, 1.12f));
        const float d1 = length((profile - float2(0.28f, -0.18f)) * float2(1.08f, 1.02f));
        const float d2 = length((profile + float2(0.24f, 0.22f)) * float2(1.04f, 1.15f));
        const float cloud = exp(-d0 * d0 * 2.5f) * 0.58f + exp(-d1 * d1 * 3.1f) * 0.26f + exp(-d2 * d2 * 3.1f) * 0.24f;
        const float edgeMask = 1.0f - smoothstep(0.62f, 1.05f, length(profile));
        const float alpha = input.RadianceOpacity.a * saturate(cloud) * edgeMask * occlusion;
        return float4(input.RadianceOpacity.rgb * alpha, alpha);
    }

    const float core = length(profile * float2(0.91f, 1.24f));
    const float lobe = length((profile - float2(0.34f, -0.15f)) * float2(1.12f, 1.3f)) + 0.20f;
    const float falloff = lerp(0.42f, 0.10f, input.Shape.w);
    const float shape = 1.0f - smoothstep(falloff, 1.15f, min(core, lobe));
    const float ends = 1.0f - 0.32f * smoothstep(0.35f, 1.0f, abs(input.Local.x) / (radius + halfTrail));
    const float alpha = input.RadianceOpacity.a * shape * ends * occlusion;
    return float4(input.RadianceOpacity.rgb * alpha, alpha);
}
