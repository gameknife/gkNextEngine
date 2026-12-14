import Shader.Bindless;
import Shader.PathTracing;

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    const uint2 size = Bindless.GetViewStorageTextureDimensions<float4>(Bindless.RT_SINGLE_DIFFUSE);
    const uint2 pixel = DTid.xy;
    if (any(pixel >= size))
    {
        return;
    }
    FVisibilityBufferRayCaster rayCaster;
    FHardwareRayTracer tracer;
    FHardwareDirectIlluminator dIlluminator;
    // The update pass must keep the classic single-sample estimator: reservoir samples are
    // correlated and would corrupt SHARC temporal accumulation (and reservoirs may not exist).
    dIlluminator.RestirPrimary = false;

    SharcRuntimeParameters params = SharcGetRuntimeParameters();
    FSharcUpdateCache cache;
    cache.UpdateSampleRatio = params.UpdateSampleRatio;
    // Skip unselected pixels before the visibility-buffer decode, not after it: Render() would
    // drop them anyway, but only once their primary hit had been reconstructed.
    if (!cache.ShouldShadePixel(int2(pixel), Bindless.GetGpuscene().Camera[0]))
    {
        return;
    }

    FPathTracingRenderer renderer;
    renderer.ExitProbability = 0.01f;
    renderer.ExitAfterFirst = false;
    renderer.HitNormalOffset = 0.001f * Bindless.GetGpuscene().Camera->SceneEpsilonScale;
    renderer.SampleDownscale = 2;
    renderer.FuzzyTracing = false;
    renderer.ForceExitAfterFirst = false;
    renderer.UseAmbientCubeTerminal = false;
    renderer.WriteOutputs = false;
    renderer.SecondaryDirectMode = 2;
    renderer.Init(pixel);

    if (!renderer.PrimaryHit(rayCaster))
    {
        return;
    }

    renderer.Render(tracer, dIlluminator, cache, 1);
}
